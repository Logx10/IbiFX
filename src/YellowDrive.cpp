#include "YellowDrive.h"

#include <cmath>
#include <numbers>

namespace
{
constexpr double kDriveResistor = 33000.0;
constexpr double kDrivePot = 1e6;
constexpr double kGainLegResistor = 4700.0;
constexpr double kGainLegCapacitor = 47e-9;

constexpr double kToneInputResistor = 10000.0;
constexpr double kToneInputCapacitor = 18e-9;
constexpr double kToneFeedbackResistor = 10000.0;
constexpr double kToneFeedbackCapacitor = 10e-9;
constexpr double kTonePot = 20000.0;
constexpr double kToneWiperResistor = 470.0;
constexpr double kToneWiperCapacitor = 27e-9;

constexpr double kTableLimit = 2.0;
constexpr std::size_t kTableSteps = 512;
constexpr double kVoltageStep = kTableLimit / kTableSteps;
constexpr double kOutputDivider = 10000.0 / (4700.0 + 10000.0);

struct DiodeCurves
{
    using Curve = std::array<double, kTableSteps + 1>;
    Curve oneForward{};
    Curve twoForward{};
};

const DiodeCurves& diodeCurves()
{
    static const auto curves = [] {
        DiodeCurves result;
        // Parâmetros nominais de uma junção de silício a temperatura ambiente.
        constexpr double is = 2.52e-9;
        constexpr double nVt = 1.752 * 0.02585;
        for (std::size_t i = 0; i <= kTableSteps; ++i)
        {
            const double volts = kVoltageStep * i / nVt;
            result.oneForward[i] = is * (std::expm1(volts) - std::expm1(-volts * 0.5));
            result.twoForward[i] = is * (std::expm1(volts * 0.5) - std::expm1(-volts));
        }
        return result;
    }();
    return curves;
}

double feedbackVoltage(double current, double conductance)
{
    const auto& curves = diodeCurves();
    const auto& curve = current < 0.0 ? curves.twoForward : curves.oneForward;
    const double target = std::abs(current);
    // O resistor e os ramos de diodos estão em paralelo. Inverta
    // I = V/R + Idiodes(V) por busca monotônica e interpolação.
    const auto currentAt = [&](std::size_t i) { return curve[i] + kVoltageStep * i * conductance; };
    if (target >= currentAt(kTableSteps)) return std::copysign(kTableLimit, current);
    std::size_t low = 0;
    std::size_t high = kTableSteps;
    while (high - low > 1)
    {
        const std::size_t mid = (low + high) / 2;
        if (currentAt(mid) < target) low = mid;
        else high = mid;
    }
    const double bottom = currentAt(low);
    const double fraction = (target - bottom) / (currentAt(high) - bottom);
    return std::copysign((low + fraction) * kVoltageStep, current);
}

double removeLow(double input, double& low, double coefficient)
{
    low += coefficient * (input - low);
    return input - low;
}
}

YellowDrive::YellowDrive()
{
    m_parameters.emplace_back("drive", "Drive", 0.0f, 1.0f, 2.5f / 9.5f);
    m_parameters.emplace_back("tone", "Tone", 0.0f, 1.0f, 0.5f);
    diodeCurves();
    prepare(48000.0, 0);
}

const char* YellowDrive::name() const
{
    return "YellowDrive";
}

void YellowDrive::prepare(double sampleRate, int /*blockSize*/)
{
    m_rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    const double internalRate = m_rate * m_oversampler.factor();
    m_inputCoefficient = -std::expm1(-1.0 / (internalRate * 470000.0 * 47e-9));
    m_couplingCoefficient = -std::expm1(-1.0 / (internalRate * 100000.0 * 18e-9));
    // Acoplamento de saída aproximado. Remove também o DC da assimetria.
    m_outputCoefficient = -std::expm1(-2.0 * std::numbers::pi * 15.0 / m_rate);
    m_legCapResistance = 1.0 / (2.0 * internalRate * kGainLegCapacitor);
    m_legConductance = 1.0 / (kGainLegResistor + m_legCapResistance);
    m_drive.prepare(m_rate, kDefaultRampSeconds, m_parameters[0].defaultValue());
    m_tone.prepare(m_rate, kDefaultRampSeconds, m_parameters[1].defaultValue());
    reset();
}

