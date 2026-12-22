#include "AnalogEcho.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Interpolation.h"

namespace
{
constexpr double kMaxSeconds = 0.6;
constexpr double kFilterHz = 3000.0;
// Constante de tempo do deslize do atraso ao girar Time.
constexpr double kGlideSeconds = 0.15;
// Saturação suave do laço, perto de 1,2 unidade.
constexpr double kHeadroom = 1.2;
constexpr std::size_t kMargin = 4;
}

double AnalogEcho::Biquad::process(double input)
{
    const double output = b0 * input + z1;
    z1 = b1 * input - a1 * output + z2;
    z2 = b2 * input - a2 * output;
    return output;
}

AnalogEcho::AnalogEcho()
{
    m_parameters.emplace_back("time", "Time", 0.02f, static_cast<float>(kMaxSeconds), 0.32f);
    m_parameters.emplace_back("feedback", "Feedback", 0.0f, 0.95f, 0.38f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.28f);
}

const char* AnalogEcho::name() const
{
    return "AnalogEcho";
}

void AnalogEcho::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    m_line.assign(static_cast<std::size_t>(std::ceil(kMaxSeconds * m_sampleRate)) + kMargin, 0.0f);
    m_glide = 1.0 - std::exp(-1.0 / (kGlideSeconds * m_sampleRate));

    // Passa-baixa de Butterworth de segunda ordem em 3 kHz (RBJ, Q = 1/√2).
    const double w0 = 2.0 * std::numbers::pi * kFilterHz / m_sampleRate;
    const double alpha = std::sin(w0) / std::numbers::sqrt2;
    const double cosW0 = std::cos(w0);
    const double a0 = 1.0 + alpha;
    for (Biquad* filter : {&m_antiAlias, &m_reconstruction})
    {
        filter->b0 = (1.0 - cosW0) / 2.0 / a0;
        filter->b1 = (1.0 - cosW0) / a0;
        filter->b2 = filter->b0;
        filter->a1 = -2.0 * cosW0 / a0;
        filter->a2 = (1.0 - alpha) / a0;
    }
    m_feedback.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_mix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());
    reset();
}

void AnalogEcho::reset()
{
    std::fill(m_line.begin(), m_line.end(), 0.0f);
    m_writePosition = 0;
    m_antiAlias.z1 = m_antiAlias.z2 = m_reconstruction.z1 = m_reconstruction.z2 = 0.0;
    const double time = std::clamp(static_cast<double>(m_parameters[0].value()), 0.02, kMaxSeconds);
    m_delaySamples = time * m_sampleRate;
    m_feedback.snapTo(m_parameters[1].value());
    m_mix.snapTo(m_parameters[2].value());
}

void AnalogEcho::process(std::vector<float>& buffer)
{
    if (m_line.empty()) return;
    const double target = std::clamp(static_cast<double>(m_parameters[0].value()), 0.02, kMaxSeconds) * m_sampleRate;
    m_feedback.setTarget(m_parameters[1].value());
    m_mix.setTarget(m_parameters[2].value());
    const std::size_t size = m_line.size();

    for (float& sample : buffer)
    {
        // O atraso desliza até o alvo, como o clock do BBD.
        m_delaySamples += m_glide * (target - m_delaySamples);
        double read = static_cast<double>(m_writePosition) - m_delaySamples;
        if (read < 0.0) read += static_cast<double>(size);
        const auto base = static_cast<std::size_t>(read);
        const float fraction = static_cast<float>(read - static_cast<double>(base));
        const float delayed = hermite(m_line[(base + size - 1) % size], m_line[base % size],
                                      m_line[(base + 1) % size], m_line[(base + 2) % size], fraction);

        // Filtro de reconstrução na saída do BBD: é o eco que se ouve e o
        // que volta pela realimentação.
        const double echo = m_reconstruction.process(delayed);
        const double dry = std::isfinite(sample) ? sample : 0.0;
        const double loop = dry + m_feedback.nextValue() * kHeadroom * std::tanh(echo / kHeadroom);
        m_line[m_writePosition] = static_cast<float>(m_antiAlias.process(loop));

        const double mix = m_mix.nextValue();
        sample = static_cast<float>(dry * (1.0 - mix) + echo * mix);
        m_writePosition = (m_writePosition + 1) % size;
    }
}
