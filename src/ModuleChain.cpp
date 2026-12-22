#include "ModuleChain.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "ParallelMarker.h"
#include "Preset.h"

namespace
{
float outputGain(float db)
{
    return std::pow(10.0f, db / 20.0f);
}

// Folga mínima dos buffers dos caminhos paralelos. O dispositivo de áudio
// costuma entregar blocos do tamanho pedido no prepare(), mas alguns
// drivers mandam blocos maiores de vez em quando; reservar pelo menos isto
// evita que esse caso aloque na thread de áudio.
constexpr std::size_t kMinLaneCapacity = 8192;
}

static_assert(std::atomic_ref<bool>::is_always_lock_free);
static_assert(std::atomic<BypassSettings>::is_always_lock_free);

void ModuleChain::setRealtimeActive(bool active)
{
    m_realtimeActive = active;
}

void ModuleChain::requireStopped() const
{
    if (m_realtimeActive)
        throw std::logic_error("Pare o audio antes de editar a cadeia diretamente");
}

void ModuleChain::discardPendingCommands()
{
    m_commands.discardPending();
    m_midiCommands.discardPending();
}

void ModuleChain::add(std::unique_ptr<AudioModule> module)
{
    requireStopped();
    if (module == nullptr)
    {
        throw std::invalid_argument("ModuleChain::add recebeu um modulo nulo");
    }

    ParallelMarker* marker = dynamic_cast<ParallelMarker*>(module.get());
    m_slots.push_back(Slot{std::move(module), false, marker, nullptr, {}});
    updateAlignment();
}

void ModuleChain::remove(std::size_t index)
{
    requireStopped();
    if (index >= m_slots.size())
    {
        throw std::out_of_range("ModuleChain::remove com indice fora da cadeia");
    }

    discardPendingCommands();
    m_slots.erase(m_slots.begin() + static_cast<std::ptrdiff_t>(index));
    updateAlignment();
}

void ModuleChain::move(std::size_t from, std::size_t to)
{
    requireStopped();
    if (from >= m_slots.size() || to >= m_slots.size())
    {
        throw std::out_of_range("ModuleChain::move com indice fora da cadeia");
    }

    if (from == to)
    {
        return;
    }

    // Tira o slot da posição antiga e o reinsere na nova. O conteúdo é
    // movido, nunca copiado — um unique_ptr não permitiria a cópia.
    discardPendingCommands();
    Slot moved = std::move(m_slots[from]);
    m_slots.erase(m_slots.begin() + static_cast<std::ptrdiff_t>(from));
    m_slots.insert(m_slots.begin() + static_cast<std::ptrdiff_t>(to), std::move(moved));
    updateAlignment();
}

void ModuleChain::clear()
{
    requireStopped();
    discardPendingCommands();
    m_slots.clear();
    setInitialOutput(0);
    updateAlignment();
}

void ModuleChain::swapModules(ModuleChain& other)
{
    requireStopped();
    other.requireStopped();
    discardPendingCommands();
    other.discardPendingCommands();
    m_slots.swap(other.m_slots);
    const float previous = outputDb();
    setInitialOutput(other.outputDb());
    other.setInitialOutput(previous);
    updateAlignment();
    other.updateAlignment();
}

void ModuleChain::setInitialOutput(float db)
{
    requireStopped();
    if (!scene::validOutput(db)) throw std::invalid_argument("volume de saida invalido");
    m_outputDb.store(db);
    m_output.snapTo(outputGain(db));
}

bool ModuleChain::isSolo(std::size_t index) const
{
    const auto* marker = m_slots.at(index).marker;
    return marker && marker->solo();
}

// Uma consulta por Split, limitada ao Merge correspondente.
bool ModuleChain::sectionHasSolo(std::size_t first) const
{
    for (std::size_t i = first; i < size(); ++i)
    {
        const auto* marker = m_slots[i].marker;
        if (!marker) continue;
        if (marker->kind() == ParallelMarker::Kind::Merge) break;
        if (marker->solo()) return true;
    }
    return false;
}

