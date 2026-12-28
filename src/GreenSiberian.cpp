#include "GreenSiberian.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kBattery = 9.0;
constexpr double kBaseResistor = 100000.0;
constexpr double kBaseFeedbackResistor = 470000.0;
constexpr double kCollectorResistor = 12000.0;
constexpr double kEmitterResistor = 390.0;
constexpr double kBeta = 180.0; // ganho nominal dos NPN no modelo incremental
constexpr double kJunctionDc = 0.65;
constexpr double kThermalVoltage = 0.02585;
constexpr double kSustainPot = 100000.0;
constexpr double kSustainMinimum = 1000.0;
constexpr double kTonePot = 100000.0;
constexpr double kLowConductance = 1.0 / 20000.0;
constexpr double kHighConductance = 1.0 / 22000.0;
constexpr double kRecoveryEmitter = 2700.0;
constexpr double kRecoveryCollector = 10000.0;
constexpr double kVolumePot = 100000.0;
// Escala nominal de saída do IbiFX para a excursão do estágio de recuperação.
constexpr double kOutputVoltsPerUnit = 6.0;
// Voz 1 (docs/plano-revisao-pedais.md): devolve boa parte da divisão acima, para o
// pedal sair mais alto que a guitarra e empurrar o amp.
constexpr float kVoicedLevel = 4.2f;
// Voz 2: mais sustain. O Sustain ganha até 19 dB do 2,5 ao 7,5. Com esse ganho, o grave
// passaria limpo pelos 47 nF em série com os diodos e bateria no transistor: a malha
// leva 1 µF, como nos Muffs americanos, e o grave satura junto com o resto.
constexpr double kDiodeCap = 47e-9, kSustainedDiodeCap = 1e-6;
constexpr double kSustainedExtraDb = 19.0, kSustainedFrom = 0.25, kSustainedTravel = 0.5;
constexpr float kSustainedLevel = 5.35f;
constexpr double kDiodeTableVoltage = 128.0;

constexpr double kRecoveryBaseBias = kBattery * kBaseResistor / (kBaseResistor + kBaseFeedbackResistor);
constexpr double kRecoveryBiasResistance = 1.0 / (1.0 / kBaseResistor + 1.0 / kBaseFeedbackResistor);
constexpr double kRecoveryEmitterCurrent = (kRecoveryBaseBias - kJunctionDc)
    / (kRecoveryEmitter + kRecoveryBiasResistance / (kBeta + 1.0));
constexpr double kRecoveryCollectorDc = kBattery - kRecoveryCollector * kRecoveryEmitterCurrent * kBeta / (kBeta + 1.0);
constexpr double kRecoveryEmitterDc = kRecoveryEmitter * kRecoveryEmitterCurrent;
constexpr double kRecoveryEmitterAc = kRecoveryEmitter + kThermalVoltage / kRecoveryEmitterCurrent;
constexpr double kRecoveryInput = 1.0 / (1.0 / kRecoveryBiasResistance + 1.0 / ((kBeta + 1.0) * kRecoveryEmitterAc));
constexpr double kRecoveryGain = (kBeta / (kBeta + 1.0))
    / (kRecoveryEmitterAc * (1.0 / kRecoveryCollector + 1.0 / kVolumePot));

float controlValue(const Parameter& parameter)
{
    const float value = parameter.value();
    return std::isfinite(value) ? value : parameter.defaultValue();
}
}