void YellowDrive::reset()
{
    const float drive = m_parameters[0].value();
    const float tone = m_parameters[1].value();
    m_drive.snapTo(std::isfinite(drive) ? drive : m_parameters[0].defaultValue());
    m_tone.snapTo(std::isfinite(tone) ? tone : m_parameters[1].defaultValue());
    m_inputLow = m_couplingLow = m_outputLow = m_legState = 0.0;
    m_x.fill(0.0);
    m_y.fill(0.0);
    updateTone(m_tone.current());
    m_oversampler.reset();
}

void YellowDrive::updateTone(float position)
{
    const double t = position;
    const double wiper = (kToneWiperResistor + kTonePot * t * (1.0 - t)) * kToneWiperCapacitor;
    const double input = kToneInputResistor * kToneInputCapacitor;
    const double feedback = kToneFeedbackResistor * kToneFeedbackCapacitor;
    const double load = kToneInputResistor * (1.0 - t) * kToneWiperCapacitor;

    // O cursor carrega a entrada e injeta corrente na realimentação.
    // C6 em paralelo com R9 limita o ganho dessa corrente nos agudos.
    const double scale = 2.0 * m_rate;
    const double n1 = (wiper + feedback + kToneFeedbackResistor * t * kToneWiperCapacitor) * scale;
    const double n2 = wiper * feedback * scale * scale;
    const double d1 = (input + wiper + load + feedback) * scale;
    const double d2 = (input * wiper + feedback * (input + wiper + load)) * scale * scale;
    const double d3 = input * wiper * feedback * scale * scale * scale;
    const double den = 1.0 + d1 + d2 + d3;
    m_b = {(1.0 + n1 + n2) / den, (3.0 + n1 - n2) / den,
           (3.0 - n1 - n2) / den, (1.0 - n1 + n2) / den};
    m_a = {(3.0 + d1 - d2 - 3.0 * d3) / den, (3.0 - d1 - d2 + 3.0 * d3) / den,
           (1.0 - d1 + d2 - d3) / den};
}

float YellowDrive::processDrive(float sample, double conductance)
{
    const double buffered = removeLow(std::isfinite(sample) ? sample : 0.0f, m_inputLow, m_inputCoefficient);
    const double input = removeLow(buffered, m_couplingLow, m_couplingCoefficient);
    // C3 em série com R6, discretizado pela regra trapezoidal. A corrente
    // do ramo ao terra precisa voltar pela realimentação do op amp ideal.
    const double current = (input - m_legState) * m_legConductance;
    m_legState += 2.0 * m_legCapResistance * current;
    return static_cast<float>(input + feedbackVoltage(current, conductance));
}

double YellowDrive::processTone(double sample)
{
    double output = m_b[0] * sample;
    for (std::size_t i = 0; i < m_x.size(); ++i)
        output += m_b[i + 1] * m_x[i] - m_a[i] * m_y[i];
    m_x = {sample, m_x[0], m_x[1]};
    m_y = {output, m_y[0], m_y[1]};
    return output;
}

void YellowDrive::process(std::vector<float>& buffer)
{
    const float drive = m_parameters[0].value();
    const float tone = m_parameters[1].value();
    m_drive.setTarget(std::isfinite(drive) ? drive : m_parameters[0].defaultValue());
    m_tone.setTarget(std::isfinite(tone) ? tone : m_parameters[1].defaultValue());
    for (float& sample : buffer)
    {
        if (m_tone.isSmoothing()) updateTone(m_tone.nextValue());
        const double conductance = 1.0 / (kDriveResistor + kDrivePot * m_drive.nextValue());
        const double driven = m_oversampler.process(std::isfinite(sample) ? sample : 0.0f,
                                                    [this, conductance](float input) { return processDrive(input, conductance); });
        const double output = processTone(driven);
        sample = static_cast<float>(kOutputDivider * removeLow(output, m_outputLow, m_outputCoefficient));
    }
}