std::size_t ModuleChain::latencySamples() const
{
    return m_latency.load(std::memory_order_relaxed);
}

// Segue as regras do processImpl: Branch e Merge sem Split aberto não
// contam, um Split dentro de um trecho abre outro caminho, e um trecho sem
// Merge fecha no fim da fila. Bypass, mudo e solo não entram: mudam ao vivo,
// e o alinhamento fica o mesmo.
void ModuleChain::updateAlignment()
{
    std::size_t serial = 0;
    bool open = false;
    std::vector<std::pair<std::size_t, std::size_t>> lanes;
    const auto close = [&] {
        std::size_t longest = 0;
        for (const auto& lane : lanes) longest = std::max(longest, lane.second);
        for (const auto& [index, latency] : lanes) m_slots[index].laneDelay.prepare(longest - latency);
        serial += longest;
        lanes.clear();
        open = false;
    };

    for (std::size_t i = 0; i < m_slots.size(); ++i)
    {
        Slot& slot = m_slots[i];
        if (slot.marker == nullptr)
        {
            const std::size_t latency = slot.module->latencySamples();
            slot.dryLeft.prepare(latency);
            slot.dryRight.prepare(latency);
            (open ? lanes.back().second : serial) += latency;
            continue;
        }
        slot.laneDelay.prepare(0);
        const auto kind = slot.marker->kind();
        if (kind == ParallelMarker::Kind::Merge)
        {
            if (open) close();
        }
        else if (open || kind == ParallelMarker::Kind::Split)
        {
            open = true;
            lanes.emplace_back(i, 0);
        }
    }
    if (open) close();
    m_latency.store(serial, std::memory_order_relaxed);
}

std::size_t ModuleChain::size() const
{
    return m_slots.size();
}

bool ModuleChain::empty() const
{
    return m_slots.empty();
}

bool ModuleChain::hasParallelRouting() const
{
    return std::any_of(m_slots.begin(), m_slots.end(), [](const Slot& slot) {
        return slot.marker != nullptr && slot.marker->kind() == ParallelMarker::Kind::Split;
    });
}

AudioModule& ModuleChain::moduleAt(std::size_t index)
{
    if (index >= m_slots.size())
    {
        throw std::out_of_range("ModuleChain::moduleAt com indice fora da cadeia");
    }

    return *m_slots[index].module;
}

const AudioModule& ModuleChain::moduleAt(std::size_t index) const
{
    if (index >= m_slots.size())
    {
        throw std::out_of_range("ModuleChain::moduleAt com indice fora da cadeia");
    }

    return *m_slots[index].module;
}

void ModuleChain::setBypassed(std::size_t index, bool bypassed)
{
    requireStopped();
    if (index >= m_slots.size())
    {
        throw std::out_of_range("ModuleChain::setBypassed com indice fora da cadeia");
    }

    // Aplicação direta (preset/offline) começa já no estado solicitado.
    auto& slot = m_slots[index];
    if (slot.isBypassed() != bypassed && bypassed && slot.module->tailSilenceSeconds() > 0)
    {
        slot.module->reset();
        if (slot.rightModule) slot.rightModule->reset();
    }
    slot.setBypassed(bypassed);
    slot.bypass.prepare(m_sampleRate, bypassed);
}

bool ModuleChain::isBypassed(std::size_t index) const
{
    if (index >= m_slots.size())
    {
        throw std::out_of_range("ModuleChain::isBypassed com indice fora da cadeia");
    }

    return m_slots[index].isBypassed();
}

void ModuleChain::setBypassSettings(BypassSettings settings)
{
    settings.maxSeconds = std::clamp<std::uint16_t>(settings.maxSeconds, 1, 30);
    m_settings.store(settings, std::memory_order_relaxed);
}

