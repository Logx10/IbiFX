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
}

BlackfacePreamp::BlackfacePreamp()
{
    m_parameters.emplace_back("volume", "Volume", 0.0f, 1.0f, kDefaultVolume);
    m_parameters.emplace_back("bass", "Bass", 0.0f, 1.0f, 0.6f);
    m_parameters.emplace_back("mid", "Middle", 0.0f, 1.0f, 0.35f);
    m_parameters.emplace_back("treble", "Treble", 0.0f, 1.0f, 0.7f);
    m_parameters.emplace_back("bright", "Bright", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: desligada
    prepare(48000.0, 0);
}

const char* BlackfacePreamp::name() const
{
    return "BlackfacePreamp";
}

void BlackfacePreamp::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0;
    m_internalRate = rate * m_oversampler.factor();
    m_first.prepare(m_internalRate, {kBPlus, kPlateResistance, 1500.0, kCathodeBypass});
    // V1B e V2B compartilham 820 Ω. Na polarização, a outra válvula
    // é aproximada por uma corrente igual à de V1B, com 25 µF em AC.
    m_second.prepare(m_internalRate, {kBPlus, kPlateResistance, 2.0 * 820.0, kCathodeBypass});
    // Entrada 1: os dois resistores de 68 kΩ ficam em paralelo.
    m_gridStep = -std::expm1(-1.0 / (m_internalRate * 34000.0 * 100e-12));
    m_couplingResistance = 1.0 / (2.0 * m_internalRate * 47e-9);
    m_outputConductance = 1.0 / (m_couplingResistance + kMixResistance + kInverterLoad);
    reset();
}

void BlackfacePreamp::reset()
{
    m_first.reset();
    m_second.reset();
    m_tone.reset(m_internalRate, AmpToneNetwork::Blackface, m_parameters[1].value(), m_parameters[2].value(),
                 m_parameters[3].value(), m_parameters[0].value(), m_parameters[4].value() >= 0.5f);
    m_gridVoltage = m_couplingHistory = 0.0;
    m_oversampler.reset();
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
    return static_cast<float>(current * kInverterLoad / kOutputVoltsPerUnit);
}

void BlackfacePreamp::process(std::vector<float>& buffer)
{
    m_tone.setTargets(m_parameters[1].value(), m_parameters[2].value(), m_parameters[3].value(), m_parameters[0].value(),
                      m_parameters[4].value() >= 0.5f);
    for (float& sample : buffer)
    {
        const float input = std::isfinite(sample) ? std::clamp(sample, -9.0f, 9.0f) : 0.0f;
        sample = m_oversampler.process(input, [this](float x) { return processSample(x); });
    }
}
