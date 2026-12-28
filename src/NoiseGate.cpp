#include "NoiseGate.h"

#include <algorithm>
#include <cmath>

#include "OnePole.h"

namespace
{
// C12/R22 condicionam apenas o detector. O áudio continua no caminho do VCA.
constexpr float kDetectorTime = 47e-9f * 47000.0f;
constexpr float kDecayCapacitance = 4.7e-6f; // C19
constexpr float kDecaySeriesResistance = 4700.0f; // R29
constexpr float kDecayPotResistance = 250000.0f; // VR2
constexpr float kChargeTime = 0.00025f; // aproxima a carga rápida por IC4a/D11
constexpr float kMinimumRelease = 0.01f;
constexpr float kMaximumRelease = 1.0f;

// Referência de nível do IbiFX para a retificação e o limite de excursão
// de IC3b, expressos em relação ao Threshold do painel.
constexpr float kDetectorScale = 0.92f;
constexpr float kDetectorHeadroom = 1.8f;
constexpr float kVcaClosedRatio = 0.5f;
constexpr float kDischargeOffset = 0.12f; // aproxima a região de bloqueio de D9

// Voz 1. O detector ouve de 72 Hz a 3 kHz, onde está a nota, e ignora boa parte do chiado.
constexpr float kTrebleTime = 5.3e-5f;
constexpr float kHoldTime = 0.025f; // passa de um ciclo da corda mais grave
constexpr float kEnvelopeFallTime = 0.010f;
constexpr float kOpenTime = 0.0005f;
constexpr float kCloseRatio = 0.63f;  // fecha 4 dB abaixo de onde abre
constexpr float kResumeRatio = 0.8f;  // nota que volta durante o Release reabre antes
constexpr float kResumeGain = 0.01f;
constexpr float kPanelThreshold = 0.05f; // fim do botão no painel
constexpr float kLowestDb = -70.0f, kThresholdTravelDb = 55.0f;
constexpr float kShortestRelease = 0.010f, kReleaseDecades = 2.0f;
constexpr float kSilence = 1e-4f; // -80 dB: daqui para baixo é mudo

float controlValue(const Parameter& parameter)
{
    const float value = parameter.value();
    return std::isfinite(value) ? value : parameter.defaultValue();
}
}

NoiseGate::NoiseGate()
{
    m_parameters.emplace_back("threshold", "Threshold", 0.0f, 0.3f, 0.005f);
    m_parameters.emplace_back("release", "Release", kMinimumRelease, kMaximumRelease, 0.15f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: a malha de antes
    prepare(44100.0, 0);
}

void NoiseGate::setThreshold(float newThreshold)
{
    m_parameters[0].setValue(newThreshold);
}

float NoiseGate::threshold() const
{
    return m_parameters[0].value();
}

void NoiseGate::setRelease(float seconds)
{
    m_parameters[1].setValue(seconds);
}

float NoiseGate::release() const
{
    return m_parameters[1].value();
}

const char* NoiseGate::name() const
{
    return "NoiseGate";
}

void NoiseGate::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 44100.0;
    m_detectorPole = onePoleCoefficient(kDetectorTime, m_sampleRate);
    m_chargeCoeff = onePoleCoefficient(kChargeTime, m_sampleRate);
    m_treblePole = onePoleCoefficient(kTrebleTime, m_sampleRate);
    m_envelopeFall = onePoleCoefficient(kEnvelopeFallTime, m_sampleRate);
    m_openCoeff = onePoleCoefficient(kOpenTime, m_sampleRate);
    m_holdSamples = static_cast<int>(kHoldTime * m_sampleRate);
    m_threshold.prepare(m_sampleRate, kDefaultRampSeconds, controlValue(m_parameters[0]));
    reset();
}

void NoiseGate::reset()
{
    m_threshold.snapTo(controlValue(m_parameters[0]));
    m_detectorLow = m_controlVoltage = 0.0f;
    m_trebleLow = m_envelope = m_gain = 0.0f;
    m_hold = 0;
    m_open = false;
}

