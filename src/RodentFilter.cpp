#include "RodentFilter.h"

#include <cmath>

namespace
{
constexpr double kSeriesResistance = 1500.0;
constexpr double kPotResistance = 100000.0;
constexpr double kCapacitance = 3.3e-9;
}

RodentFilter::RodentFilter()
{
    m_parameters.emplace_back("position", "Filter", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("taper", "Filter Taper", 0.0f, 1.0f, 0.0f);  // 1 é o curso linear; ausente em presets antigos
    prepare(48000.0, 0);
}

const char* RodentFilter::name() const
{
    return "RodentFilter";
}

void RodentFilter::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    m_position.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[0].value());
    reset();
}

void RodentFilter::reset()
{
    m_position.snapTo(m_parameters[0].value());
    updateCoefficients(m_position.current());
    m_previousInput = 0.0;
    m_previousOutput = 0.0;
}

void RodentFilter::updateCoefficients(float position)
{
    // Audio taper aproximado: 10% da resistencia no meio do curso.
    // H(s) = 1 / (1 + R*C*s), discretizado por transformada bilinear.
    // No curso linear (taper 1) o meio já corta perto de 940 Hz.
    const double fraction = m_parameters[1].value() >= 0.5f
        ? position : (std::pow(81.0, static_cast<double>(position)) - 1.0) / 80.0;
    const double resistance = kSeriesResistance + kPotResistance * fraction;
    const double k = 2.0 * m_sampleRate * resistance * kCapacitance;
    m_b = 1.0 / (1.0 + k);
    m_a = (k - 1.0) / (k + 1.0);
}

void RodentFilter::process(std::vector<float>& buffer)
{
    m_position.setTarget(m_parameters[0].value());
    if (!m_position.isSmoothing()) updateCoefficients(m_position.current());

    for (float& sample : buffer)
    {
        if (m_position.isSmoothing()) updateCoefficients(m_position.nextValue());
        const double input = sample;
        const double output = m_b * (input + m_previousInput) + m_a * m_previousOutput;
        m_previousInput = input;
        m_previousOutput = output;
        sample = static_cast<float>(output);
    }
}
