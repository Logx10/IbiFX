#include "RigTransition.h"

#include "AudioSample.h"
#include "PresetManager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

void RigTransition::PreparedRig::prepare(Config config)
{
    chain.prepare(config.rate, config.blockSize, config.maxFrames);
    profiler.prepare(chain.size());
    chain.reset();
}

void RigTransition::PreparedRig::render(std::vector<float>& left, std::vector<float>* right)
{
    if (right) chain.processStereo(left, *right, profiler.beginBlock());
    else chain.process(left, profiler.beginBlock());
}

void RigTransition::prepare(double rate, int blockSize, std::size_t maxFrames)
{
    if (!std::isfinite(rate) || rate <= 0 || blockSize <= 0 || maxFrames < static_cast<std::size_t>(blockSize))
        throw std::invalid_argument("configuracao invalida para troca de rig");
    m_config = {rate, blockSize, maxFrames};
    m_gains.resize(maxFrames);
    m_left.resize(maxFrames);
    m_right.resize(maxFrames);
    m_current->prepare(m_config);
}

void RigTransition::stop()
{
    // O dispositivo já aguardou o último callback. Se a interface não
    // confirmou a troca, conservamos a montagem que ela ainda exibe.
    m_tail.store(nullptr);
    m_retired.reset();
    m_published.store(nullptr);
    m_finished.store(false);
    m_audio = m_current.get();
    m_incoming = nullptr;
    m_next.reset();
    m_queued.reset();
    m_worker = {}; // aguarda uma eventual leitura de arquivo em andamento
    chain().setRealtimeActive(false);
    m_config = {};
}

RigTransition::Candidate RigTransition::build(Request request, Config config)
{
    Candidate candidate;
    auto& result = candidate.result;
    result.path = std::move(request.path);
    try
    {
        result.preset = result.path.empty() ? std::move(request.preset) : preset::load(result.path);
        for (const auto& module : result.preset.modules)
            for (const auto& [id, value] : module.parameters)
                if (!std::isfinite(value))
                    throw std::invalid_argument("valor invalido em " + module.type + "." + id);

        auto rig = std::make_unique<PreparedRig>();
        preset::apply(result.preset, rig->chain, &result.missing);
        rig->prepare(config);

        // prepare já faz Reset/prewarm do NAM. Exercite também roteamento,
        // canais após Merge e IRs antes de publicar. Nunca aqueça com a DI.
        std::vector<float> left(config.blockSize), right(config.blockSize);
        rig->render(left, &right);
        const auto finite = [](float x) { return std::isfinite(x); };
        if (!std::all_of(left.begin(), left.end(), finite) || !std::all_of(right.begin(), right.end(), finite))
            throw std::runtime_error("saida invalida ao preparar o rig");
        rig->chain.reset();
        const int duration = std::clamp(request.fadeMs, 10, 30);
        rig->fadeFrames = std::max(2LL, std::llround(config.rate * duration / 1000.0));
        rig->chain.setRealtimeActive(true);
        candidate.rig = std::move(rig);
    }
    catch (const std::exception& error)
    {
        result.error = error.what();
    }
    catch (...)
    {
        result.error = "falha ao preparar o rig";
    }
    return candidate;
}

void RigTransition::launch(Request request)
{
    m_worker = std::async(std::launch::async, &RigTransition::build, std::move(request), m_config);
}

void RigTransition::request(Request request)
{
    if (!m_config.blockSize) throw std::logic_error("motor sem configuracao de audio");

    // Se o callback já retirou o ponteiro, termine aquela rampa antes
    // de publicar outra. Caso contrário ainda podemos cancelar a troca.
    if (m_published.exchange(nullptr, std::memory_order_acq_rel))
        m_next.reset();

    if (m_worker.valid())
        m_queued = std::move(request);
    else
        launch(std::move(request));
}

