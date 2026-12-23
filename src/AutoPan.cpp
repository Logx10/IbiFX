#include "AutoPan.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kSqrt2 = 1.41421356237f;
constexpr float kPositionRampMs = 2.0f;

enum Param : std::size_t
{
    Output, Depth, Position, Source, Direction, Rate, Shape, Trigger, Retrigger, Threshold, Attack, Release
};
enum TriggerChoice : int { Free, Single, EnvelopeTrigger, Manual };

float msToSamples(float ms, double sampleRate)
{
    const double samples = ms * 0.001 * sampleRate;
    return std::isfinite(samples) ? static_cast<float>(std::max(samples, 0.0)) : 0.0f;
}

float timeCoefficient(float ms, double sampleRate)
{
    const float samples = msToSamples(ms, sampleRate);
    return samples < 1e-3f ? 0.0f : std::exp(-1.0f / samples);
}

float dbToGain(float db)
{
    return std::pow(10.0f, db / 20.0f);
}

float gainToDb(float gain)
{
    return gain > 1e-8f ? 20.0f * std::log10(gain) : -160.0f;
}
}

AutoPan::AutoPan()
{
    m_parameters.emplace_back("output", "Output", -24.0f, 12.0f, 0.0f);
    m_parameters.emplace_back("depth", "Depth", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("position", "Position", -1.0f, 1.0f, 0.0f);
    // source: 0 LFO, 1 Envelope.
    m_parameters.emplace_back("source", "Source", 0.0f, 1.0f, 0.0f);
    // direction: 0 Left to Right, 1 Right to Left.
    m_parameters.emplace_back("direction", "Direction", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("rate", "Rate", 0.01f, 20.0f, 0.5f);
    // shape: 0 Sine, 1 Triangle, 2 Square, 3 Saw Up, 4 Saw Down, 5 Half Sine, 6 4-Step Triangle.
    m_parameters.emplace_back("shape", "Shape", 0.0f, 6.0f, 0.0f);
    // trigger: 0 Free, 1 Single, 2 Envelope, 3 Manual.
    m_parameters.emplace_back("trigger", "Trigger", 0.0f, 3.0f, 0.0f);
    m_parameters.emplace_back("retrigger", "Manual Trigger", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("threshold", "Threshold", -60.0f, -1.0f, -30.0f);
    m_parameters.emplace_back("attack", "Attack", 0.1f, 100.0f, 5.0f);
    m_parameters.emplace_back("release", "Release", 5.0f, 2000.0f, 150.0f);
    reset();
}

const char* AutoPan::name() const
{
    return "AutoPan";
}

float AutoPan::waveAt(int shape, float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    const float triangle = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;
    switch (shape)
    {
    case 1: return triangle;
    case 2: return t < 0.5f ? -1.0f : 1.0f;
    case 3: return 2.0f * t - 1.0f;
    case 4: return 1.0f - 2.0f * t;
    case 5: return 2.0f * std::sin(kPi * t) - 1.0f;
    case 6: return std::clamp(std::floor((triangle + 1.0f) * 2.0f), 0.0f, 3.0f) * 2.0f / 3.0f - 1.0f;
    default: return -std::cos(kTwoPi * t);
    }
}

void AutoPan::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = std::isfinite(sampleRate) && sampleRate >= 1000.0 ? sampleRate : 48000.0;
    m_output.prepare(m_sampleRate, kDefaultRampSeconds, dbToGain(m_parameters[Output].value()));
    m_depth.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Depth].value());
    m_offset.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Position].value());
    m_positionCoef = timeCoefficient(kPositionRampMs, m_sampleRate);
    reset();
}

// Volta o LFO ao início do caminho. Single roda um ciclo dali; Envelope e
// Manual esperam no início pelo primeiro gatilho.
void AutoPan::restart()
{
    const int trigger = static_cast<int>(std::clamp<long>(std::lround(m_parameters[Trigger].value()), 0, 3));
    m_phase = 0.0;
    m_holding = trigger == EnvelopeTrigger || trigger == Manual;
    m_armed = true;
    m_below = 0;
}

void AutoPan::reset()
{
    restart();
    m_lastTrigger = static_cast<int>(std::clamp<long>(std::lround(m_parameters[Trigger].value()), 0, 3));
    m_lastRetrigger = m_parameters[Retrigger].value() > 0.5f;
    m_envelope = 0.0f;
    m_output.snapTo(dbToGain(m_parameters[Output].value()));
    m_depth.snapTo(m_parameters[Depth].value());
    m_offset.snapTo(m_parameters[Position].value());
    m_snapPosition = true;
}