GreenSiberian::GreenSiberian()
{
    m_parameters.emplace_back("sustain", "Sustain", 0.0f, 1.0f, 2.0f / 7.0f);
    m_parameters.emplace_back("tone", "Tone", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("volume", "Volume", 0.0f, 1.0f, 0.6f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 2.0f, 0.0f);  // ausente em presets antigos: o volume de antes
    prepare(48000.0, 0);
}

const char* GreenSiberian::name() const
{
    return "GreenSiberian";
}

void GreenSiberian::Stage::prepare(double rate, double inputResistance, double collectorLoad)
{
    // Ponto de repouso com os capacitores abertos. R de coletor realimenta a base.
    constexpr double emitterPerBase = 1.0 / (kEmitterResistor * (kBeta + 1.0));
    constexpr double feedbackFactor = kBaseFeedbackResistor + kCollectorResistor;
    const double baseDc = (kBattery + (feedbackFactor + kCollectorResistor * kBeta) * emitterPerBase * kJunctionDc)
        / (1.0 + feedbackFactor / kBaseResistor + (feedbackFactor + kCollectorResistor * kBeta) * emitterPerBase);
    const double emitterDc = baseDc - kJunctionDc;
    const double collectorDc = baseDc + kBaseFeedbackResistor
        * (baseDc / kBaseResistor + (baseDc - kJunctionDc) * emitterPerBase);
    minimum = emitterDc + 0.2 - collectorDc;
    maximum = kBattery - collectorDc;

    // Modelo incremental do emissor comum com degeneração. A corrente de
    // coletor depende da tensão na base, e o coletor tem excursão limitada.
    const double emitterAc = kEmitterResistor + kThermalVoltage * kEmitterResistor / emitterDc;
    const double transconductance = kBeta / ((kBeta + 1.0) * emitterAc);
    const double inputCapResistance = 1.0 / (rate * 100e-9);
    inputConductance = 1.0 / (inputResistance + inputCapResistance);
    inputStep = inputCapResistance * inputConductance;
    millerConductance = rate * 500e-12;
    feedbackConductance = 1.0 / kBaseFeedbackResistor + millerConductance;
    baseConductance = inputConductance + 1.0 / kBaseResistor + transconductance / kBeta + feedbackConductance;
    collectorConductance = 1.0 / kCollectorResistor + collectorLoad + feedbackConductance;
    collectorFromBase = transconductance - feedbackConductance;
    inverseDeterminant = 1.0 / (baseConductance * collectorConductance + feedbackConductance * collectorFromBase);
    basePerAmp = (collectorConductance - feedbackConductance) * inverseDeterminant;
    collectorPerAmp = -(baseConductance + collectorFromBase) * inverseDeterminant;
}

void GreenSiberian::buildDiodeCurve(DiodeCurve& curve, double resistance)
{
    // Diodos de silício em antiparalelo com C de 47 nF em série. A tensão de
    // entrada da tabela inclui R de Thévenin e a resistência discreta de C.
    constexpr double saturationCurrent = 2.52e-9;
    constexpr double junctionVoltage = 1.752 * kThermalVoltage;
    for (std::size_t i = 1; i < curve.size(); ++i)
    {
        const double position = static_cast<double>(i) / kDiodeIntervals;
        const double source = kDiodeTableVoltage * position * position;
        double low = 0.0, high = std::min(source, 1.5);
        for (int iteration = 0; iteration < 24; ++iteration)
        {
            const double voltage = 0.5 * (low + high);
            const double current = 2.0 * saturationCurrent * std::sinh(voltage / junctionVoltage);
            if (voltage + resistance * current < source) low = voltage;
            else high = voltage;
        }
        curve[i] = (source - 0.5 * (low + high)) / resistance;
    }
}

double GreenSiberian::diodeCurrent(const DiodeCurve& curve, double voltage)
{
    const double position = kDiodeIntervals * std::sqrt(std::min(std::abs(voltage) / kDiodeTableVoltage, 1.0));
    const auto index = std::min(static_cast<std::size_t>(position), kDiodeIntervals - 1);
    // Os pontos são quadráticos em tensão para concentrar resolução no joelho.
    const double fraction = (position * position - static_cast<double>(index * index)) / (2 * index + 1);
    return std::copysign(std::lerp(curve[index], curve[index + 1], fraction), voltage);
}

double GreenSiberian::Stage::process(double input, StageState& state, const DiodeCurve* freeDiodes,
                                    const DiodeCurve* limitedDiodes, double diodeCapResistance) const
{
    const double source = input - state.inputVoltage;
    const double history = millerConductance * state.millerVoltage;
    const double baseRhs = inputConductance * source - history;
    double base = (baseRhs * collectorConductance + feedbackConductance * history) * inverseDeterminant;
    double collector = (baseConductance * history - collectorFromBase * baseRhs) * inverseDeterminant;
    double diode = 0.0;
    if (freeDiodes)
    {
        diode = diodeCurrent(*freeDiodes, collector - base - state.diodeVoltage);
        base += basePerAmp * diode;
        collector += collectorPerAmp * diode;
    }
    if (collector < minimum || collector > maximum)
    {
        // Fora da excursão ativa, fixe o coletor no limite e recalcule a base.
        collector = std::clamp(collector, minimum, maximum);
        base = (baseRhs + feedbackConductance * collector) / baseConductance;
        if (limitedDiodes)
        {
            diode = diodeCurrent(*limitedDiodes, collector - base - state.diodeVoltage);
            base += diode / baseConductance;
        }
    }
    state.diodeVoltage += diodeCapResistance * diode;
    state.inputVoltage += inputStep * (source - base);
    state.millerVoltage = collector - base;
    return collector;
}

void GreenSiberian::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    const double internalRate = rate * m_oversampler.factor();
    const double sustainLoad = kSustainPot + kSustainMinimum;
    m_inputStage.prepare(internalRate, 39000.0, 1.0 / sustainLoad);
    // Os estágios são unilaterais. As cargas dos estágios seguintes são nominais.
    m_clippingStage.prepare(internalRate, 10000.0, 1.0 / 47000.0);
    m_internalRate = internalRate;
    prepareDiodes();
    m_sustainCoupling = 1.0 / (1.0 + internalRate * 100e-9 * sustainLoad);
    m_lowCapConductance = internalRate * 10e-9;
    m_highCapConductance = internalRate * 3.9e-9;
    const double recoveryCapResistance = 1.0 / (internalRate * 100e-9);
    m_recoveryConductance = 1.0 / (kRecoveryInput + recoveryCapResistance);
    m_recoveryStep = recoveryCapResistance * m_recoveryConductance;
    m_outputCoupling = 1.0 / (1.0 + internalRate * 100e-9 * (kVolumePot + kRecoveryCollector));
    m_sustain.prepare(rate, kDefaultRampSeconds, m_parameters[0].defaultValue());
    m_tone.prepare(rate, kDefaultRampSeconds, m_parameters[1].defaultValue());
    m_volume.prepare(rate, kDefaultRampSeconds, m_parameters[2].defaultValue());
    reset();
}