void ModuleChain::prepare(double sampleRate, int blockSize, std::size_t maxFrames)
{
    requireStopped();
    const auto requested = static_cast<std::size_t>(std::max(blockSize, 0));
    const std::size_t capacity = std::max({kMinLaneCapacity, maxFrames, requested});
    m_sampleRate = sampleRate;
    m_effectLeft.reserve(capacity);
    m_effectRight.reserve(capacity);
    m_laneInput.reserve(capacity);
    m_laneSum.reserve(capacity);
    m_laneLeft.reserve(capacity);
    m_laneRight.reserve(capacity);

    m_output.prepare(sampleRate, kDefaultRampSeconds, outputGain(outputDb()));
    std::size_t commands = 1;
    for (const auto& slot : m_slots)
        commands += 1 + slot.module->parameterCount() + (slot.marker ? 1 : 0);
    m_commands.reserve(commands);
    m_sceneBatch.reserve(commands);

    // Depois de um Merge, ou de um efeito estéreo fora de um trecho paralelo,
    // cada canal precisa de estado próprio: o módulo ganha um clone para R.
    // O efeito estéreo em si já trata os dois canais e não é clonado.
    bool stereoAfterMerge = false, inLane = false;
    for (Slot& slot : m_slots)
    {
        slot.bypass.prepare(sampleRate, slot.isBypassed());
        slot.module->prepare(sampleRate, blockSize);
        if (slot.marker != nullptr)
        {
            if (slot.marker->kind() == ParallelMarker::Kind::Merge)
            {
                stereoAfterMerge = true;
                inLane = false;
            }
            else if (slot.marker->kind() == ParallelMarker::Kind::Split)
            {
                stereoAfterMerge = false;
                inLane = true;
            }
            slot.rightModule.reset();
        }
        else if (slot.module->isStereo())
        {
            slot.rightModule.reset();
            stereoAfterMerge |= !inLane;
        }
        else if (stereoAfterMerge)
        {
            slot.rightModule = preset::cloneModule(*slot.module);
            slot.rightModule->prepare(sampleRate, blockSize);
        }
        else
            slot.rightModule.reset();
    }
    // A latência de um módulo pode depender da taxa, como no NAM convertido.
    updateAlignment();
}

void ModuleChain::reset()
{
    requireStopped();
    m_output.snapTo(outputGain(outputDb()));
    // Sem checar bypass: um delay desligado no meio de um preset não pode
    // guardar o eco antigo para soltá-lo quando for religado.
    for (Slot& slot : m_slots)
    {
        slot.bypass.prepare(m_sampleRate, slot.isBypassed());
        slot.module->reset();
        if (slot.rightModule != nullptr)
            slot.rightModule->reset();
        slot.laneDelay.reset();
        slot.dryLeft.reset();
        slot.dryRight.reset();
    }
}

bool ModuleChain::pushCommand(const Command& command)
{
    return std::isfinite(command.value) && m_commands.push(command);
}

bool ModuleChain::pushParameterBatch(std::span<const Command> commands)
{
    // O produtor da UI também é o dono das edições estruturais. Valida
    // todos os destinos enquanto a montagem está estável.
    for (const auto& command : commands)
    {
        if (command.type != Command::Type::SetParameter || !std::isfinite(command.value)
            || command.moduleIndex >= size()
            || command.parameterIndex >= m_slots[command.moduleIndex].module->parameterCount())
            return false;
    }
    return m_commands.pushBatch(commands);
}

bool ModuleChain::pushCommandBatch(std::span<const Command> commands)
{
    for (const auto& command : commands)
    {
        if (!std::isfinite(command.value) || command.moduleIndex >= size())
            return false;
        if (command.type == Command::Type::SetParameter)
        {
            if (command.parameterIndex >= m_slots[command.moduleIndex].module->parameterCount())
                return false;
        }
        else if (command.type != Command::Type::SetBypass || command.moduleCount == 0
                 || command.moduleCount > size() - command.moduleIndex)
            return false;
    }
    return m_commands.pushBatch(commands);
}

std::size_t ModuleChain::pendingCommandCount() const
{
    return m_commands.size();
}

