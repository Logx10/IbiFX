#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <memory>
#include <vector>

#include "Cabinet.h"
#include "GainProcessor.h"
#include "HighPassFilter.h"
#include "Limiter.h"
#include "ModuleChain.h"
#include "NamModel.h"
#include "SoftClipper.h"

namespace
{
std::array<char, 512> lastError{};

struct WebEngine
{
    WebEngine(double sampleRate, int maxFrames, bool useNam)
        : samples(static_cast<std::size_t>(maxFrames), 0.0f), capacity(maxFrames)
    {
        auto lowCutModule = std::make_unique<HighPassFilter>();
        lowCut = lowCutModule.get();
        chain.add(std::move(lowCutModule));

        auto inputModule = std::make_unique<GainProcessor>();
        inputGain = inputModule.get();
        chain.add(std::move(inputModule));

        if (useNam)
        {
            auto model = std::make_unique<NamModel>();
            model->loadModel("/model.nam");
            chain.add(std::move(model));
        }
        else
        {
            auto driveModule = std::make_unique<SoftClipper>();
            drive = driveModule.get();
            chain.add(std::move(driveModule));
        }

        auto cabinet = std::make_unique<Cabinet>();
        cabinet->loadImpulseResponseFile("/cabinet.wav");
        chain.add(std::move(cabinet));

        auto outputModule = std::make_unique<GainProcessor>();
        outputGain = outputModule.get();
        chain.add(std::move(outputModule));

        chain.add(std::make_unique<Limiter>());
        chain.prepare(sampleRate, maxFrames);
    }

    ModuleChain chain;
    HighPassFilter* lowCut = nullptr;
    GainProcessor* inputGain = nullptr;
    SoftClipper* drive = nullptr;
    GainProcessor* outputGain = nullptr;
    std::vector<float> samples;
    int capacity = 0;
};
}

// Fronteira C pequena: nenhum objeto C++ atravessa a ABI do WebAssembly.
// create/destroy pertencem ao controle; process só usa memória preparada.
extern "C"
{
WebEngine* ibifx_create(double sampleRate, int maxFrames, int useNam) noexcept
{
    lastError[0] = '\0';
    if (!std::isfinite(sampleRate) || sampleRate < 8000.0 || sampleRate > 192000.0
        || maxFrames < 1 || maxFrames > 2048)
    {
        std::snprintf(lastError.data(), lastError.size(), "taxa ou tamanho de bloco invalido");
        return nullptr;
    }
    try { return new WebEngine(sampleRate, maxFrames, useNam != 0); }
    catch (const std::exception& error)
    {
        std::snprintf(lastError.data(), lastError.size(), "%s", error.what());
        return nullptr;
    }
    catch (...)
    {
        std::snprintf(lastError.data(), lastError.size(), "erro desconhecido ao preparar o motor");
        return nullptr;
    }
}

const char* ibifx_last_error() noexcept
{
    return lastError.data();
}

void ibifx_destroy(WebEngine* engine) noexcept
{
    delete engine;
}

float* ibifx_buffer(WebEngine* engine) noexcept
{
    return engine != nullptr ? engine->samples.data() : nullptr;
}

int ibifx_process(WebEngine* engine, int frames) noexcept
{
    if (engine == nullptr || frames < 1 || frames > engine->capacity)
        return 0;
    engine->samples.resize(static_cast<std::size_t>(frames)); // capacidade fixa
    engine->chain.process(engine->samples);
    return 1;
}

void ibifx_set_gain_db(WebEngine* engine, float gainDb) noexcept
{
    if (engine == nullptr || !std::isfinite(gainDb))
        return;
    const float bounded = std::clamp(gainDb, -24.0f, 18.0f);
    engine->inputGain->setGain(std::pow(10.0f, bounded / 20.0f));
}

void ibifx_set_drive(WebEngine* engine, float value) noexcept
{
    if (engine != nullptr && engine->drive != nullptr && std::isfinite(value))
        engine->drive->setDrive(std::clamp(value, 1.0f, 30.0f));
}

void ibifx_set_low_cut_hz(WebEngine* engine, float hz) noexcept
{
    if (engine != nullptr && std::isfinite(hz))
        engine->lowCut->setFrequency(std::clamp(hz, 20.0f, 250.0f));
}

void ibifx_set_output_db(WebEngine* engine, float gainDb) noexcept
{
    if (engine == nullptr || !std::isfinite(gainDb))
        return;
    const float bounded = std::clamp(gainDb, -24.0f, 12.0f);
    engine->outputGain->setGain(std::pow(10.0f, bounded / 20.0f));
}
}