void GreenSiberian::prepareDiodes()
{
    m_sustained = sustained();
    m_diodeCapResistance = 1.0 / (m_internalRate * (m_sustained ? kSustainedDiodeCap : kDiodeCap));
    buildDiodeCurve(m_freeDiodes, m_diodeCapResistance + m_clippingStage.basePerAmp - m_clippingStage.collectorPerAmp);
    buildDiodeCurve(m_limitedDiodes, m_diodeCapResistance + 1.0 / m_clippingStage.baseConductance);
}

void GreenSiberian::updateSustain(float position)
{
    m_sustainTap = (kSustainMinimum + kSustainPot * position) / (kSustainMinimum + kSustainPot);
    if (!m_sustained) return;
    const double rest = 1.0 - std::clamp((position - kSustainedFrom) / kSustainedTravel, 0.0, 1.0);
    m_sustainTap *= std::pow(10.0, kSustainedExtraDb * (1.0 - rest * rest) / 20.0);
}

void GreenSiberian::reset()
{
    if (sustained() != m_sustained) prepareDiodes();
    m_sustain.snapTo(controlValue(m_parameters[0]));
    m_tone.snapTo(controlValue(m_parameters[1]));
    m_volume.snapTo(controlValue(m_parameters[2]));
    updateTone(m_tone.current());
    updateSustain(m_sustain.current());
    m_input = m_firstClip = m_secondClip = {};
    m_sustainVoltage = m_lowVoltage = m_highVoltage = m_toneVoltage = m_outputVoltage = 0.0;
    m_oversampler.reset();
}

