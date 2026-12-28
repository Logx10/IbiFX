#include "BlackfacePreamp.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kBPlus = 410.0;
constexpr double kPlateResistance = 100e3;
constexpr double kCathodeBypass = 25e-6;
constexpr double kMixResistance = 220e3;
constexpr double kInverterLoad = 220e3; // carga AC nominal com o outro canal em repouso
constexpr double kOutputVoltsPerUnit = 15.0;

// Vibrato: 3,3M com 10 pF até a grade; dela ao terra, 220k em paralelo com os
// 470k do reverb fechado, e ~110 pF de Miller.
constexpr double kMixSeries = 3.3e6, kMixSeriesFarads = 10e-12;
constexpr double kMixGround = 153e3, kMixGroundFarads = 110e-12;

// Voz por medição (docs/canais-amps.md): o que falta à rede de EQ para a cava e
// o grave da referência.
constexpr double kVoiceLevel = 1.05, kVoiceLowHz = 86.0, kVoiceLowDb = -1.95, kVoiceMidHz = 385.0, kVoiceMidDb = -3.2, kVoiceMidQ = 0.74;
constexpr double kVoiceAirHz = 4500.0, kVoiceAirDb = -3.5;
}

BlackfacePreamp::BlackfacePreamp()
{
    m_parameters.emplace_back("volume", "Volume", 0.0f, 1.0f, kDefaultVolume);
    m_parameters.emplace_back("bass", "Bass", 0.0f, 1.0f, 0.6f);
    m_parameters.emplace_back("mid", "Middle", 0.0f, 1.0f, 0.35f);
    m_parameters.emplace_back("treble", "Treble", 0.0f, 1.0f, 0.7f);
    m_parameters.emplace_back("bright", "Bright", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: desligada
    m_parameters.emplace_back("channel", "Channel", 0.0f, 1.0f, 0.0f);  // 0 Normal, 1 Vibrato
    m_parameters.emplace_back("taper", "Tone Taper", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o curso de antes
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // idem: a voz de antes
    prepare(48000.0, 0);
}

const char* BlackfacePreamp::name() const
{
    return "BlackfacePreamp";
}

void BlackfacePreamp::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0;
    m_sampleRate = rate;
    m_internalRate = rate * m_oversampler.factor();
    m_first.prepare(m_internalRate, {kBPlus, kPlateResistance, 1500.0, kCathodeBypass});
    // V1B e V2B compartilham 820 Ω. Na polarização, a outra válvula
    // é aproximada por uma corrente igual à de V1B, com 25 µF em AC.
    m_second.prepare(m_internalRate, {kBPlus, kPlateResistance, 2.0 * 820.0, kCathodeBypass});
    // V4B divide 820 ohms e 25 µF com a volta do reverb.
    m_third.prepare(m_internalRate, {kBPlus, kPlateResistance, 2.0 * 820.0, kCathodeBypass});
    m_thirdResistance = 1.0 / (2.0 * m_internalRate * 100e-9);
    m_thirdConductance = 1.0 / (m_thirdResistance + kMixResistance + kInverterLoad);
    m_vibrato.prepare(rate, kDefaultRampSeconds, 0.0f);
    // Entrada 1: os dois resistores de 68 kΩ ficam em paralelo.
    m_gridStep = -std::expm1(-1.0 / (m_internalRate * 34000.0 * 100e-12));
    m_couplingResistance = 1.0 / (2.0 * m_internalRate * 47e-9);
    m_outputConductance = 1.0 / (m_couplingResistance + kMixResistance + kInverterLoad);
    reset();
}

void BlackfacePreamp::prepareVoice()
{
    m_voiced = voiced();
    const double step = 1.0 / m_sampleRate;
    m_voice[0].shelf(-1, kVoiceLowHz, kVoiceLowDb, step);
    m_voice[1].bell(kVoiceMidHz, kVoiceMidDb, kVoiceMidQ, step);
    m_voice[2].shelf(1, kVoiceAirHz, kVoiceAirDb, step);
}

void BlackfacePreamp::reset()
{
    prepareVoice();
    m_first.reset();
    m_second.reset();
    m_tone.reset(m_internalRate, AmpToneNetwork::Blackface, m_parameters[1].value(), m_parameters[2].value(),
                 m_parameters[3].value(), m_parameters[0].value(), m_parameters[4].value() >= 0.5f, linearTone());
    m_gridVoltage = m_couplingHistory = 0.0;
    m_currentVibrato = m_parameters[5].value() >= 0.5f ? 1.0f : 0.0f;
    m_vibrato.snapTo(m_currentVibrato);
    m_third.reset();
    m_mixPlate = m_mixGrid = m_thirdHistory = 0.0;
    m_oversampler.reset();
}

double BlackfacePreamp::vibratoSample(double plate)
{
    const double series = kMixSeriesFarads * m_internalRate, ground = kMixGroundFarads * m_internalRate;
    m_mixGrid = (plate / kMixSeries + series * (plate - m_mixPlate + m_mixGrid) + ground * m_mixGrid)
        / (1.0 / kMixSeries + series + 1.0 / kMixGround + ground);
    m_mixPlate = plate;
    const double output = m_third.processSample(m_mixGrid, {m_thirdConductance, m_thirdConductance * m_thirdHistory});
    const double current = m_thirdConductance * (output - m_thirdHistory);
    m_thirdHistory += 2.0 * m_thirdResistance * current;
    return current * kInverterLoad;
}

float BlackfacePreamp::processSample(float input)
{
    m_gridVoltage += m_gridStep * (input - m_gridVoltage);
    const auto load = m_tone.beginSample();
    const double plate = m_first.processSample(m_gridVoltage, {load.conductance, load.historyAmps});
    const double nextGrid = m_tone.finishSample(plate);
    const double outputPlate = m_second.processSample(nextGrid,
        {m_outputConductance, m_outputConductance * m_couplingHistory});
    const double current = m_outputConductance * (outputPlate - m_couplingHistory);
    m_couplingHistory += 2.0 * m_couplingResistance * current;
    double output = current * kInverterLoad;
    if (m_currentVibrato > 0.0f)  // a válvula a mais inverte a fase; aqui, não: a troca não pode cancelar
        output += m_currentVibrato * (-vibratoSample(outputPlate) - output);
    return static_cast<float>(output / kOutputVoltsPerUnit);
}

void BlackfacePreamp::process(std::vector<float>& buffer)
{
    m_tone.setTargets(m_parameters[1].value(), m_parameters[2].value(), m_parameters[3].value(), m_parameters[0].value(),
                      m_parameters[4].value() >= 0.5f, linearTone());
    if (voiced() != m_voiced) prepareVoice();
    m_vibrato.setTarget(m_parameters[5].value() >= 0.5f ? 1.0f : 0.0f);
    for (float& sample : buffer)
    {
        const float before = m_currentVibrato;
        m_currentVibrato = m_vibrato.nextValue();
        if (before <= 0.0f && m_currentVibrato > 0.0f)
        {
            m_third.reset();
            m_mixPlate = m_mixGrid = m_thirdHistory = 0.0;
        }
        const float input = std::isfinite(sample) ? std::clamp(sample, -9.0f, 9.0f) : 0.0f;
        sample = m_oversampler.process(input, [this](float x) { return processSample(x); });
        if (m_voiced)
            sample = static_cast<float>(kVoiceLevel * m_voice[2].process(m_voice[1].process(m_voice[0].process(sample))));
    }
}
