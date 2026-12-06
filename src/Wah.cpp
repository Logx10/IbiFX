#include "Wah.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;

// Faixa do Ibanez WH-10 na chave de guitarra; a de baixo fica uma oitava
// abaixo.
constexpr float kLowestHz = 350.0f;
constexpr float kHighestHz = 2200.0f;
constexpr float kQ = 3.0f;
}

Wah::Wah()
{
    m_parameters.emplace_back("position", "Pedal", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("depth", "Depth", 6.0f, 12.0f, kDefaultDepthDb);
    m_parameters.emplace_back("range", "Range", 0.0f, 1.0f, 0.0f);
}

void Wah::setPosition(float position)
{
    m_parameters[0].setValue(position);
}

float Wah::position() const
{
    return m_parameters[0].value();
}

void Wah::setDepth(float depthDb)
{
    m_parameters[1].setValue(depthDb);
}

float Wah::depth() const
{
    return m_parameters[1].value();
}

void Wah::setRange(float range)
{
    m_parameters[2].setValue(range);
}

float Wah::centerFrequency(float position, float range)
{
    const float octaveDown = std::pow(0.5f, std::clamp(range, 0.0f, 1.0f));
    return octaveDown * kLowestHz * std::pow(kHighestHz / kLowestHz, std::clamp(position, 0.0f, 1.0f));
}

const char* Wah::name() const
{
    return "Wah";
}

void Wah::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    m_smoothedPosition.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[0].value());
    m_smoothedDepth.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_smoothedRange.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());
    reset();
}

void Wah::reset()
{
    m_ic1 = 0.0f;
    m_ic2 = 0.0f;
    m_smoothedPosition.snapTo(m_parameters[0].value());
    m_smoothedDepth.snapTo(m_parameters[1].value());
    m_smoothedRange.snapTo(std::round(m_parameters[2].value()));
    m_boost = std::pow(10.0f, m_smoothedDepth.current() / 20.0f) - 1.0f;
}

void Wah::process(std::vector<float>& buffer)
{
    m_smoothedPosition.setTarget(m_parameters[0].value());
    m_smoothedDepth.setTarget(m_parameters[1].value());
    // A chave tem duas posições; a rampa só evita o degrau ao trocar.
    m_smoothedRange.setTarget(std::round(m_parameters[2].value()));
    if (!m_smoothedDepth.isSmoothing())
        m_boost = std::pow(10.0f, m_smoothedDepth.current() / 20.0f) - 1.0f;

    constexpr float k = 1.0f / kQ;
    for (float& sample : buffer)
    {
        // O centro é recalculado a cada amostra: a forma TPT aguenta isso.
        const double center = centerFrequency(m_smoothedPosition.nextValue(), m_smoothedRange.nextValue());
        const float g = static_cast<float>(std::tan(kPi * center / m_sampleRate));
        if (m_smoothedDepth.isSmoothing())
            m_boost = std::pow(10.0f, m_smoothedDepth.nextValue() / 20.0f) - 1.0f;

        const float v3 = sample - m_ic2;
        const float v1 = (m_ic1 + g * v3) / (1.0f + g * (g + k));
        const float v2 = m_ic2 + g * v1;

        m_ic1 = 2.0f * v1 - m_ic1;
        m_ic2 = 2.0f * v2 - m_ic2;

        sample += m_boost * k * v1;
    }
}
