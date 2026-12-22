#include "NamModel.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <utility>

#include "AudioSample.h"
#include "NamFile.h"
#include "StreamResampler.h"
#include "dsp.h"

namespace
{
// Saída bruta do modelo acima disto é defeito do modelo, não sinal: +24 dBFS.
constexpr float kOutputLimit = 16.0f;

const namfile::Summary& emptySummary()
{
    static const namfile::Summary summary;
    return summary;
}
}

struct NamModel::Impl
{
    std::unique_ptr<nam::DSP> dsp;
    namfile::Summary summary;
    std::vector<float> output;
    RateAdapter adapter;
    double processingRate = 0.0;
    bool resample = false;
    bool prepared = false;
};

NamModel::NamModel()
{
    m_parameters.emplace_back("input", "Input (dB)", -24.0f, 24.0f, 0.0f);
    m_parameters.emplace_back("output", "Output (dB)", -24.0f, 24.0f, 0.0f);
}

NamModel::~NamModel() = default;

const char* NamModel::name() const
{
    return "NamModel";
}

const std::string& NamModel::modelPath() const
{
    return m_modelPath;
}

const namfile::Summary& NamModel::summary() const
{
    return m_impl ? m_impl->summary : emptySummary();
}

double NamModel::processingRate() const
{
    return m_impl ? m_impl->processingRate : 0.0;
}

bool NamModel::resampled() const
{
    return m_impl && m_impl->resample;
}

std::size_t NamModel::latencySamples() const
{
    return m_impl && m_impl->resample ? static_cast<std::size_t>(m_impl->adapter.latencySamples()) : 0u;
}

void NamModel::loadModel(const std::string& path)
{
    if (path.empty())
    {
        m_impl.reset();
        m_modelPath.clear();
        m_missing = false;
        return;
    }

    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (extension != ".nam")
        throw std::runtime_error("o modelo NAM precisa ser um arquivo .nam: " + path);

    auto next = std::make_unique<Impl>();
    try
    {
        const nlohmann::json model = namfile::read(path);
        next->summary = namfile::validate(model);
        next->dsp = namfile::build(model);
    }
    catch (const namfile::Error& error)
    {
        throw std::runtime_error(std::string(error.what()) + " (" + path + ")");
    }
    install(std::move(next), path);
}

void NamModel::loadModelText(std::string_view text, const std::string& label)
{
    auto next = std::make_unique<Impl>();
    const nlohmann::json model = namfile::parse(text);
    next->summary = namfile::validate(model);
    next->dsp = namfile::build(model);
    install(std::move(next), label);
}

void NamModel::install(std::unique_ptr<Impl> next, const std::string& label)
{
    if (!next->dsp || next->dsp->NumInputChannels() != 1 || next->dsp->NumOutputChannels() != 1)
        throw std::runtime_error("o IbiFX aceita modelos NAM mono (1 entrada, 1 saída): " + label);
    // Prepara antes de trocar: uma falha deixa o modelo anterior intacto.
    if (m_sampleRate > 0.0)
        configure(*next, m_sampleRate, m_blockSize);
    m_impl = std::move(next);
    m_modelPath = label;
    m_missing = false;
}

void NamModel::markModelMissing(const std::string& path)
{
    m_impl.reset();
    m_modelPath = path;
    m_missing = true;
}

void NamModel::configure(Impl& impl, double sampleRate, int blockSize)
{
    const double modelRate = impl.dsp->GetExpectedSampleRate();
    impl.resample = modelRate > 0.0 && std::abs(modelRate - sampleRate) > 0.5
                    && !impl.dsp->SupportsArbitrarySampleRate();
    if (impl.resample)
    {
        impl.adapter.prepare(sampleRate, modelRate, blockSize);
        const int modelBlock = impl.adapter.maxModelBlock();
        impl.output.assign(static_cast<std::size_t>(modelBlock), 0.0f);
        impl.dsp->Reset(modelRate, modelBlock);
        impl.processingRate = modelRate;
    }
    else
    {
        impl.output.assign(static_cast<std::size_t>(blockSize), 0.0f);
        impl.dsp->Reset(sampleRate, blockSize);
        impl.processingRate = sampleRate;
    }
    impl.prepared = true;
}

void NamModel::prepare(double sampleRate, int blockSize)
{
    if (!std::isfinite(sampleRate) || sampleRate <= 0.0 || blockSize <= 0)
        throw std::invalid_argument("NamModel::prepare precisa de taxa e bloco positivos");

    if (m_impl)
        configure(*m_impl, sampleRate, blockSize);
    m_sampleRate = sampleRate;
    m_blockSize = blockSize;
    m_corrected.store(0, std::memory_order_relaxed);
}

void NamModel::reset()
{
    // DSP::Reset pode alocar e executar prewarm. ModuleChain também chama
    // reset() por comando na thread de áudio; o modelo é reinicializado em
    // prepare(), antes de iniciar o dispositivo, nunca por esse comando.
}

void NamModel::process(std::vector<float>& buffer)
{
    if (!m_impl || !m_impl->prepared || buffer.empty())
        return;

    Impl& impl = *m_impl;
    const float inputGain = std::pow(10.0f, m_parameters[0].value() / 20.0f);
    const float outputGain = std::pow(10.0f, m_parameters[1].value() / 20.0f);
    std::uint64_t corrected = 0;

    // Roda o modelo sobre count amostras, no lugar, e corrige a saída bruta.
    const auto runModel = [&impl, &corrected](float* data, int count) {
        float* input[] = {data};
        float* output[] = {impl.output.data()};
        impl.dsp->process(input, output, count);
        for (int i = 0; i < count; ++i)
        {
            float y = impl.output[static_cast<std::size_t>(i)];
            if (!std::isfinite(y) || std::abs(y) > kOutputLimit)
            {
                y = std::isfinite(y) ? std::clamp(y, -kOutputLimit, kOutputLimit) : 0.0f;
                ++corrected;
            }
            data[i] = y;
        }
    };

    for (std::size_t offset = 0; offset < buffer.size(); offset += static_cast<std::size_t>(m_blockSize))
    {
        const int frames = static_cast<int>(std::min(buffer.size() - offset,
                                                      static_cast<std::size_t>(m_blockSize)));
        float* block = buffer.data() + offset;
        for (int i = 0; i < frames; ++i)
            block[i] = cleanAudioSample(block[i] * inputGain);

        if (impl.resample)
            impl.adapter.process(block, frames, runModel);
        else
            runModel(block, frames);

        for (int i = 0; i < frames; ++i)
            block[i] = cleanAudioSample(block[i] * outputGain);
    }
    if (corrected > 0)
        m_corrected.fetch_add(corrected, std::memory_order_relaxed);
}
