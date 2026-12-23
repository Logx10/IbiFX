#include "HarmonicEffects.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
constexpr double kTwoPi = 6.283185307179586;
constexpr float kToneMax = 20000.0f;
// Nos últimos 1000 Hz do Tone o filtro some aos poucos, para que chegar ao
// máximo (desligado) não dê degrau.
constexpr float kToneFade = 1000.0f;

inline float flush(float x)
{
    const float a = std::abs(x);
    return (a > 1e-25f && a < std::numeric_limits<float>::infinity()) ? x : 0.0f;
}

inline float clean(float x)
{
    return std::isfinite(x) ? x : 0.0f;
}

float dbToGain(float db)
{
    return std::pow(10.0f, db / 20.0f);
}

double saneRate(double sampleRate)
{
    return sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
}

enum SaturatorParam : std::size_t { Drive, Asymmetry, Tone, SatMix, Output };
enum CrusherParam : std::size_t { Bits, Rate, Noise, CrushMix };
} // namespace

// ---------------------------------------------------------------- Saturator

Saturator::Saturator()
{
    m_parameters.emplace_back("drive", "Drive", 0.0f, 36.0f, 6.0f);
    m_parameters.emplace_back("asymmetry", "Asymmetry", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("tone", "Tone", 1000.0f, kToneMax, kToneMax);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("output", "Output", -24.0f, 12.0f, 0.0f);
    m_dcCoefficient = static_cast<float>(std::exp(-kTwoPi * 10.0 / m_sampleRate));
    snapSmoothers();
}

const char* Saturator::name() const
{
    return "Saturator";
}

void Saturator::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = saneRate(sampleRate);
    m_dcCoefficient = static_cast<float>(std::exp(-kTwoPi * 10.0 / m_sampleRate));
    m_drive.prepare(m_sampleRate, kDefaultRampSeconds, 1.0f);
    m_bias.prepare(m_sampleRate, kDefaultRampSeconds, 0.0f);
    m_tone.prepare(m_sampleRate, kDefaultRampSeconds, kToneMax);
    m_mix.prepare(m_sampleRate, kDefaultRampSeconds, 1.0f);
    m_output.prepare(m_sampleRate, kDefaultRampSeconds, 1.0f);
    reset();
}

void Saturator::reset()
{
    m_dcX = m_dcY = m_lowpass = 0;
    snapSmoothers();
}

void Saturator::snapSmoothers()
{
    m_drive.snapTo(dbToGain(m_parameters[Drive].value()));
    m_bias.snapTo(m_parameters[Asymmetry].value() * 0.5f);
    m_tone.snapTo(m_parameters[Tone].value());
    m_mix.snapTo(m_parameters[SatMix].value());
    m_output.snapTo(dbToGain(m_parameters[Output].value()));
    m_appliedDrive = m_appliedBias = m_appliedTone = -1;
}

void Saturator::setTargets()
{
    m_drive.setTarget(dbToGain(m_parameters[Drive].value()));
    m_bias.setTarget(m_parameters[Asymmetry].value() * 0.5f);
    m_tone.setTarget(m_parameters[Tone].value());
    m_mix.setTarget(m_parameters[SatMix].value());
    m_output.setTarget(dbToGain(m_parameters[Output].value()));
}

void Saturator::process(std::vector<float>& buffer)
{
    setTargets();
    for (float& sample : buffer)
    {
        const float g = m_drive.nextValue();
        const float b = m_bias.nextValue();
        const float mix = m_mix.nextValue();
        const float output = m_output.nextValue();
        const float tone = m_tone.nextValue();
        if (g != m_appliedDrive || b != m_appliedBias)
        {
            // Normaliza para que a entrada 1,0 saia em 1,0.
            m_biasTanh = std::tanh(b);
            m_norm = 1.0f / std::max(std::tanh(g + b) - m_biasTanh, 1e-3f);
            m_appliedDrive = g;
            m_appliedBias = b;
        }
        if (tone != m_appliedTone)
        {
            const float fade = std::clamp((kToneMax - tone) / kToneFade, 0.0f, 1.0f);
            m_toneCoefficient = fade * static_cast<float>(std::exp(-kTwoPi * tone / m_sampleRate));
            m_appliedTone = tone;
        }

        const float dry = clean(sample);
        float y = (std::tanh(g * dry + b) - m_biasTanh) * m_norm;
        // O bloqueador de DC roda sempre; entra em cena junto com o viés.
        const float blocked = y - m_dcX + m_dcCoefficient * m_dcY;
        m_dcX = y;
        m_dcY = flush(blocked);
        y += std::min(1.0f, b * 200.0f) * (m_dcY - y);
        m_lowpass = flush(y + (m_lowpass - y) * m_toneCoefficient);
        sample = (dry * (1.0f - mix) + m_lowpass * mix) * output;
    }
}

// --------------------------------------------------------------- BitCrusher

BitCrusher::BitCrusher()
{
    m_parameters.emplace_back("bits", "Bit Depth", 1.0f, 24.0f, 8.0f);
    m_parameters.emplace_back("rate", "Sample Rate", 500.0f, 48000.0f, 11025.0f);
    m_parameters.emplace_back("noise", "Noise", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 1.0f);
    snapSmoothers();
}

const char* BitCrusher::name() const
{
    return "BitCrusher";
}

void BitCrusher::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = saneRate(sampleRate);
    m_bits.prepare(m_sampleRate, kDefaultRampSeconds, 8.0f);
    m_rate.prepare(m_sampleRate, kDefaultRampSeconds, 11025.0f);
    m_noise.prepare(m_sampleRate, kDefaultRampSeconds, 0.0f);
    m_mix.prepare(m_sampleRate, kDefaultRampSeconds, 1.0f);
    reset();
}

void BitCrusher::reset()
{
    m_held = 0;
    m_phase = 1.0;  // a primeira amostra já é capturada
    m_random = 77;
    snapSmoothers();
}

void BitCrusher::snapSmoothers()
{
    const float noise = m_parameters[Noise].value();
    m_bits.snapTo(m_parameters[Bits].value());
    m_rate.snapTo(m_parameters[Rate].value());
    m_noise.snapTo(noise * noise * 0.1f);
    m_mix.snapTo(m_parameters[CrushMix].value());
    m_appliedBits = -1;
}

void BitCrusher::setTargets()
{
    const float noise = m_parameters[Noise].value();
    m_bits.setTarget(m_parameters[Bits].value());
    m_rate.setTarget(m_parameters[Rate].value());
    m_noise.setTarget(noise * noise * 0.1f);
    m_mix.setTarget(m_parameters[CrushMix].value());
}

float BitCrusher::noise()
{
    // xorshift32, ruído branco uniforme em -1..1.
    std::uint32_t x = m_random;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_random = x;
    return static_cast<float>(x >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

void BitCrusher::process(std::vector<float>& buffer)
{
    setTargets();
    for (float& sample : buffer)
    {
        const float bits = m_bits.nextValue();
        if (bits != m_appliedBits)
        {
            m_step = std::exp2(1.0f - bits);
            m_appliedBits = bits;
        }
        const double increment = std::min(1.0, m_rate.nextValue() / m_sampleRate);
        const float hiss = m_noise.nextValue();
        const float mix = m_mix.nextValue();

        const float dry = clean(sample);
        m_phase += increment;
        if (m_phase >= 1.0)
        {
            m_phase -= 1.0;
            const float noisy = dry + (hiss > 0.0f ? noise() * hiss : 0.0f);
            m_held = std::round(noisy / m_step) * m_step;
        }
        sample = dry * (1.0f - mix) + m_held * mix;
    }
}
