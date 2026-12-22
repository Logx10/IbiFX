#include "Delay.h"
#include "ParallelMarker.h"
#include "GainProcessor.h"
#include "LiveEngine.h"
#include "PresetManager.h"
#include "test_helpers.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <thread>

namespace
{
using namespace std::chrono_literals;

Preset gain(float value)
{
    Preset preset;
    preset.name = "Gain";
    preset.modules.push_back({"Gain", false, {{"gain", value}}, {}});
    return preset;
}

template<class Condition>
bool waitFor(Condition condition)
{
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (condition()) return true;
        std::this_thread::sleep_for(1ms);
    }
    return false;
}

bool publish(RigTransition& rigs)
{
    const bool ready = waitFor([&] {
        const auto result = rigs.poll();
        return result.has_value() || rigs.awaitingAudio();
    }) && rigs.awaitingAudio();
    check(ready, "publicou o rig preparado");
    return ready;
}

void ramp(bool stereo, int ms, float gainValue)
{
    RigTransition rigs;
    rigs.prepare(48000, 128, 512);
    rigs.request({gain(gainValue), {}, ms});
    if (!publish(rigs)) return;
    const int length = 48 * std::clamp(ms, 10, 30);
    int position = 0;
    bool exact = true;
    std::vector<float> left(512), right(512);
    for (int frames : {32, 64, 128, 256, 512, 512, 128})
    {
        left.assign(frames, 0.25f);
        right.assign(frames, -1);
        rigs.process(left, stereo ? &right : nullptr);
        for (int i = 0; i < frames; ++i)
        {
            const float mix = std::min(1.0f, static_cast<float>(position++) / (length - 1));
            const float expected = 0.25f * (1 + (gainValue - 1) * mix);
            exact &= std::abs(left[i] - expected) < 1e-6f && (!stereo || left[i] == right[i]);
        }
        if (position < length) exact &= !rigs.poll().has_value();
    }
    check(exact, "rampa por amostra, sem buraco ou ganho extra, inclusive no meio de bloco");
    check(rigs.chain().empty(), "layout antigo permanece valido ate o controle confirmar");
    auto result = rigs.poll();
    check(result && result->error.empty() && rigs.chain().size() == 1 && !rigs.busy(),
          "controle adota a nova montagem");
}

void retiredLifetime()
{
    struct Tracked : AudioModule
    {
        explicit Tracked(bool& retired) : destroyed(retired) {}
        ~Tracked() override { destroyed = true; }
        const char* name() const override { return "Tracked"; }
        void process(std::vector<float>&) override {}
        bool& destroyed;
    };

    bool destroyed = false;
    RigTransition rigs;
    rigs.chain().add(std::make_unique<Tracked>(destroyed));
    rigs.prepare(44100, 128, 512);
    rigs.request({gain(0.5f), {}, 10});
    if (!publish(rigs)) return;
    std::vector<float> signal(512, 0.25f);
    rigs.process(signal, nullptr);
    check(!destroyed && signal[440] == 0.125f && signal[439] > 0.125f,
          "441 frames a 44,1 kHz e nenhuma destruicao ao processar");
    check(rigs.poll().has_value() && destroyed, "controle libera o rig depois do ultimo uso");
}

void stereoAndRapidRequests()
{
    RigTransition rigs;
    rigs.chain().add(std::make_unique<GainProcessor>());
    rigs.prepare(48000, 128, 512);
    rigs.request({{}, "preset-inexistente.ibifxpreset"});
    for (int i = 0; i < 60; ++i) rigs.request({gain(0.2f), {}});
    rigs.request({gain(3), {}, 10});
    if (!publish(rigs)) return;
    // Publicado, mas ainda não aceito pelo áudio. Este pedido o substitui.
    rigs.request({gain(2), {}, 10});
    if (!publish(rigs)) return;
    std::vector<float> left(128, 0.125f), right(128);
    rigs.process(left, &right);
    check(left.front() == 0.125f && left.back() > left.front(), "iniciou a primeira rampa");
    Preset parallel;
    parallel.modules = {{"Split", false, {{"pan", -1}}, {}}, {"Gain", false, {{"gain", 3}}, {}},
                        {"Branch", false, {{"pan", 1}}, {}}, {"Gain", false, {{"gain", 4}}, {}},
                        {"Merge", false, {}, {}}};
    rigs.request({gain(0), {}});
    rigs.request({parallel, {}, 10});
    left.assign(512, 0.125f);
    right.resize(512);
    rigs.process(left, &right);
    check(left.back() == 0.25f && !rigs.chain().isBypassed(0), "termina a rampa iniciada");
    rigs.chain().pushCommand({Command::Type::SetBypass, 0, 0, 1});
    rigs.chain().pushMidiCommand({Command::Type::SetParameter, 0, 0, -1});
    auto first = rigs.poll();
    check(first && first->error.empty() && rigs.busy() && !rigs.chain().pendingCommandCount()
          && !rigs.chain().pendingMidiCommandCount(), "filas antigas nao atravessam a troca");
    if (!publish(rigs)) return;
    left.assign(512, 0.125f);
    rigs.process(left, &right);
    check(left.front() == 0.25f && right.front() == 0.25f
          && left.back() == 0.375f && right.back() == 0.5f,
          "ultimo pedido vence e mantem panoramas independentes");
    check(rigs.poll().has_value() && !rigs.busy() && rigs.chain().size() == 5, "somente duas trocas");
}