bool ModuleChain::pushMidiCommand(const Command& command)
{
    return std::isfinite(command.value) && m_midiCommands.push(command);
}

std::size_t ModuleChain::pendingMidiCommandCount() const
{
    return m_midiCommands.size();
}

void ModuleChain::applyCommand(const Command& command)
{
    if (command.type == Command::Type::SetOutput || command.type == Command::Type::FinishScene)
    {
        if (!scene::validOutput(command.value)) return;
        m_outputDb.store(command.value, std::memory_order_relaxed);
        const float gain = outputGain(command.value);
        if (command.type == Command::Type::SetOutput)
            m_output.setTarget(gain);
        else
        {
            const auto ms = std::min<std::size_t>(command.parameterIndex, 2000);
            const int samples = static_cast<int>(std::lround(m_sampleRate * static_cast<double>(ms) / 1000));
            m_output.setTarget(gain, samples);
            for (auto& item : m_slots)
            {
                item.module->startSceneRamp(samples);
                if (item.rightModule) item.rightModule->startSceneRamp(samples);
            }
        }
        return;
    }

    // Índice inválido é descartado em silêncio, e aqui isso é intencional:
    // estamos na thread de áudio, onde lançar não é opção, e o comando pode
    // ter sido criado antes de um módulo ser removido. Ignorar é a resposta
    // menos danosa.
    if (command.moduleIndex >= m_slots.size())
    {
        return;
    }

    Slot& slot = m_slots[command.moduleIndex];

    switch (command.type)
    {
        case Command::Type::SetParameter:
            if (command.parameterIndex < slot.module->parameterCount())
            {
                slot.module->parameterAt(command.parameterIndex).setValue(command.value);
                if (slot.rightModule != nullptr)
                    slot.rightModule->parameterAt(command.parameterIndex).setValue(command.value);
            }
            break;

        case Command::Type::SetParameterNormalized:
            if (command.parameterIndex < slot.module->parameterCount())
            {
                slot.module->parameterAt(command.parameterIndex).setNormalized(command.value);
                if (slot.rightModule != nullptr)
                    slot.rightModule->parameterAt(command.parameterIndex).setNormalized(command.value);
            }
            break;

        case Command::Type::SetBypass:
        case Command::Type::ToggleBypass:
        {
            if (command.moduleCount > m_slots.size() - command.moduleIndex)
                break;
            const bool bypassed = command.type == Command::Type::ToggleBypass
                ? !slot.isBypassed() : command.value != 0.0f;
            for (std::size_t i = 0; i < command.moduleCount; ++i)
                m_slots[command.moduleIndex + i].setBypassed(bypassed);
            break;
        }

        case Command::Type::SetSolo:
            if (slot.marker) slot.marker->setSolo(command.value != 0);
            break;

        case Command::Type::SetOutput:
        case Command::Type::FinishScene:
            break;

        case Command::Type::Reset:
            slot.module->reset();
            if (slot.rightModule != nullptr)
                slot.rightModule->reset();
            break;
    }
}

void ModuleChain::process(std::vector<float>& buffer, Observer* observer)
{
    processImpl(buffer, nullptr, observer);
}

void ModuleChain::processStereo(std::vector<float>& left, std::vector<float>& right,
                                Observer* observer)
{
    right.assign(left.begin(), left.end());
    processImpl(left, &right, observer);
}

void ModuleChain::consumeCommands()
{
    // Os comandos são aplicados ANTES de qualquer amostra ser tocada, para
    // que a estrutura não mude no meio do bloco. Retirar da fila é apenas
    // leitura de índice atômico: não bloqueia e não aloca.
    //
    // Duas filas, uma por produtor (UI e MIDI) — ver o comentário de
    // pushMidiCommand() no header para o motivo de não ser uma só.
    // Congela o total antes de consumir. Um produtor contínuo não pode
    // alongar indefinidamente o bloco. MIDI tem a última palavra.
    const auto uiCount = m_commands.size();
    const auto midiCount = m_midiCommands.size();
    auto apply = [this](const Command& command) { applyCommand(command); };
    m_commands.consume(uiCount, apply);
    m_midiCommands.consume(midiCount, apply);
}

