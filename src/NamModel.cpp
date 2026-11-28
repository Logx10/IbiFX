#include "NamModel.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <utility>

#include "get_dsp.h"
#include "container.h"
#include "convnet.h"
#include "linear.h"
#include "lstm.h"
#include "sequential.h"
#include "wavenet/model.h"

namespace
{
// Cada arquitetura é registrada por um inicializador estático no core.
// Quando ele entra como biblioteca estática, o linker só inclui um .o se
// houver referência explícita. Estas referências também cobrem linkers que
// descartam objetos cuja única função seria o registro estático.
void ensureNamArchitectures()
{
    auto& registry = nam::ConfigParserRegistry::instance();
    const auto add = [&registry](const char* name, nam::ConfigParserFunction parser) {
        if (!registry.has(name))
            registry.registerParser(name, std::move(parser));
    };
    add("LSTM", nam::lstm::create_config);
    add("WaveNet", nam::wavenet::create_config);
    add("ConvNet", nam::convnet::create_config);
    add("Linear", nam::linear::create_config);
    add("Sequential", nam::sequential::create_config);
    add("SlimmableContainer", nam::container::create_config);
}
}

struct NamModel::Impl
{
    std::unique_ptr<nam::DSP> dsp;
    std::vector<float> output;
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

void NamModel::loadModel(const std::string& path)
{
    if (path.empty())
    {
        m_impl.reset();
        m_modelPath.clear();
        return;
    }

    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (extension != ".nam")
        throw std::runtime_error("o modelo NAM precisa ser um arquivo .nam: " + path);

    // O carregamento pode ser custoso. Desabilitamos o prewarm inicial e
    // fazemos Reset/prewarm uma vez, em prepare(), com a taxa real do motor.
    nam::DspLoadOptions options;
    options.prewarm = false;
    auto next = std::make_unique<Impl>();
    ensureNamArchitectures();
    next->dsp = nam::get_dsp(std::filesystem::path(path), options);
    if (!next->dsp || next->dsp->NumInputChannels() != 1 || next->dsp->NumOutputChannels() != 1)
        throw std::runtime_error("o IbiFX aceita modelos NAM mono (1 entrada, 1 saida): " + path);

    if (m_sampleRate > 0.0)
    {
        const double expected = next->dsp->GetExpectedSampleRate();
        if (expected > 0.0 && std::abs(expected - m_sampleRate) > 0.5
            && !next->dsp->SupportsArbitrarySampleRate())
            throw std::runtime_error("modelo NAM gravado a " + std::to_string(expected)
                                     + " Hz; configure o audio em " + std::to_string(expected) + " Hz");
        next->output.resize(static_cast<std::size_t>(m_blockSize));
        next->dsp->Reset(m_sampleRate, m_blockSize);
        next->prepared = true;
    }

    m_impl = std::move(next);
    m_modelPath = path;
}

void NamModel::prepare(double sampleRate, int blockSize)
{
    if (sampleRate <= 0.0 || blockSize <= 0)
        throw std::invalid_argument("NamModel::prepare precisa de taxa e bloco positivos");

    if (m_impl)
    {
        const double expected = m_impl->dsp->GetExpectedSampleRate();
        if (expected > 0.0 && std::abs(expected - sampleRate) > 0.5
            && !m_impl->dsp->SupportsArbitrarySampleRate())
            throw std::runtime_error("modelo NAM gravado a " + std::to_string(expected)
                                     + " Hz; configure o audio em " + std::to_string(expected) + " Hz");
        m_impl->output.resize(static_cast<std::size_t>(blockSize));
        m_impl->dsp->Reset(sampleRate, blockSize);
        m_impl->prepared = true;
    }

    m_sampleRate = sampleRate;
    m_blockSize = blockSize;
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

    const float inputGain = std::pow(10.0f, m_parameters[0].value() / 20.0f);
    const float outputGain = std::pow(10.0f, m_parameters[1].value() / 20.0f);

    for (std::size_t offset = 0; offset < buffer.size(); offset += static_cast<std::size_t>(m_blockSize))
    {
        const int frames = static_cast<int>(std::min(buffer.size() - offset,
                                                      static_cast<std::size_t>(m_blockSize)));
        float* input[] = {buffer.data() + offset};
        float* output[] = {m_impl->output.data()};

        for (int i = 0; i < frames; ++i)
            input[0][i] *= inputGain;

        m_impl->dsp->process(input, output, frames);

        for (int i = 0; i < frames; ++i)
            input[0][i] = output[0][i] * outputGain;
    }
}
