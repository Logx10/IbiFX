#include "RodentDrive.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
constexpr std::array kBranchResistance{47.0, 560.0};
constexpr std::array kBranchCapacitance{2.2e-6, 4.7e-6};
constexpr double kFeedbackCapacitance = 100e-12;
constexpr double kDistortionPot = 100000.0;
constexpr double kInputTimeConstant = 1e6 * 22e-9;

// Valores nominais do modelo reduzido do LM308, com polarização subtraída.
constexpr double kGainBandwidth = 1e6;
constexpr double kSlewRate = 0.3e6;
constexpr double kOutputSwing = 3.5;

constexpr std::size_t kTableIntervals = 1024;

const std::array<double, kTableIntervals + 1>& diodeCurve()
{
    // Vsrc = Vd + Rs * 2 Is sinh(Vd / (n Vt)).
    // Resolve na inicialização e interpola no áudio. Diodos de silício casados,
    // Rs = 1 kOhm e parâmetros nominais de junção a temperatura ambiente.
    static const auto curve = [] {
        constexpr double seriesResistance = 1000.0;
        constexpr double saturationCurrent = 2.52e-9;
        constexpr double junctionVoltage = 1.752 * 0.02585;
        std::array<double, kTableIntervals + 1> values{};
        for (std::size_t i = 1; i < values.size(); ++i)
        {
            const double source = kOutputSwing * i / kTableIntervals;
            double low = 0.0;
            double high = source;
            for (int iteration = 0; iteration < 30; ++iteration)
            {
                const double voltage = (low + high) * 0.5;
                const double current = 2.0 * saturationCurrent * std::sinh(voltage / junctionVoltage);
                if (voltage + seriesResistance * current < source)
                    low = voltage;
                else
                    high = voltage;
            }
            values[i] = (low + high) * 0.5;
        }
        return values;
    }();
    return curve;
}
}

RodentDrive::RodentDrive()
{
    m_parameters.emplace_back("distortion", "Distortion", 0.0f, 1.0f, 0.35f);
    diodeCurve();
    prepare(48000.0, 0);
}

const char* RodentDrive::name() const
{
    return "RodentDrive";
}

void RodentDrive::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0;
    const double internalRate = rate * m_oversampler.factor();
    m_inputCoefficient = -std::expm1(-1.0 / (internalRate * kInputTimeConstant));
    m_opAmpStep = 2.0 * std::numbers::pi * kGainBandwidth / internalRate;
    m_slewStep = kSlewRate / internalRate;
    for (std::size_t i = 0; i < kBranchResistance.size(); ++i)
    {
        const double capacitorResistance = 1.0 / (internalRate * kBranchCapacitance[i]);
        m_branchConductance[i] = 1.0 / (kBranchResistance[i] + capacitorResistance);
        m_branchStep[i] = capacitorResistance * m_branchConductance[i];
    }
    m_feedbackCapConductance = internalRate * kFeedbackCapacitance;
    m_distortion.prepare(rate, kDefaultRampSeconds, m_parameters[0].defaultValue());
    reset();
}

void RodentDrive::reset()
{
    const float position = m_parameters[0].value();
    m_distortion.snapTo(std::isfinite(position) ? position : m_parameters[0].defaultValue());
    updateFeedback(m_distortion.current());
    m_inputLow = m_output = m_feedbackVoltage = 0.0;
    m_branchVoltage.fill(0.0);
    m_oversampler.reset();
}

void RodentDrive::updateFeedback(float position)
{
    // Taper estimado de 10% no meio. O ohm residual evita curto numérico.
    const double resistance = 1.0 + kDistortionPot * std::expm1(std::log(81.0) * position) / 80.0;
    m_feedbackConductance = 1.0 / resistance + m_feedbackCapConductance;
    m_nodeResistance = 1.0 / (m_feedbackConductance + m_branchConductance[0] + m_branchConductance[1]);
    m_opAmpDenominator = 1.0 + m_opAmpStep * m_feedbackConductance * m_nodeResistance;
}

float RodentDrive::processOversampled(float input)
{
    if (!std::isfinite(input)) input = 0.0f;
    m_inputLow += m_inputCoefficient * (input - m_inputLow);
    const double ac = input - m_inputLow;

    // As correntes dos dois RCs e do capacitor de realimentação determinam
    // a tensão no pino inversor. Resolva o nó e o integrador do op amp na
    // mesma subamostra por Euler implícito.
    const double history = m_branchConductance[0] * m_branchVoltage[0]
                         + m_branchConductance[1] * m_branchVoltage[1]
                         - m_feedbackCapConductance * m_feedbackVoltage;
    const double target = (m_output + m_opAmpStep * (ac - history * m_nodeResistance))
                        / m_opAmpDenominator;
    m_output = std::clamp(m_output + std::clamp(target - m_output, -m_slewStep, m_slewStep),
                          -kOutputSwing, kOutputSwing);
    const double inverting = (m_feedbackConductance * m_output + history) * m_nodeResistance;
    for (std::size_t i = 0; i < m_branchVoltage.size(); ++i)
        m_branchVoltage[i] += m_branchStep[i] * (inverting - m_branchVoltage[i]);
    m_feedbackVoltage = m_output - inverting;

    const auto& curve = diodeCurve();
    const double index = std::abs(m_output) * (kTableIntervals / kOutputSwing);
    const auto lower = std::min(static_cast<std::size_t>(index), kTableIntervals - 1);
    const double voltage = std::lerp(curve[lower], curve[lower + 1], index - lower);
    return static_cast<float>(std::copysign(voltage, m_output));
}

void RodentDrive::process(std::vector<float>& buffer)
{
    const float distortion = m_parameters[0].value();
    m_distortion.setTarget(std::isfinite(distortion) ? distortion : m_parameters[0].defaultValue());
    for (float& sample : buffer)
    {
        if (m_distortion.isSmoothing()) updateFeedback(m_distortion.nextValue());
        const float input = std::isfinite(sample) ? sample : 0.0f;
        sample = m_oversampler.process(input, [this](float oversampled) { return processOversampled(oversampled); });
    }
}