void testLoadFailures()
{
    RigTransition rigs;
    preset::apply(gain(2), rigs.chain());
    rigs.prepare(48000, 128, 512);
    rigs.request({gain(std::numeric_limits<float>::quiet_NaN()), {}});
    std::optional<RigTransition::Result> invalid;
    check(waitFor([&] { invalid = rigs.poll(); return invalid.has_value(); })
          && !invalid->error.empty(), "recusa parametro nao finito na preparacao");
    // Arquivos presentes, mas inválidos, continuam sendo erro de carga.
    const auto folder = std::filesystem::temp_directory_path() / "ibifx-rig-invalido";
    std::filesystem::create_directories(folder);
    for (const char* name : {"ir.wav", "modelo.nam"}) std::ofstream(folder / name) << "nao e audio";
    for (const std::string type : {"Inexistente", "NamModel", "Cabinet"})
    {
        Preset bad;
        bad.modules.push_back({type, false, {}, (folder / "ir.wav").string(), (folder / "modelo.nam").string()});
        rigs.request({bad, {}});
        std::optional<RigTransition::Result> result;
        check(waitFor([&] { result = rigs.poll(); return result.has_value(); })
              && !result->error.empty() && !rigs.busy(), "falha de carga sinalizada para " + type);
        std::vector<float> signal(64, 0.2f);
        rigs.process(signal, nullptr);
        check(signal.front() == 0.4f && signal.back() == 0.4f, "audio anterior preservado");
    }
    rigs.request({gain(0), {}});
    if (!publish(rigs)) return;
    std::vector<float> signal(64, 0.2f);
    rigs.process(signal, nullptr);
    rigs.stop();
    check(!rigs.busy() && rigs.chain().moduleAt(0).parameterAt(0).value() == 2,
          "parada durante a rampa preserva o ultimo rig confirmado");
}

// IR e modelo que não existem não derrubam o preset: os módulos passam o
// sinal direto, os caminhos voltam no resultado e continuam na cadeia.
void testMissingFiles()
{
    RigTransition rigs;
    preset::apply(gain(2), rigs.chain());
    rigs.prepare(48000, 128, 512);
    Preset portable = gain(3);
    portable.modules.push_back({"Cabinet", false, {{"mix", 1.0f}}, "irs/ausente/Gabinete.wav"});
    portable.modules.push_back({"NamModel", false, {}, {}, "modelos/ausente.nam"});
    rigs.request({portable, {}});
    std::optional<RigTransition::Result> result;
    check(waitFor([&] { result = rigs.poll(); return result.has_value() || rigs.awaitingAudio(); }),
          "preset com arquivos ausentes foi preparado");
    if (!result) return;
    check(result->error.empty() && result->missing.size() == 2
          && result->missing[0] == "irs/ausente/Gabinete.wav" && result->missing[1] == "modelos/ausente.nam",
          "arquivos ausentes listados em vez de erro");
    if (!publish(rigs)) return;
    std::vector<float> signal(512, 0.1f);
    rigs.process(signal, nullptr);
    rigs.process(signal, nullptr);
    check(std::abs(signal.back() - 0.3f) < 1e-6f, "gabinete e NAM ausentes passam o sinal direto");
    const Preset captured = preset::capture("Recapturado", rigs.chain());
    check(captured.modules[1].irPath == "irs/ausente/Gabinete.wav" && captured.modules[2].modelPath == "modelos/ausente.nam",
          "salvar de novo preserva os caminhos ausentes");
    rigs.stop();
}

