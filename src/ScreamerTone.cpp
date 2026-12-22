#include "ScreamerTone.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace
{
// Fig. 15 de Yeh, Abel e Smith, DAFx-07. As duas metades do pot
// ligam o cursor às entradas + e - do op amp, à mesma tensão AC.
constexpr double kInputResistor = 1000.0;
constexpr double kBiasResistor = 10000.0;
constexpr double kInputCapacitor = 220e-9;
constexpr double kTonePot = 20000.0;
constexpr double kWiperResistor = 220.0;
constexpr double kWiperCapacitor = 220e-9;
constexpr double kFeedbackResistor = 1000.0;
}

ScreamerTone::ScreamerTone()
{
    m_parameters.emplace_back("tone", "Tone", 0.0f, 1.0f, 0.5f);
    prepare(48000.0, 0);
}

const char* ScreamerTone::name() const
{
    return "ScreamerTone";
}

void ScreamerTone::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    m_bilinearScale = 2.0 * rate;
    m_tone.prepare(rate, kDefaultRampSeconds, m_parameters[0].value());
    reset();
}

void ScreamerTone::reset()
{
    m_tone.snapTo(m_parameters[0].value());
    updateCoefficients(m_tone.current());
    m_x1 = m_x2 = m_y1 = m_y2 = 0.0;
}

namespace
{
// H(s) = (1 + n1*s) / (d0 + d1*s + d2*s²).
struct Analog
{
    double n1, d0, d1, d2;
};

Analog analog(double t)
{
    const double parallelPot = kTonePot * t * (1.0 - t);
    const double tauWiper = (kWiperResistor + parallelPot) * kWiperCapacitor;
    const double tauInput = kInputResistor * kInputCapacitor;

    // Com o op amp ideal, a corrente do cursor se divide em 1-t no
    // lado de entrada e t no lado de realimentação. O primeiro carrega
    // o filtro de entrada e o segundo aumenta o ganho do op amp.
    const double d0 = 1.0 + kInputResistor / kBiasResistor;
    return {tauWiper + kFeedbackResistor * t * kWiperCapacitor, d0,
            tauInput + d0 * tauWiper + kInputResistor * (1.0 - t) * kWiperCapacitor, tauInput * tauWiper};
}
}

double ScreamerTone::responseDb(double position, double hz)
{
    const Analog h = analog(std::clamp(position, 0.0, 1.0));
    const std::complex<double> s(0.0, 2.0 * std::numbers::pi * hz);
    return 20.0 * std::log10(std::abs((1.0 + h.n1 * s) / (h.d0 + h.d1 * s + h.d2 * s * s)));
}

float ScreamerTone::positionForTrebleCut(double db)
{
    const auto cut = [](double t) { return responseDb(t, 4000.0) - responseDb(t, 220.0); };
    double low = 0.0, high = 1.0;
    if (db <= cut(low)) return 0.0f;
    if (db >= cut(high)) return 1.0f;
    for (int i = 0; i < 40; ++i)
    {
        const double middle = 0.5 * (low + high);
        (cut(middle) < db ? low : high) = middle;
    }
    return static_cast<float>(0.5 * (low + high));
}

void ScreamerTone::updateCoefficients(float position)
{
    const Analog h = analog(position);

    // Transformada bilinear s = 2*Fs*(1-z^-1)/(1+z^-1).
    const double linear = h.d1 * m_bilinearScale;
    const double quadratic = h.d2 * m_bilinearScale * m_bilinearScale;
    const double zero = h.n1 * m_bilinearScale;
    const double scale = 1.0 / (h.d0 + linear + quadratic);
    m_b0 = (1.0 + zero) * scale;
    m_b1 = 2.0 * scale;
    m_b2 = (1.0 - zero) * scale;
    m_a1 = 2.0 * (h.d0 - quadratic) * scale;
    m_a2 = (h.d0 - linear + quadratic) * scale;
}

void ScreamerTone::process(std::vector<float>& buffer)
{
    const float initialTone = m_tone.current();
    m_tone.setTarget(m_parameters[0].value());
    if (m_tone.current() != initialTone) updateCoefficients(m_tone.current());
    for (float& sample : buffer)
    {
        if (m_tone.isSmoothing()) updateCoefficients(m_tone.nextValue());

        // Históricos de entrada e saída, preservados ao girar o Tone.
        const double input = sample;
        const double output = m_b0 * input + m_b1 * m_x1 + m_b2 * m_x2
                            - m_a1 * m_y1 - m_a2 * m_y2;
        m_x2 = m_x1;
        m_x1 = input;
        m_y2 = m_y1;
        m_y1 = output;
        sample = static_cast<float>(output);
    }
}
