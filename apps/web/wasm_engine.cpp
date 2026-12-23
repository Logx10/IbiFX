#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "AudioSample.h"
#include "OutputAnalyzer.h"
#include "StudioDynamics.h"
#include "RigBindings.h"

namespace
{
std::array<char, 512> lastError{};

RigBindings::Json readRig()
{
    std::ifstream file("/rig.json");
    if (!file) throw std::runtime_error("Nenhuma cadeia foi fornecida");
    return RigBindings::Json::parse(file);
}

struct WebEngine
{
    WebEngine(double sampleRate, int maxFrames)
        : rig(chain, readRig()), snapshotJson(rig.layout().dump()),
          samples(static_cast<std::size_t>(maxFrames)), right(samples.size()), work(samples.size()),
          workRight(samples.size())
    {
        chain.prepare(sampleRate, maxFrames);
        analyzer.prepare(sampleRate);
    }

    ModuleChain chain;
    RigBindings rig;
    std::string snapshotJson;
    std::string scenesJson;
    // O worklet mantém views de tamanho fixo sobre samples (entrada e L)
    // e right (R). work e workRight só mudam de tamanho dentro da reserva.
    std::vector<float> samples, right, work, workRight;
    float inputPeak = 0, outputPeak = 0;
    OutputAnalyzer analyzer;
    std::array<float, OutputAnalyzer::kBands> bands{};
};
}