void NoiseGate::processGated(std::vector<float>& buffer)
{
    const float release = std::clamp((controlValue(m_parameters[1]) - kMinimumRelease) / (kMaximumRelease - kMinimumRelease), 0.0f, 1.0f);
    const float seconds = kShortestRelease * std::pow(10.0f, kReleaseDecades * release);
    // Release é o tempo para cair 60 dB, em linha reta em dB.
    const float fall = std::pow(10.0f, -3.0f / (seconds * static_cast<float>(m_sampleRate)));
    const float position = std::min(m_threshold.current() / kPanelThreshold, 1.0f);
    const float opening = std::pow(10.0f, (kLowestDb + kThresholdTravelDb * position) / 20.0f);

    for (float& sample : buffer)
    {
        if (!std::isfinite(sample)) sample = 0.0f;
        const float ac = std::clamp(sample, -9.0f, 9.0f) - m_detectorLow;
        m_detectorLow += m_detectorPole * ac;
        m_trebleLow += m_treblePole * (ac - m_trebleLow);

        const float level = std::abs(m_trebleLow);
        if (level >= m_envelope)
        {
            m_envelope = level;
            m_hold = m_holdSamples;
        }
        else if (m_hold > 0) --m_hold;
        else m_envelope += m_envelopeFall * (level - m_envelope);

        if (m_envelope >= opening || (m_gain > kResumeGain && m_envelope >= kResumeRatio * opening)) m_open = true;
        else if (m_envelope < kCloseRatio * opening) m_open = false;

        if (m_open) m_gain += m_openCoeff * (1.0f - m_gain);
        else m_gain = m_gain > kSilence ? m_gain * fall : 0.0f;
        sample *= m_gain;
    }
}

void NoiseGate::process(std::vector<float>& buffer)
{
    m_threshold.setTarget(controlValue(m_parameters[0]));
    if (gated())
    {
        // Threshold no mínimo desliga o gate, como na voz antiga.
        m_threshold.snapTo(controlValue(m_parameters[0]));
        if (m_threshold.current() > 0.0f) return processGated(buffer);
    }
    const float position = (controlValue(m_parameters[1]) - kMinimumRelease) / (kMaximumRelease - kMinimumRelease);
    const float decayTime = kDecayCapacitance * (kDecaySeriesResistance + kDecayPotResistance * position);
    const float dischargeCoeff = onePoleCoefficient(decayTime, m_sampleRate);

    for (float& sample : buffer)
    {
        if (!std::isfinite(sample)) sample = 0.0f;
        const float detectorInput = std::clamp(sample, -9.0f, 9.0f);
        const float ac = detectorInput - m_detectorLow;
        m_detectorLow += m_detectorPole * ac;

        const float level = m_threshold.nextValue();
        if (level <= 0.0f)
        {
            m_controlVoltage = 0.0f;
            continue;
        }

        // A tensão retificada carrega C19 por um caminho rápido e descarrega
        // pelo resistor em série com Decay. A mesma tensão controla o VCA.
        const float rectified = std::min(std::abs(ac) * kDetectorScale, level * kDetectorHeadroom);
        if (rectified > m_controlVoltage)
            m_controlVoltage += m_chargeCoeff * (rectified - m_controlVoltage);
        else
            m_controlVoltage += dischargeCoeff * std::min(0.0f, rectified + kDischargeOffset * level - m_controlVoltage);

        // Aproxima a excursão linear do M5207L01 em torno da referência de
        // abertura. Abaixo da faixa útil, o caminho de áudio fecha.
        const float closedLevel = level * kVcaClosedRatio;
        const float gain = std::clamp((m_controlVoltage - closedLevel) / (level - closedLevel), 0.0f, 1.0f);
        sample *= gain;
    }
}
