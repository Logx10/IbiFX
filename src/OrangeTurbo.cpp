#include "OrangeTurbo.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
constexpr double kPeakResistance = 22000.0;
constexpr double kPeakGroundCap = 1e-9;
constexpr double kPeakFeedbackCap = 47e-9;
constexpr double kNotchGroundCap = 10e-9;
constexpr double kNotchBridgeCap = 4.7e-9;
constexpr double kClipInputMax = 4.0;
constexpr std::size_t kClipSteps = 512;

const std::array<double, kClipSteps + 1>& siliconCurve()
{
    // Modelo nominal: Vfonte = Vd + 4,7 kΩ * 2 Is sinh(Vd / (n Vt)).
    static const auto curve = [] {
        std::array<double, kClipSteps + 1> values{};
        for (std::size_t i = 1; i < values.size(); ++i)
        {
            const double source = kClipInputMax * i / kClipSteps;
            double low = 0.0;
            double high = source;
            for (int step = 0; step < 25; ++step)
            {
                const double diode = (low + high) * 0.5;
                if (diode + 4700.0 * 5.04e-9 * std::sinh(diode / 0.04529) < source)
                    low = diode;
                else
                    high = diode;
            }
            values[i] = (low + high) * 0.5;
        }
        return values;
    }();
    return curve;
}

double silicon(double input)
{
    const auto& curve = siliconCurve();
    const double index = std::min(std::abs(input), kClipInputMax) * (kClipSteps / kClipInputMax);
    const auto lower = std::min(static_cast<std::size_t>(index), kClipSteps - 1);
    return std::copysign(std::lerp(curve[lower], curve[lower + 1], index - lower), input);
}

double softLimit(double input, double low, double high)
{
    const double limit = input < 0.0 ? low : high;
    return limit * std::tanh(input / limit);
}
}