void AutoPan::run(float* left, float* right, std::size_t frames)
{
    const int trigger = static_cast<int>(std::clamp<long>(std::lround(m_parameters[Trigger].value()), 0, 3));
    if (trigger != m_lastTrigger)
    {
        m_lastTrigger = trigger;
        restart();
    }
    const bool retrigger = m_parameters[Retrigger].value() > 0.5f;
    if (retrigger != m_lastRetrigger)
    {
        m_lastRetrigger = retrigger;
        if (trigger == Manual)
        {
            m_phase = 0.0;
            m_holding = false;
        }
    }

    const double step = std::clamp(m_parameters[Rate].value() / m_sampleRate, 0.0, 0.5);
    const int shape = static_cast<int>(std::clamp<long>(std::lround(m_parameters[Shape].value()), 0, 6));
    const bool envelopeSource = m_parameters[Source].value() > 0.5f;
    const float sign = m_parameters[Direction].value() > 0.5f ? -1.0f : 1.0f;
    const float thresholdDb = m_parameters[Threshold].value();
    const float threshold = dbToGain(thresholdDb);
    const float attack = timeCoefficient(m_parameters[Attack].value(), m_sampleRate);
    const float release = timeCoefficient(m_parameters[Release].value(), m_sampleRate);
    const auto releaseSamples = static_cast<std::uint64_t>(msToSamples(m_parameters[Release].value(), m_sampleRate));
    m_output.setTarget(dbToGain(m_parameters[Output].value()));
    m_depth.setTarget(m_parameters[Depth].value());
    m_offset.setTarget(m_parameters[Position].value());

    for (std::size_t n = 0; n < frames; ++n)
    {
        const float l = std::isfinite(left[n]) ? left[n] : 0.0f;
        const float r = right ? (std::isfinite(right[n]) ? right[n] : 0.0f) : l;

        // O canal mais alto move o envelope: material em antifase também tem nível.
        const float level = std::max(std::abs(l), std::abs(r));
        m_envelope = level + (m_envelope - level) * (level > m_envelope ? attack : release);
        if (m_envelope < 1e-12f) m_envelope = 0.0f;

        if (trigger == EnvelopeTrigger)
        {
            // Dispara ao cruzar o threshold subindo; rearma após release abaixo dele.
            if (m_armed && m_envelope >= threshold)
            {
                m_armed = false;
                m_phase = 0.0;
                m_holding = false;
                m_below = 0;
            }
            else if (!m_armed)
            {
                if (m_envelope < threshold)
                    m_armed = ++m_below >= releaseSamples;
                else
                    m_below = 0;
            }
        }

        double phase = m_phase;
        if (!m_holding)
        {
            m_phase += step;
            if (m_phase >= 1.0)
            {
                if (trigger == Free)
                {
                    m_phase -= 1.0;
                }
                else
                {
                    m_phase = 1.0;
                    m_holding = true;
                }
            }
        }

        float modulator = 0.0f;
        if (envelopeSource)
        {
            const float above = (gainToDb(m_envelope) - thresholdDb) / -thresholdDb;
            modulator = 2.0f * std::clamp(above, 0.0f, 1.0f) - 1.0f;
        }
        else
        {
            modulator = waveAt(shape, static_cast<float>(phase));
        }

        const float depth = m_depth.nextValue();
        const float offset = m_offset.nextValue();
        const float target = offset * (1.0f - depth) + sign * modulator * depth;
        if (m_snapPosition)
        {
            m_snapPosition = false;
            m_position = target;
        }
        m_position = target + (m_position - target) * m_positionCoef;
        const float out = m_output.nextValue();

        const float theta = (std::clamp(m_position, -1.0f, 1.0f) + 1.0f) * (kPi / 4.0f);
        const float gainLeft = std::max(std::cos(theta), 0.0f) * kSqrt2 * out;
        const float gainRight = std::max(std::sin(theta), 0.0f) * kSqrt2 * out;
        if (right)
        {
            left[n] = l * gainLeft;
            right[n] = r * gainRight;
        }
        else
        {
            left[n] = 0.5f * l * (gainLeft + gainRight);
        }
    }
}

void AutoPan::process(std::vector<float>& buffer)
{
    run(buffer.data(), nullptr, buffer.size());
}

void AutoPan::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    run(left.data(), right.data(), std::min(left.size(), right.size()));
}
