#include "CleanBoost.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
constexpr double kFeedbackResistor = 56000.0;
constexpr double kFeedbackCapacitor = 47e-12;
constexpr double kGainPot = 500000.0;
constexpr double kGainLegResistor = 2700.0;
constexpr double kGainLegCapacitor = 4.7e-6;
constexpr double kInputTimeConstant = 10e6 * 100e-9;
constexpr double kOutputResistor = 470.0;
constexpr double kOutputLoad = 10000.0;
constexpr double kOutputCapacitor = 15e-6;
constexpr double kOutputRatio = kOutputLoad / (kOutputResistor + kOutputLoad);
constexpr double kGainBandwidth = 1e6;

// +6 dBV no jack corresponde a 1,995 V RMS, ou 2,822 V de pico em seno.
// A escala nominal do modelo é uma unidade digital por volt.
constexpr double kOutputLimit = 1.9952623149688795 * std::numbers::sqrt2 / kOutputRatio;
constexpr double kKnee = 0.12;

double limitSwing(double input)
{
    const double magnitude = std::abs(input);
    constexpr double onset = kOutputLimit - kKnee;
    if (magnitude <= onset) return input;
    const double over = std::min(magnitude - onset, 2.0 * kKnee);
    const double limited = onset + over * (1.0 - over / (4.0 * kKnee));
    return std::copysign(limited, input);
}
}

CleanBoost::CleanBoost()
{
    m_parameters.emplace_back("gain", "Gain", 0.0f, 1.0f, positionForGain(2.0f));
    prepare(48000.0, 0);
}

const char* CleanBoost::name() const
{
    return "CleanBoost";
}

float CleanBoost::positionForGain(float gain)
{
    const double target = std::isfinite(gain) ? gain : 2.0;
    constexpr double minimum = kOutputRatio * (1.0 + kFeedbackResistor / (kGainLegResistor + kGainPot));
    constexpr double maximum = kOutputRatio * (1.0 + kFeedbackResistor / kGainLegResistor);
    const double bounded = std::clamp(target, minimum, maximum);
    const double pot = kFeedbackResistor / (bounded / kOutputRatio - 1.0) - kGainLegResistor;
    return static_cast<float>(1.0 - std::log1p(80.0 * pot / kGainPot) / std::log(81.0));
}

void CleanBoost::Rc::configure(double rate, double timeConstant)
{
    coefficient = 1.0 / (1.0 + 2.0 * rate * timeConstant);
}

double CleanBoost::Rc::lowPass(double input)
{
    const double change = coefficient * (input - state);
    const double output = state + change;
    state = output + change;
    return output;
}

void CleanBoost::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    m_internalRate = rate * m_oversampler.factor();
    m_input.configure(m_internalRate, kInputTimeConstant);
    m_feedback.configure(m_internalRate, kFeedbackResistor * kFeedbackCapacitor);
    m_output.configure(m_internalRate, (kOutputResistor + kOutputLoad) * kOutputCapacitor);
    m_gain.prepare(rate, kDefaultRampSeconds, m_parameters[0].defaultValue());
    reset();
}

void CleanBoost::reset()
{
    const auto& gain = m_parameters[0];
    const float position = gain.value();
    m_gain.snapTo(std::isfinite(position) ? position : gain.defaultValue());
    updateGain(m_gain.current());
    m_input.state = m_gainLeg.state = m_feedback.state = m_opAmp.state = m_output.state = 0.0;
    m_oversampler.reset();
}

void CleanBoost::updateGain(float position)
{
    // Potenciômetro reverso de 500 kΩ, aproximado por 50 kΩ no meio.
    const double pot = kGainPot * std::expm1(std::log(81.0) * (1.0 - position)) / 80.0;
    const double groundResistance = kGainLegResistor + pot;
    m_feedbackGain = kFeedbackResistor / groundResistance;
    m_gainLeg.configure(m_internalRate, groundResistance * kGainLegCapacitor);
    // Aproximação de um polo para a largura de banda do TL061 em malha fechada.
    const double opAmpTimeConstant = (1.0 + m_feedbackGain) / (2.0 * std::numbers::pi * kGainBandwidth);
    m_opAmp.configure(m_internalRate, opAmpTimeConstant);
}

float CleanBoost::processSample(float input)
{
    const double acInput = m_input.highPass(std::isfinite(input) ? input : 0.0f);
    const double feedback = m_feedback.lowPass(m_feedbackGain * m_gainLeg.highPass(acInput));
    const double amplified = m_opAmp.lowPass(acInput + feedback);
    return static_cast<float>(kOutputRatio * m_output.highPass(limitSwing(amplified)));
}

void CleanBoost::process(std::vector<float>& buffer)
{
    const auto& gain = m_parameters[0];
    const float position = gain.value();
    m_gain.setTarget(std::isfinite(position) ? position : gain.defaultValue());
    for (float& sample : buffer)
    {
        if (m_gain.isSmoothing()) updateGain(m_gain.nextValue());
        sample = m_oversampler.process(std::isfinite(sample) ? sample : 0.0f,
                                      [this](float input) { return processSample(input); });
    }
}
