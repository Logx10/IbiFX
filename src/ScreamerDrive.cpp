#include "ScreamerDrive.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace
{
// Yeh, Abel e Smith, DAFx-07, seção 4.2. O capacitor de 47 nF dá
// um polo de ~720 Hz com R1. O potenciômetro altera R2, não esse polo.
constexpr double kR1 = 4700.0;
constexpr double kCapacitor = 47e-9;
constexpr float kFixedFeedback = 51000.0f;
constexpr float kDrivePot = 500000.0f;
// Aproximação suave dos diodos de silício, com 1 unidade digital por volt.
constexpr float kDiodeLimit = 0.55f;
}

ScreamerDrive::ScreamerDrive()
{
    m_parameters.emplace_back("drive", "Drive", 0.0f, 1.0f, 0.25f);
    prepare(48000.0, 0);
}

const char* ScreamerDrive::name() const
{
    return "ScreamerDrive";
}

void ScreamerDrive::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const double oversampledRate = rate * m_oversampler.factor();
    m_feedbackCoefficient = static_cast<float>(-std::expm1(-1.0 / (oversampledRate * kR1 * kCapacitor)));
    m_drive.prepare(rate, kDefaultRampSeconds, m_parameters[0].value());
    reset();
}

void ScreamerDrive::reset()
{
    m_drive.snapTo(m_parameters[0].value());
    m_feedbackLow = 0.0f;
    m_oversampler.reset();
}

double ScreamerDrive::smallSignalDb(double drive, double hz)
{
    // 1 + ganho * passa-alta de um polo, com tanh na região linear.
    const double gain = (kFixedFeedback + kDrivePot * std::clamp(drive, 0.0, 1.0)) / kR1;
    const std::complex<double> s(0.0, 2.0 * std::numbers::pi * hz * kR1 * kCapacitor);
    return 20.0 * std::log10(std::abs(1.0 + gain * s / (1.0 + s)));
}

void ScreamerDrive::process(std::vector<float>& buffer)
{
    m_drive.setTarget(m_parameters[0].value());
    for (float& sample : buffer)
    {
        const float gain = (kFixedFeedback + kDrivePot * m_drive.nextValue()) / static_cast<float>(kR1);
        sample = m_oversampler.process(sample, [this, gain](float input) {
            m_feedbackLow += m_feedbackCoefficient * (input - m_feedbackLow);
            const float high = input - m_feedbackLow;
            return input + kDiodeLimit * std::tanh(high * gain / kDiodeLimit);
        });
    }
}