OrangeTurbo::OrangeTurbo()
{
    m_parameters.emplace_back("distortion", "Dist", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("tone", "Tone", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("level", "Level", 0.0f, 1.0f, 0.25f);
    m_parameters.emplace_back("mode", "Turbo", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("taper", "Dist Taper", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o curso de antes
    siliconCurve();
    prepare(48000.0, 0);
}

const char* OrangeTurbo::name() const
{
    return "OrangeTurbo";
}

void OrangeTurbo::Rc::configure(double rate, double timeConstant)
{
    coefficient = 1.0 / (1.0 + 2.0 * rate * timeConstant);
}

double OrangeTurbo::Rc::lowPass(double input)
{
    const double change = coefficient * (input - state);
    const double output = state + change;
    state = output + change;
    return output;
}

void OrangeTurbo::Biquad::configure(double rate, double n0, double n1, double n2, double d1, double d2)
{
    const double k = 2.0 * rate;
    const double den = 1.0 + d1 * k + d2 * k * k;
    b0 = (n0 + n1 * k + n2 * k * k) / den;
    b1 = 2.0 * (n0 - n2 * k * k) / den;
    b2 = (n0 - n1 * k + n2 * k * k) / den;
    a1 = 2.0 * (1.0 - d2 * k * k) / den;
    a2 = (1.0 - d1 * k + d2 * k * k) / den;
}

double OrangeTurbo::Biquad::process(double input)
{
    const double output = b0 * input + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1;
    x1 = input;
    y2 = y1;
    y1 = output;
    return output;
}

void OrangeTurbo::FirstOrder::configure(double rate, double n0, double n1, double d1)
{
    const double k = 2.0 * rate;
    const double den = 1.0 + d1 * k;
    b0 = (n0 + n1 * k) / den;
    b1 = (n0 - n1 * k) / den;
    a1 = (1.0 - d1 * k) / den;
}

double OrangeTurbo::FirstOrder::process(double input)
{
    const double output = b0 * input + b1 * x1 - a1 * y1;
    x1 = input;
    y1 = output;
    return output;
}

void OrangeTurbo::prepare(double sampleRate, int /*blockSize*/)
{
    m_rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    const double rate = m_rate * m_oversampler.factor();
    m_input.configure(rate, 1e6 * 47e-9); // R16/C12
    m_booster.configure(rate, (220.0 * 1500.0 / 1720.0) * 10e-6); // R66/R67/C42
    m_modeOneInput.configure(rate, 100000.0 * 47e-9); // R61/C39
    m_modeTwoBright.configure(rate, 20000.0 * 2.2e-9); // C41 e carga equivalente
    m_modeTwoCoupling.configure(rate, 20000.0 * 22e-9); // C45 e carga equivalente
    // Seguidor Q23 ideal. C43 volta à junção dos dois resistores.
    m_modeTwoPeak.configure(rate, 1.0, 0.0, 0.0, 2.0 * kPeakResistance * kPeakGroundCap,
                           kPeakResistance * kPeakResistance * kPeakGroundCap * kPeakFeedbackCap);
    m_feedbackBass.configure(rate, 1000.0 * 220e-9); // R54/C33
    m_coupling.configure(m_rate, 15000.0 * 10e-6); // C36/R58
    m_outputTreble.configure(m_rate, 10000.0 * 1e-9); // R42/C26
    // R33/R44, ponte C28 e C21 para terra no modo I, com saída sem carga.
    const double bridge = 2.0 * kPeakResistance * kNotchBridgeCap;
    const double shunt = kPeakResistance * kNotchGroundCap;
    const double square = kPeakResistance * kPeakResistance * kNotchGroundCap * kNotchBridgeCap;
    m_modeOneNotch.configure(m_rate, 1.0, bridge, square, bridge + shunt, square);
    // Aproximação de carga do estágio de saída de R41/C25.
    m_outputShelf.configure(m_rate, 1.0, 10000.0 * 6.8e-9, 20000.0 * 6.8e-9);
    m_distortion.prepare(m_rate, kDefaultRampSeconds, 0.5f);
    m_tone.prepare(m_rate, kDefaultRampSeconds, 0.5f);
    m_level.prepare(m_rate, kDefaultRampSeconds, 0.25f);
    m_mode.prepare(m_rate, kDefaultRampSeconds, 1.0f);
    reset();
}

void OrangeTurbo::reset()
{
    const auto value = [this](std::size_t i) {
        const auto& p = m_parameters[i];
        return std::isfinite(p.value()) ? p.value() : p.defaultValue();
    };
    m_distortion.snapTo(value(0));
    m_tone.snapTo(value(1));
    m_level.snapTo(value(2));
    m_mode.snapTo(value(3) >= 0.5f ? 1.0f : 0.0f);
    updateDistortion(m_distortion.current());
    updateTone(m_tone.current());
    for (auto* rc : {&m_input, &m_booster, &m_modeOneInput, &m_modeTwoBright, &m_modeTwoCoupling, &m_feedbackBass,
                    &m_feedbackDiodes, &m_feedbackCap, &m_coupling, &m_outputTreble})
        rc->state = 0.0;
    for (auto* filter : {&m_modeTwoPeak, &m_modeOneNotch})
        filter->x1 = filter->x2 = filter->y1 = filter->y2 = 0.0;
    m_toneStage.x1 = m_toneStage.y1 = m_outputShelf.x1 = m_outputShelf.y1 = 0.0;
    m_oversampler.reset();
}

void OrangeTurbo::updateDistortion(float value)
{
    // Curso por medição (docs/plano-revisao-pedais.md): a distorção cresce devagar até o
    // meio e guarda a força para o fim. No curso antigo, o 2 já era quase tudo.
    m_gradual = gradual();
    if (m_gradual) value = 0.10f + 0.15f * value + 0.45f * value * value * value * value * value;
    const double resistance = 1000.0 + 250000.0 * std::expm1(std::log(81.0) * value) / 80.0;
    m_feedbackGain = resistance / 1000.0;
    const double rate = m_rate * m_oversampler.factor();
    m_feedbackDiodes.configure(rate, resistance * 2.2e-9); // C34
    m_feedbackCap.configure(rate, resistance * 100e-12); // C32
}

void OrangeTurbo::updateTone(float value)
{
    // Q13 aproximado por ganho inversor ideal. O cursor vê as duas
    // metades do pot em paralelo e injeta corrente por C37 no nó de soma.
    const double bright = 1000.0 + 100000.0 * (1.0 - value);
    const double dark = 4700.0 + 100000.0 * value;
    const double parallel = bright * dark / (bright + dark);
    constexpr double cap = 6.8e-9;
    constexpr double gain = 33000.0 / 15000.0;
    const double num = gain * (parallel + 15000.0 * dark / (bright + dark)) * cap;
    const double den = (parallel + 33000.0 * bright / (bright + dark)) * cap;
    m_toneStage.configure(m_rate, gain, num, den);
}

float OrangeTurbo::processDrive(float sample, double mode)
{
    const double input = silicon(m_input.highPass(std::isfinite(sample) ? sample : 0.0f));
    const double boosted = softLimit(1.47 * input + 10.0 * m_booster.highPass(input), 3.0, 3.0);
    const double direct = m_modeOneInput.highPass(boosted);
    const double peak = m_modeTwoCoupling.highPass(m_modeTwoPeak.process(boosted));
    const double bright = m_modeTwoBright.highPass(boosted);
    const double routed = std::lerp(direct, 0.48 * (peak + bright), mode);
    const double feedback = m_feedbackCap.lowPass(m_feedbackGain * m_feedbackBass.highPass(routed));
    const double feedbackTreble = m_feedbackDiodes.highPass(feedback);
    // Em I, os diodos de feedback limitam a parcela que passa por C34.
    const double softened = feedback + silicon(feedbackTreble) - feedbackTreble;
    const double output = softLimit(routed + std::lerp(softened, feedback, mode), 2.8, 3.5);
    return static_cast<float>(silicon(output));
}

void OrangeTurbo::process(std::vector<float>& buffer)
{
    const auto value = [this](std::size_t i) {
        const auto& p = m_parameters[i];
        const float target = p.value();
        return std::isfinite(target) ? target : p.defaultValue();
    };
    m_distortion.setTarget(value(0));
    m_tone.setTarget(value(1));
    m_level.setTarget(value(2));
    m_mode.setTarget(value(3) >= 0.5f ? 1.0f : 0.0f);

    for (float& sample : buffer)
    {
        if (m_distortion.isSmoothing() || gradual() != m_gradual) updateDistortion(m_distortion.nextValue());
        if (m_tone.isSmoothing()) updateTone(m_tone.nextValue());
        const double mode = m_mode.nextValue();
        const double drive = m_oversampler.process(std::isfinite(sample) ? sample : 0.0f,
                                                  [this, mode](float input) { return processDrive(input, mode); });
        const double tone = m_toneStage.process(m_coupling.highPass(drive));
        const double filtered = std::lerp(m_modeOneNotch.process(tone), tone, mode);
        sample = static_cast<float>(m_level.nextValue() * m_outputTreble.lowPass(m_outputShelf.process(filtered)));
    }
}