std::optional<RigTransition::Result> RigTransition::poll()
{
    // A UI já pode editar o novo rig enquanto o áudio ainda lê a cauda.
    if (m_retired && !tailActive()) m_retired.reset();
    if (m_next)
    {
        if (!m_finished.load(std::memory_order_acquire)) return std::nullopt;
        m_finished.store(false, std::memory_order_relaxed);
        m_next->rig->profiler.enable(profiler().enabled());
        if (tailActive()) m_retired = std::move(m_current);
        m_current = std::move(m_next->rig); // destruição no controle
        Result result = std::move(m_next->result);
        m_next.reset();
        return result;
    }
    if (!m_worker.valid() || m_worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return std::nullopt;

    try
    {
        auto candidate = m_worker.get();
        if (m_queued)
        {
            // O pedido mais recente substitui inclusive falhas obsoletas.
            auto request = std::move(*m_queued);
            m_queued.reset();
            launch(std::move(request));
        }
        else if (!candidate.rig)
            return std::move(candidate.result);
        else
        {
            candidate.rig->chain.setBypassSettings(chain().bypassSettings());
            m_next.emplace(std::move(candidate));
            m_published.store(m_next->rig.get(), std::memory_order_release);
        }
    }
    catch (const std::exception& error)
    {
        m_queued.reset();
        return Result{{}, {}, error.what(), {}};
    }
    return std::nullopt;
}

void RigTransition::mixTail(PreparedRig& old, std::vector<float>& left, std::vector<float>* right)
{
    // Libere a via antes da próxima troca. Nunca processe três rigs.
    if (m_published.load(std::memory_order_relaxed)) m_decay.shorten();
    m_left.resize(left.size());
    old.chain.processTail(m_left, right ? &m_right : nullptr, m_route);
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float l = cleanAudioSample(m_left[i]);
        const float r = right ? cleanAudioSample(m_right[i]) : l;
        const float gain = m_decay.next(std::max(std::abs(l), std::abs(r)));
        left[i] += gain * l;
        if (right) (*right)[i] += gain * r;
    }
    if (m_decay.finished()) m_tail.store(nullptr, std::memory_order_release);
}

void RigTransition::process(std::vector<float>& left, std::vector<float>* right)
{
    if (auto* tail = m_tail.load(std::memory_order_relaxed))
    {
        m_audio->render(left, right);
        mixTail(*tail, left, right);
        return;
    }
    if (!m_incoming && m_published.load(std::memory_order_relaxed))
    {
        m_incoming = m_published.exchange(nullptr, std::memory_order_acquire);
        m_position = 0;
        m_route = {};
        const auto settings = m_audio->chain.bypassSettings();
        if (m_incoming && settings.presetTrails)
        {
            m_route = m_audio->chain.tailRoute();
            if (m_route.silenceSeconds)
                m_decay.start(m_config.rate, m_route.silenceSeconds, settings.maxSeconds);
        }
    }
    if (!m_incoming)
    {
        m_audio->render(left, right);
        return;
    }

    m_left.resize(left.size());
    std::copy(left.begin(), left.end(), m_left.begin());
    if (right) m_right.resize(left.size());
    const auto length = m_incoming->fadeFrames;
    const auto mixAt = [length](std::size_t frame) {
        return static_cast<float>(std::min(frame, length - 1)) / (length - 1);
    };
    if (m_route.silenceSeconds)
    {
        for (std::size_t i = 0; i < left.size(); ++i)
            m_gains[i] = 1 - mixAt(m_position + i);
        m_audio->chain.processTail(left, right, m_route, {m_gains.data(), left.size()});
    }
    else
        m_audio->render(left, right);
    m_incoming->render(m_left, right ? &m_right : nullptr);

    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float mix = mixAt(m_position);
        if (m_route.silenceSeconds)
        {
            // Já atenuamos a entrada da cauda. Outra rampa na saída
            // apagaria também os ecos que queremos manter.
            const float l = cleanAudioSample(left[i]);
            const float r = right ? cleanAudioSample((*right)[i]) : l;
            const float gain = m_position < length ? 1.0f
                : m_decay.next(std::max(std::abs(l), std::abs(r)));
            left[i] = gain * l + mix * cleanAudioSample(m_left[i]);
            if (right) (*right)[i] = gain * r + mix * cleanAudioSample(m_right[i]);
        }
        else
        {
            left[i] = std::lerp(cleanAudioSample(left[i]), cleanAudioSample(m_left[i]), mix);
            if (right)
                (*right)[i] = std::lerp(cleanAudioSample((*right)[i]), cleanAudioSample(m_right[i]), mix);
        }
        ++m_position;
    }
    if (m_position >= length)
    {
        if (m_route.silenceSeconds && !m_decay.finished())
            m_tail.store(m_audio, std::memory_order_release);
        m_audio = m_incoming;
        m_incoming = nullptr;
        m_finished.store(true, std::memory_order_release);
    }
}