void GreenSiberian::updateTone(float position)
{
    const double lowArm = kLowConductance + m_lowCapConductance;
    const double highArm = kHighConductance + m_highCapConductance;
    m_lowDivider = 1.0 / (1.0 + (1.0 + kTonePot * position) * lowArm);
    m_highDivider = 1.0 / (1.0 + (1.0 + kTonePot * (1.0 - position)) * highArm);
    m_toneResistance = 1.0 / (m_recoveryConductance + lowArm * m_lowDivider + highArm * m_highDivider);
}

float GreenSiberian::processSample(float input)
{
    const double first = m_inputStage.process(std::clamp(input, -9.0f, 9.0f), m_input);
    m_sustainVoltage += m_sustainCoupling * (first - m_sustainVoltage);
    const double clipped = m_clippingStage.process((first - m_sustainVoltage) * m_sustainTap, m_firstClip,
        &m_freeDiodes, &m_limitedDiodes, m_diodeCapResistance);
    const double toneInput = m_clippingStage.process(clipped, m_secondClip,
        &m_freeDiodes, &m_limitedDiodes, m_diodeCapResistance);

    // Ramos passa-baixa de 20 kΩ/10 nF e passa-alta de 22 kΩ/3,9 nF.
    // Elimine os dois extremos do Tone para achar a tensão no cursor carregado.
    const double lowSource = kLowConductance * toneInput + m_lowCapConductance * m_lowVoltage;
    const double highSource = m_highCapConductance * (toneInput - m_highVoltage);
    const double wiper = (m_lowDivider * lowSource + m_highDivider * highSource
                         + m_recoveryConductance * m_toneVoltage) * m_toneResistance;
    m_lowVoltage = m_lowDivider * wiper + (1.0 - m_lowDivider) * lowSource / (kLowConductance + m_lowCapConductance);
    m_highVoltage = toneInput - (m_highDivider * wiper + (1.0 - m_highDivider) * highSource / (kHighConductance + m_highCapConductance));
    const double recoveryInput = wiper - m_toneVoltage;
    m_toneVoltage += m_recoveryStep * recoveryInput;

    const double recovered = std::clamp(-kRecoveryGain * kRecoveryInput * m_recoveryConductance * recoveryInput,
        kRecoveryEmitterDc + 0.2 - kRecoveryCollectorDc, kBattery - kRecoveryCollectorDc);
    m_outputVoltage += m_outputCoupling * (recovered - m_outputVoltage);
    return static_cast<float>((recovered - m_outputVoltage) / kOutputVoltsPerUnit);
}

void GreenSiberian::process(std::vector<float>& buffer)
{
    m_sustain.setTarget(controlValue(m_parameters[0]));
    m_tone.setTarget(controlValue(m_parameters[1]));
    m_volume.setTarget(controlValue(m_parameters[2]));
    if (sustained() != m_sustained)
    {
        prepareDiodes();
        updateSustain(m_sustain.current());
    }
    const float scale = m_sustained ? kSustainedLevel : m_parameters[3].value() >= 0.5f ? kVoicedLevel : 1.0f;
    for (float& sample : buffer)
    {
        if (m_tone.isSmoothing()) updateTone(m_tone.nextValue());
        if (m_sustain.isSmoothing()) updateSustain(m_sustain.nextValue());
        const float input = std::isfinite(sample) ? std::clamp(sample, -9.0f, 9.0f) : 0.0f;
        sample = scale * m_volume.nextValue() * m_oversampler.process(input,
            [this](float oversampled) { return processSample(oversampled); });
    }
}
