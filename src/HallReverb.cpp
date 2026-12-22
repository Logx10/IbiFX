#include "HallReverb.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
constexpr double kPredelaySeconds = 0.012;
// Difusores de entrada de Dattorro, "Effect Design, Part 1" (JAES, 1997):
// 142, 107, 379 e 277 amostras a 29.761 Hz.
constexpr std::array<double, 4> kDiffuserSeconds{0.004771, 0.003595, 0.012735, 0.009307};
constexpr std::array<float, 4> kDiffuserCoefficients{0.75f, 0.75f, 0.625f, 0.625f};
// Comprimentos sem divisores comuns em 48 kHz, média de 51 ms.
constexpr std::array<double, 8> kLineSeconds{0.031708, 0.037292, 0.041896, 0.047313,
                                             0.053104, 0.059292, 0.067104, 0.073896};
constexpr double kModulationSeconds = 0.00025;
constexpr double kModulationHz = 0.37;
constexpr double kDampingReferenceHz = 4000.0;
// Aproxima a energia do molhado à do Reverb anterior na frase DI.
constexpr float kWetGain = 0.458f;
}

HallReverb::HallReverb()
{
    m_parameters.emplace_back("decay", "Decay", 0.0f, 1.0f, 0.8f);
    m_parameters.emplace_back("damping", "Damping", 0.0f, 1.0f, 0.45f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.3f);
    prepare(48000.0, 0);
}

const char* HallReverb::name() const
{
    return "HallReverb";
}

double HallReverb::rt60ForDecay(float decay)
{
    return 0.4 * std::pow(10.0, static_cast<double>(std::clamp(decay, 0.0f, 1.0f)));
}

void HallReverb::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    m_predelay.assign(static_cast<std::size_t>(kPredelaySeconds * m_sampleRate) + 1, 0.0f);
    for (std::size_t i = 0; i < m_diffusers.size(); ++i)
    {
        m_diffusers[i].buffer.assign(std::max<std::size_t>(1, static_cast<std::size_t>(kDiffuserSeconds[i] * m_sampleRate)), 0.0f);
        m_diffusers[i].coefficient = kDiffuserCoefficients[i];
    }
    const double modulation = kModulationSeconds * m_sampleRate;
    for (std::size_t i = 0; i < kLines; ++i)
    {
        m_lines[i].length = std::round(kLineSeconds[i] * m_sampleRate);
        m_lines[i].buffer.assign(static_cast<std::size_t>(m_lines[i].length + 2.0 * modulation) + 4, 0.0f);
    }
    m_lastDecay = m_lastDamping = -1.0f;
    reset();
}

void HallReverb::reset()
{
    std::fill(m_predelay.begin(), m_predelay.end(), 0.0f);
    m_predelayPosition = 0;
    for (Diffuser& diffuser : m_diffusers)
    {
        std::fill(diffuser.buffer.begin(), diffuser.buffer.end(), 0.0f);
        diffuser.position = 0;
    }
    for (Line& line : m_lines)
    {
        std::fill(line.buffer.begin(), line.buffer.end(), 0.0f);
        line.write = 0;
        line.state = 0.0f;
    }
    m_modulationPhase = 0.0;
    updateCoefficients();
}

void HallReverb::updateCoefficients()
{
    const float decay = m_parameters[0].value();
    const float damping = m_parameters[1].value();
    if (decay == m_lastDecay && damping == m_lastDamping) return;
    m_lastDecay = decay;
    m_lastDamping = damping;

    const double rtLow = rt60ForDecay(decay);
    const double rtHigh = rtLow * (1.0 - 0.85 * static_cast<double>(std::clamp(damping, 0.0f, 1.0f)));
    const double w = 2.0 * std::numbers::pi * kDampingReferenceHz / m_sampleRate;
    for (Line& line : m_lines)
    {
        // H(z) = g0 (1 - b) / (1 - b z^-1): ganho g0 em DC e, pela busca em
        // b, o ganho do RT60 dos agudos em 4 kHz.
        const double seconds = line.length / m_sampleRate;
        const double g0 = std::pow(10.0, -3.0 * seconds / rtLow);
        const double target = std::pow(10.0, -3.0 * seconds / rtHigh) / g0;
        double low = 0.0, high = 0.999;
        for (int i = 0; i < 40; ++i)
        {
            const double b = 0.5 * (low + high);
            const double magnitude = (1.0 - b) / std::sqrt(1.0 - 2.0 * b * std::cos(w) + b * b);
            (magnitude > target ? low : high) = b;
        }
        const double b = 0.5 * (low + high);
        line.pole = static_cast<float>(b);
        line.gain = static_cast<float>(g0 * (1.0 - b));
    }
}

void HallReverb::process(std::vector<float>& buffer)
{
    updateCoefficients();
    const float mix = m_parameters[2].value();
    const double modulationDepth = kModulationSeconds * m_sampleRate;
    const double phaseStep = 2.0 * std::numbers::pi * kModulationHz / m_sampleRate;

    for (float& sample : buffer)
    {
        const float dry = sample;

        float input = m_predelay[m_predelayPosition];
        m_predelay[m_predelayPosition] = dry;
        m_predelayPosition = (m_predelayPosition + 1) % m_predelay.size();
        for (Diffuser& diffuser : m_diffusers)
        {
            const float delayed = diffuser.buffer[diffuser.position];
            const float v = input + diffuser.coefficient * delayed;
            diffuser.buffer[diffuser.position] = v;
            diffuser.position = (diffuser.position + 1) % diffuser.buffer.size();
            input = delayed - diffuser.coefficient * v;
        }

        // Leitura das linhas; as linhas 0 e 4 variam o tempo em quadratura.
        std::array<float, kLines> outputs{};
        m_modulationPhase += phaseStep;
        if (m_modulationPhase > 2.0 * std::numbers::pi) m_modulationPhase -= 2.0 * std::numbers::pi;
        float sum = 0.0f;
        for (std::size_t i = 0; i < kLines; ++i)
        {
            Line& line = m_lines[i];
            double delay = line.length;
            if (i == 0) delay += modulationDepth * (1.0 + std::sin(m_modulationPhase));
            if (i == 4) delay += modulationDepth * (1.0 + std::cos(m_modulationPhase));
            const double read = static_cast<double>(line.write) + static_cast<double>(line.buffer.size()) - delay;
            const auto whole = static_cast<std::size_t>(read);
            const float fraction = static_cast<float>(read - static_cast<double>(whole));
            const float a = line.buffer[whole % line.buffer.size()];
            const float b = line.buffer[(whole + 1) % line.buffer.size()];
            line.state = line.gain * (a + fraction * (b - a)) + line.pole * line.state;
            outputs[i] = line.state;
            sum += line.state;
        }

        // Householder: x - (2/N) soma(x), sem perda de energia.
        const float reflection = sum * (2.0f / static_cast<float>(kLines));
        float wet = 0.0f;
        for (std::size_t i = 0; i < kLines; ++i)
        {
            Line& line = m_lines[i];
            line.buffer[line.write] = outputs[i] - reflection + 0.5f * input;
            line.write = (line.write + 1) % line.buffer.size();
            wet += (i % 2 == 0 ? outputs[i] : -outputs[i]);
        }
        sample = dry * (1.0f - mix) + kWetGain * wet * mix;
    }
}