void ModuleChain::processImpl(std::vector<float>& buffer, std::vector<float>* right,
                              Observer* observer, const TailRoute* route, std::span<const float> gains)
{
    if (!route) consumeCommands();
    const auto settings = bypassSettings();
    const bool tailOnly = route && gains.empty();
    m_openLane = nullptr;
    bool solo = false;
    bool stereoActive = tailOnly && route->stereo;
    if (observer != nullptr) observer->observe(0, buffer);

    for (std::size_t index = tailOnly ? route->first : 0; index < m_slots.size(); ++index)
    {
        if (route && !tailOnly && index == route->first)
        {
            for (std::size_t i = 0; i < buffer.size(); ++i)
            {
                buffer[i] *= gains[i];
                if (right && stereoActive) (*right)[i] *= gains[i];
            }
        }
        Slot& slot = m_slots[index];
        if (slot.marker != nullptr)
        {
            switch (slot.marker->kind())
            {
                case ParallelMarker::Kind::Split:
                case ParallelMarker::Kind::Branch:
                    if (m_openLane == nullptr)
                    {
                        // Um Branch sem Split aberto não abre nada.
                        if (slot.marker->kind() == ParallelMarker::Kind::Branch)
                            break;

                        solo = sectionHasSolo(index);
                        // Um segundo Split recebe o downmix do bus anterior.
                        if (stereoActive && right != nullptr)
                        {
                            for (std::size_t i = 0; i < buffer.size(); ++i)
                                buffer[i] = 0.5f * (buffer[i] + (*right)[i]);
                            stereoActive = false;
                        }

                        // assign dentro da capacidade reservada: copia, não
                        // aloca.
                        m_laneInput.assign(buffer.begin(), buffer.end());
                        m_laneSum.assign(buffer.size(), 0.0f);
                        if (right != nullptr)
                        {
                            m_laneLeft.assign(buffer.size(), 0.0f);
                            m_laneRight.assign(buffer.size(), 0.0f);
                        }
                    }
                    else
                    {
                        // Fim do caminho anterior: soma, e o próximo
                        // começa da cópia do sinal de entrada.
                        finishLane(buffer, right != nullptr);
                        std::copy(m_laneInput.begin(), m_laneInput.end(), buffer.begin());
                    }
                    m_openLane = slot.marker;
                    m_openLaneSlot = &slot;
                    m_openLaneMuted = slot.isBypassed() || (solo && !slot.marker->solo());
                    break;

                case ParallelMarker::Kind::Merge:
                    if (m_openLane != nullptr)
                    {
                        finishLane(buffer, right != nullptr);
                        if (right != nullptr)
                        {
                            std::copy(m_laneLeft.begin(), m_laneLeft.end(), buffer.begin());
                            std::copy(m_laneRight.begin(), m_laneRight.end(), right->begin());
                            stereoActive = true;
                        }
                        else
                            std::copy(m_laneSum.begin(), m_laneSum.end(), buffer.begin());
                        m_openLane = nullptr;
                    }
                    break;
            }
        }
        // Um caminho mudo nem processa: economiza a CPU de um amp desligado.
        else if (!(m_openLane != nullptr && m_openLaneMuted))
        {
            // Um efeito estéreo fora de um trecho paralelo abre os dois
            // canais, mesmo desligado: os clones de R adiante já existem.
            if (right != nullptr && !stereoActive && m_openLane == nullptr && slot.module->isStereo())
            {
                std::copy(buffer.begin(), buffer.end(), right->begin());
                stereoActive = true;
            }
            renderSlot(slot, buffer, stereoActive ? right : nullptr, settings);
        }
        else if (!slot.bypass.sleeping && slot.module->tailSilenceSeconds() > 0)
        {
            // Mute é uma decisão de roteamento. Não congele ecos na via.
            slot.module->reset();
            slot.bypass.prepare(m_sampleRate, true);
        }
        if (observer != nullptr) observer->observe(index + 1, buffer);
    }

    // Trecho sem Merge: fecha no fim da fila.
    if (m_openLane != nullptr)
    {
        finishLane(buffer, right != nullptr);
        if (right != nullptr)
        {
            std::copy(m_laneLeft.begin(), m_laneLeft.end(), buffer.begin());
            std::copy(m_laneRight.begin(), m_laneRight.end(), right->begin());
        }
        else
            std::copy(m_laneSum.begin(), m_laneSum.end(), buffer.begin());
        m_openLane = nullptr;
    }
    else if (right != nullptr && !stereoActive)
        std::copy(buffer.begin(), buffer.end(), right->begin());
    if (m_output.isSmoothing() || m_output.current() != 1.0f)
    {
        for (std::size_t i = 0; i < buffer.size(); ++i)
        {
            const float gain = m_output.nextValue();
            buffer[i] *= gain;
            if (right) (*right)[i] *= gain;
        }
    }
    if (observer != nullptr) observer->observe(m_slots.size() + 1, buffer);
}