extern "C"
{
const char* ibifx_last_error() noexcept { return lastError.data(); }

const char* ibifx_catalog_json() noexcept
{
    try { return RigBindings::catalog().c_str(); }
    catch (const std::exception& error)
    {
        std::snprintf(lastError.data(), lastError.size(), "%s", error.what());
        return nullptr;
    }
}

// Versão, formato de preset e hash do catálogo deste binário.
const char* ibifx_build_info() noexcept
{
    static std::string text;
    try
    {
        if (text.empty()) text = RigBindings::buildInfo().dump();
        return text.c_str();
    }
    catch (const std::exception& error)
    {
        std::snprintf(lastError.data(), lastError.size(), "%s", error.what());
        return nullptr;
    }
}

WebEngine* ibifx_create(double sampleRate, int maxFrames) noexcept
{
    lastError[0] = '\0';
    if (!std::isfinite(sampleRate) || sampleRate < 8000.0 || sampleRate > 192000.0 || maxFrames < 1 || maxFrames > 2048)
    {
        std::snprintf(lastError.data(), lastError.size(), "Taxa ou tamanho de bloco inválido");
        return nullptr;
    }
    try { return new WebEngine(sampleRate, maxFrames); }
    catch (const std::exception& error)
    {
        std::snprintf(lastError.data(), lastError.size(), "%s", error.what());
        return nullptr;
    }
}

const char* ibifx_snapshot_json(WebEngine* engine) noexcept { return engine ? engine->snapshotJson.c_str() : nullptr; }
void ibifx_destroy(WebEngine* engine) noexcept { delete engine; }
float* ibifx_buffer(WebEngine* engine) noexcept { return engine ? engine->samples.data() : nullptr; }
float* ibifx_right_buffer(WebEngine* engine) noexcept { return engine ? engine->right.data() : nullptr; }

int ibifx_latency_samples(const WebEngine* engine) noexcept
{
    return engine ? static_cast<int>(engine->chain.latencySamples()) : -1;
}

int ibifx_process(WebEngine* engine, int frames) noexcept
{
    if (!engine || frames < 1 || static_cast<std::size_t>(frames) > engine->samples.size()) return 0;
    const auto count = static_cast<std::size_t>(frames);
    engine->work.resize(count);
    float inputPeak = engine->inputPeak;
    for (std::size_t i = 0; i < count; ++i)
    {
        const float sample = cleanAudioSample(engine->samples[i]);
        engine->work[i] = sample;
        inputPeak = std::max(inputPeak, std::abs(sample));
    }
    engine->inputPeak = inputPeak;
    try
    {
        // Sem Split, R é uma cópia de L. Depois de um Merge, os módulos
        // seguintes processam cada canal com estado próprio.
        engine->chain.processStereo(engine->work, engine->workRight);
    }
    catch (...)
    {
        std::fill_n(engine->samples.begin(), count, 0.0f);
        std::fill_n(engine->right.begin(), count, 0.0f);
        return 0;
    }
    float outputPeak = engine->outputPeak;
    for (std::size_t i = 0; i < count; ++i)
    {
        const float left = cleanAudioSample(engine->work[i]);
        const float right = cleanAudioSample(engine->workRight[i]);
        engine->samples[i] = left;
        engine->right[i] = right;
        outputPeak = std::max({outputPeak, std::abs(left), std::abs(right)});
    }
    engine->outputPeak = outputPeak;
    engine->analyzer.process(engine->samples.data(), engine->right.data(), count);
    return 1;
}

// Loudness da saída: 0 momentary, 1 short-term, 2 integrated (LUFS), 3 true peak (dBTP).
float ibifx_loudness(const WebEngine* engine, int which) noexcept
{
    if (!engine) return OutputAnalyzer::kFloorDb;
    const auto loudness = engine->analyzer.loudness();
    switch (which)
    {
    case 0: return loudness.momentary;
    case 1: return loudness.shortTerm;
    case 2: return loudness.integrated;
    default: return loudness.truePeakDb;
    }
}

// Maior redução de ganho (dB) do item desde a leitura anterior; -1 se o
// item não for um compressor ou limitador de estúdio.
float ibifx_take_reduction(WebEngine* engine, int item) noexcept
{
    if (!engine || item < 0 || static_cast<std::size_t>(item) >= engine->rig.layout().size()) return -1.0f;
    float most = -1.0f;
    for (const auto& [first, count] : engine->rig.moduleRanges(static_cast<std::size_t>(item)))
        for (std::size_t m = first; m < first + count; ++m)
            most = std::max(most, takeGainReductionDb(engine->chain.moduleAt(m)));
    return most;
}

void ibifx_reset_loudness(WebEngine* engine) noexcept
{
    if (engine) engine->analyzer.requestReset();
}

// Espectro em bandas de 1/6 de oitava (OutputAnalyzer::kBands valores em dB).
const float* ibifx_spectrum(WebEngine* engine) noexcept
{
    if (!engine) return nullptr;
    try { return engine->analyzer.spectrum(engine->bands) ? engine->bands.data() : nullptr; }
    catch (...) { return nullptr; }
}

int ibifx_spectrum_bands() noexcept { return static_cast<int>(OutputAnalyzer::kBands); }

// O consumidor e process() rodam no mesmo worklet. Cada leitura inicia
// uma nova janela de picos sem transportar as amostras para a UI.
float ibifx_take_peak(WebEngine* engine, int output) noexcept
{
    if (!engine) return 0;
    auto& peak = output ? engine->outputPeak : engine->inputPeak;
    const float percent = std::min(100.f, peak * 100.f);
    peak = 0;
    return percent;
}

int ibifx_set_parameter(WebEngine* engine, int item, int control, float value) noexcept
{
    return engine && engine->rig.parameter(item, control, value);
}

int ibifx_set_bypassed(WebEngine* engine, int item, int bypassed) noexcept
{
    return engine && engine->rig.bypass(item, bypassed != 0);
}

int ibifx_set_solo(WebEngine* engine, int item, int on) noexcept
{
    return engine && engine->rig.solo(item, on != 0);
}

int ibifx_is_solo(const WebEngine* engine, int item) noexcept
{
    return engine && engine->rig.soloed(item);
}

int ibifx_set_bypass_policy(WebEngine* engine, int mode, int seconds) noexcept
{
    return engine && engine->rig.policy(mode, seconds);
}

int ibifx_set_gain_db(WebEngine* engine, float value) noexcept
{
    return engine && engine->rig.master(0, value);
}
int ibifx_set_low_cut_hz(WebEngine* engine, float value) noexcept
{
    return engine && engine->rig.master(1, value);
}
int ibifx_set_output_db(WebEngine* engine, float value) noexcept
{
    return engine && engine->rig.master(2, value);
}

int ibifx_save_scene(WebEngine* engine, int index, int ms) noexcept
{
    return engine && engine->rig.saveScene(index, ms);
}
int ibifx_set_scene(WebEngine* engine, int index) noexcept
{
    return engine && engine->rig.setScene(index);
}
unsigned ibifx_scene_mask(const WebEngine* engine) noexcept
{
    return engine ? engine->rig.sceneMask() : 0;
}
// Cenas salvas, para gravar o preset. Chamada do domínio de controle.
const char* ibifx_scenes_json(WebEngine* engine) noexcept
{
    if (!engine) return nullptr;
    try
    {
        engine->scenesJson = engine->rig.scenesJson().dump();
        return engine->scenesJson.c_str();
    }
    catch (...) { return nullptr; }
}
float ibifx_master_value(const WebEngine* engine, int index) noexcept
{
    return engine ? engine->rig.masterValue(index) : 0;
}
float ibifx_parameter_value(const WebEngine* engine, int item, int control) noexcept
{
    return engine ? engine->rig.value(item, control) : 0;
}
int ibifx_is_bypassed(const WebEngine* engine, int item) noexcept
{
    return engine && engine->rig.bypassed(item);
}
int ibifx_pending(const WebEngine* engine) noexcept
{
    return engine ? static_cast<int>(engine->chain.pendingCommandCount()) : 0;
}
}