void presetTrails(bool enabled, bool insideLane)
{
    RigTransition rigs;
    auto& chain = rigs.chain();
    chain.setBypassSettings({BypassMode::Trails, enabled, 1});
    using Kind = ParallelMarker::Kind;
    auto split = std::make_unique<ParallelMarker>(Kind::Split);
    split->setPan(1);
    chain.add(std::move(split));
    if (!insideLane) chain.add(std::make_unique<ParallelMarker>(Kind::Merge));
    auto delay = std::make_unique<Delay>();
    delay->setTime(0.1f);
    delay->setFeedback(0.5f);
    delay->setMix(0.5f);
    chain.add(std::move(delay));
    if (insideLane) chain.add(std::make_unique<ParallelMarker>(Kind::Merge));
    rigs.prepare(1000, 32, 512);

    std::vector<float> left{1}, right;
    rigs.process(left, &right);
    rigs.request({gain(1), {}, 20});
    if (!publish(rigs)) return;
    left.assign(32, 0);
    rigs.process(left, &right);
    check(rigs.poll().has_value() && rigs.tailActive() == enabled
          && rigs.chain().bypassSettings().presetTrails == enabled,
          "controle adota o preset e preserva a politica de sessao");
    left.assign(100, 0.125f);
    rigs.process(left, &right);
    check(left[67] == 0.125f && right[67] == (enabled ? 0.625f : 0.125f),
          "cauda opcional durante troca conserva panorama e nao duplica o sinal seco");
    if (!enabled) return;
    if (insideLane)
    {
        rigs.request({gain(2), {}, 10});
        if (!publish(rigs)) return;
        left.assign(32, 0.125f);
        rigs.process(left, &right);
        check(!rigs.tailActive() && !rigs.poll() && left.back() == 0.125f,
              "proxima troca encerra a cauda antes de iniciar outra rampa");
        rigs.process(left, &right);
        check(rigs.poll().has_value() && left.back() == 0.25f, "novo rig assume no bloco seguinte");
    }
    else
    {
        for (int i = 0; i < 10; ++i)
        {
            left.assign(128, 0);
            rigs.process(left, &right);
            rigs.poll();
        }
        check(!rigs.tailActive() && right.back() == 0, "a cauda antiga respeita o limite da sessao");
    }
}

void liveDevice()
{
    LiveEngine engine;
    engine.chain().add(std::make_unique<GainProcessor>());
    if (!engine.start(AudioDevice::Mode::Null, 48000, 128))
    {
        check(false, "dispositivo nulo");
        return;
    }
    engine.setModuleProfiling(true);
    check(waitFor([&] { return engine.processedBlocks() >= 12; }), "dispositivo ativo");
    const auto before = engine.processedBlocks();
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path()
                      / ("ibifx-transition-" + std::to_string(stamp) + ".ibifxpreset");
    Preset preset;
    preset.name = "NAM e gabinete";
    preset.modules = {{"NamModel", false, {}, {}, IBIFX_NAM_TEST_MODEL},
                      {"Cabinet", false, {}, IBIFX_TEST_CABINET}};
    preset::save(preset, path.string());
    engine.requestRig({{}, path.string()});
    std::optional<RigTransition::Result> result;
    check(waitFor([&] { result = engine.pollRig(); return result.has_value(); })
          && result->error.empty() && result->path == path.string() && engine.chain().size() == 2,
          "preset em disco, NAM e IR preparados com dispositivo ativo");
    std::filesystem::remove(path);
    check(engine.processedBlocks() > before && engine.isRunning() && engine.moduleProfiling(),
          "mantem sessao e perfil durante a troca");
    bool valid = true;
    for (int i = 0; i < 12; ++i)
    {
        engine.requestRig({gain(0), {}, 10});
        engine.requestRig({gain(1.5f), {}, 10});
        if (!waitFor([&] {
            if (auto done = engine.pollRig()) valid &= done->error.empty();
            return !engine.rigBusy();
        })) { valid = false; break; }
        valid &= engine.chain().size() == 1 && engine.chain().moduleAt(0).parameterAt(0).value() == 1.5f;
    }
    check(valid && engine.lastError().empty(), "trocas concorrentes com callbacks no dispositivo nulo");
    engine.chain().setBypassSettings({BypassMode::Trails, true, 1});
    for (int i = 0; i < 5; ++i)
    {
        Preset echo;
        echo.modules.push_back({"Delay", false, {}, {}});
        engine.requestRig({echo, {}, 10});
        check(waitFor([&] {
            auto done = engine.pollRig();
            return done && done->error.empty();
        }), "troca concorrente durante cauda no dispositivo nulo");
    }
    engine.requestRig({preset, {}});
    engine.stop();
    check(!engine.rigBusy(), "parada aguarda preparacao sem publicar resultado tardio");
}
}

int main()
{
    ramp(false, 0, 2);
    ramp(true, 20, 1);
    ramp(true, 50, 0.5f);
    retiredLifetime();
    stereoAndRapidRequests();
    testLoadFailures();
    testMissingFiles();
    presetTrails(false, false);
    presetTrails(true, false);
    presetTrails(true, true);
    liveDevice();
    return reportResults();
}