void ModuleChain::finishLane(std::vector<float>& buffer, bool stereo)
{
    // Alinha ao caminho mais longo. Um caminho mudo também passa pelo
    // atraso, para o anel continuar em dia quando voltar.
    m_openLaneSlot->laneDelay.process(buffer);
    if (!m_openLaneMuted)
    {
        if (stereo)
            m_openLane->addLaneToStereo(buffer, m_laneSum, m_laneLeft, m_laneRight);
        else
            m_openLane->addLaneTo(buffer, m_laneSum);
    }
}

void ModuleChain::renderSlot(Slot& slot, std::vector<float>& left, std::vector<float>* right,
                             BypassSettings settings)
{
    auto& state = slot.bypass;
    const bool off = slot.isBypassed();
    if (off != state.bypassed)
    {
        const double silence = slot.module->tailSilenceSeconds();
        if (settings.mode == BypassMode::Hard || m_sampleRate <= 0)
        {
            if (off && silence > 0)
            {
                slot.module->reset();
                if (slot.rightModule) slot.rightModule->reset();
            }
            state.prepare(m_sampleRate, off);
        }
        else
        {
            state.bypassed = off;
            state.sleeping = false;
            state.trails = off && settings.mode == BypassMode::Trails && silence > 0;
            if (state.trails)
                state.decay.start(m_sampleRate, silence, settings.maxSeconds);
            state.send.setTarget(state.trails ? 0 : 1);
            state.wet.setTarget(off && !state.trails ? 0 : 1);
        }
    }

    if (state.sleeping)
    {
        // Bypass completo: o sinal seco sai com a latência do módulo.
        slot.dryLeft.process(left);
        if (right) slot.dryRight.process(*right);
        return;
    }
    if (off || state.send.isSmoothing() || state.wet.isSmoothing())
    {
        renderBypass(slot, left, right);
        return;
    }

    slot.dryLeft.push(left);
    if (right) slot.dryRight.push(*right);
    if (right && slot.module->isStereo())
    {
        slot.module->processStereo(left, *right);
        return;
    }
    slot.module->process(left);
    if (right)
    {
        if (slot.rightModule) slot.rightModule->process(*right);
        else std::copy(left.begin(), left.end(), right->begin());
    }
}

void ModuleChain::renderBypass(Slot& slot, std::vector<float>& left, std::vector<float>* right)
{
    auto& state = slot.bypass;
    // O processamento offline pode entregar mais que a reserva do driver.
    // Em blocos até a capacidade, cada canal passa pelo efeito uma vez.
    for (std::size_t offset = 0; offset < left.size();)
    {
        const auto n = std::min(left.size() - offset, m_effectLeft.capacity());
        m_effectLeft.resize(n);
        if (right) m_effectRight.resize(n);
        auto send = state.send;
        for (std::size_t i = 0; i < n; ++i)
        {
            const float gain = send.nextValue();
            m_effectLeft[i] = gain * left[offset + i];
            if (right) m_effectRight[i] = gain * (*right)[offset + i];
        }
        const bool stereo = right && slot.module->isStereo();
        if (stereo)
            slot.module->processStereo(m_effectLeft, m_effectRight);
        else
        {
            slot.module->process(m_effectLeft);
            if (right && slot.rightModule) slot.rightModule->process(m_effectRight);
        }

        for (std::size_t i = 0; i < n; ++i)
        {
            const float gain = state.send.nextValue();
            float wet = state.wet.nextValue();
            const float l = m_effectLeft[i];
            const float r = right && (slot.rightModule || stereo) ? m_effectRight[i] : l;
            if (state.trails && gain == 0)
            {
                wet = state.decay.next(std::max(std::abs(l), std::abs(r)));
                state.wet.snapTo(wet);
            }
            // O efeito já contém a parcela seca do envio. Repomos apenas
            // a parte que deixou de entrar, inclusive com Mix automatizado.
            const auto mix = [=](float dry, float processed) {
                return dry * (1 - gain * wet) + processed * wet;
            };
            // O seco sai atrasado pela latência do módulo, junto do processado.
            left[offset + i] = mix(slot.dryLeft.process(left[offset + i]), l);
            if (right) (*right)[offset + i] = mix(slot.dryRight.process((*right)[offset + i]), r);

            if (state.bypassed && wet == 0 && !state.wet.isSmoothing())
            {
                if (slot.module->tailSilenceSeconds() > 0)
                {
                    slot.module->reset();
                    if (slot.rightModule) slot.rightModule->reset();
                }
                state.prepare(m_sampleRate, true);
                // O resto do bloco já é bypass completo.
                for (std::size_t j = offset + i + 1; j < left.size(); ++j)
                {
                    left[j] = slot.dryLeft.process(left[j]);
                    if (right) (*right)[j] = slot.dryRight.process((*right)[j]);
                }
                return;
            }
        }
        offset += n;
    }
}

ModuleChain::TailRoute ModuleChain::tailRoute()
{
    consumeCommands();
    TailRoute route;
    std::size_t split = 0;
    bool parallel = false, muted = false, stereo = false, solo = false;
    for (std::size_t i = 0; i < size(); ++i)
    {
        const auto& slot = m_slots[i];
        if (slot.marker)
        {
            const auto kind = slot.marker->kind();
            if (kind == ParallelMarker::Kind::Merge)
            {
                stereo |= parallel;
                parallel = muted = false;
            }
            else if (parallel || kind == ParallelMarker::Kind::Split)
            {
                if (!parallel)
                {
                    split = i;
                    solo = sectionHasSolo(i);
                }
                parallel = true;
                muted = slot.isBypassed() || (solo && !slot.marker->solo());
            }
            continue;
        }
        // Fora de uma via, um efeito estéreo abre os dois canais daqui em
        // diante, ligado ou não (ver processImpl).
        const bool opensStereo = !parallel && slot.module->isStereo();
        const double silence = slot.module->tailSilenceSeconds();
        if (muted || (slot.bypass.sleeping && slot.isBypassed()) || silence <= 0)
        {
            stereo |= opensStereo;
            continue;
        }
        // Dentro de uma via precisamos retomar também o Split e seu mixer.
        if (!route.silenceSeconds)
        {
            route.first = parallel ? split : i;
            route.stereo = stereo;
        }
        stereo |= opensStereo;
        route.silenceSeconds = std::max(route.silenceSeconds, silence);
    }
    return route;
}

void ModuleChain::processTail(std::vector<float>& left, std::vector<float>* right,
                              const TailRoute& route, std::span<const float> gains)
{
    if (gains.size() != left.size()) gains = {};
    if (gains.empty()) std::fill(left.begin(), left.end(), 0.0f);
    if (right) right->assign(left.begin(), left.end());
    processImpl(left, right, nullptr, &route, gains);
}
