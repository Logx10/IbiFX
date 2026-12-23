#include "ModulationEffects.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kTwoPi = 6.283185307179586;
constexpr float kMinHz = 20.0f;
// Oitavas que a frequência anda com depth 1.
constexpr float kModOctaves = 2.0f;
// Balanço máximo do atraso no modo Frequency Mod.
constexpr float kFmSwingMs = 1.0f;
// Semente do sample & hold: a mesma sequência depois de cada reset().
constexpr std::uint32_t kSeed = 0x5EED1234u;

enum Param : std::size_t { Mode, Frequency, Resonance, Source, Rate, Depth, Mix };
enum ModeChoice : int { Ring, FrequencyMod, ResonatorPlus, ResonatorMinus };
enum SourceChoice : int { Lfo, Envelope, SampleHold };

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

// Zera denormais e valores não finitos na realimentação.
float flush(float x)
{
    const float a = std::abs(x);
    return a > 1e-25f && a < INFINITY ? x : 0.0f;
}
}

RingModulator::RingModulator()
{
    // mode: 0 Ring, 1 Frequency Mod, 2 Resonator +, 3 Resonator −.
    m_parameters.emplace_back("mode", "Mode", 0.0f, 3.0f, 0.0f);
    m_parameters.emplace_back("frequency", "Frequency", kMinHz, 5000.0f, 440.0f);
    m_parameters.emplace_back("resonance", "Resonance", 0.0f, 0.95f, 0.5f);
    // source: 0 LFO, 1 Envelope, 2 Sample & Hold.
    m_parameters.emplace_back("source", "Mod Source", 0.0f, 2.0f, 0.0f);
    m_parameters.emplace_back("rate", "Mod Rate", 0.05f, 20.0f, 1.0f);
    m_parameters.emplace_back("depth", "Mod Depth", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 1.0f);
    reset();
}

const char* RingModulator::name() const
{
    return "RingModulator";
}

int RingModulator::choice(std::size_t index, int count) const
{
    const long value = std::lround(m_parameters[index].value());
    return static_cast<int>(std::clamp<long>(value, 0, count - 1));
}

double RingModulator::tailSilenceSeconds() const
{
    const int mode = choice(Mode, 4);
    if (mode == FrequencyMod) return 2.0 * kFmSwingMs * 0.001 + 4.0 / m_sampleRate;
    if (mode == Ring) return 0.0;
    // Tempo para a realimentação cair 60 dB no período mais longo que a
    // modulação alcança.
    const double fb = std::clamp<double>(m_parameters[Resonance].value(), 0.0, 0.99);
    const double repeats = fb < 1e-3 ? 1.0 : std::min(-60.0 / (20.0 * std::log10(fb)), 500.0) + 1.0;
    const double lowest =
        std::max(1.0, m_parameters[Frequency].value() * std::pow(2.0, -kModOctaves * m_parameters[Depth].value()));
    return repeats / lowest;
}

void RingModulator::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = sampleRate > 0 ? sampleRate : 48000.0;
    // Um período da menor frequência alcançável, ou o balanço do FM.
    const double comb = m_sampleRate / (kMinHz * std::pow(2.0, -kModOctaves));
    const double longest = std::max<double>(comb, msToSamples(2.0f * kFmSwingMs, m_sampleRate)) + 8.0;
    std::size_t length = 4;
    while (length < static_cast<std::size_t>(longest) + 4) length <<= 1;
    m_line.assign(length, 0.0f);
    m_mask = length - 1;
    m_envAttack = timeCoefficient(5.0f, m_sampleRate);
    m_envRelease = timeCoefficient(100.0f, m_sampleRate);
    m_frequency.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Frequency].value());
    m_resonance.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Resonance].value());
    m_depth.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Depth].value());
    m_mix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Mix].value());
    reset();
}

void RingModulator::reset()
{
    std::fill(m_line.begin(), m_line.end(), 0.0f);
    m_write = 0;
    m_lfoPhase = 0.0;
    m_carrierPhase = 0.0;
    m_noise = kSeed;
    m_envelope = 0.0f;
    m_held = 0.0f;
    m_holdLeft = 0;
    m_lastMode = choice(Mode, 4);
    m_frequency.snapTo(m_parameters[Frequency].value());
    m_resonance.snapTo(m_parameters[Resonance].value());
    m_depth.snapTo(m_parameters[Depth].value());
    m_mix.snapTo(m_parameters[Mix].value());
}

void RingModulator::push(float x)
{
    m_line[m_write] = x;
    m_write = (m_write + 1) & m_mask;
}

// Leitura cúbica (Hermite) `delay` amostras atrás; 1 é a última escrita.
float RingModulator::readCubic(float delay) const
{
    const float maxDelay = static_cast<float>(m_line.size()) - 4.0f;
    const float d = std::isfinite(delay) ? std::clamp(delay, 2.0f, std::max(maxDelay, 2.0f)) : 2.0f;
    const auto i = static_cast<std::size_t>(d);
    const float f = d - static_cast<float>(i);
    const auto tap = [this](std::size_t back) { return m_line[(m_write - back) & m_mask]; };
    const float xm1 = tap(i - 1), x0 = tap(i), x1 = tap(i + 1), x2 = tap(i + 2);
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

// Xorshift32: ruído uniforme em −1..1, sem alocação.
float RingModulator::nextNoise()
{
    std::uint32_t x = m_noise;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_noise = x;
    return static_cast<float>(x >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

void RingModulator::process(std::vector<float>& buffer)
{
    if (m_line.empty()) return;
    const int mode = choice(Mode, 4);
    if (mode != m_lastMode)
    {
        // A linha guarda o estado do modo anterior.
        std::fill(m_line.begin(), m_line.end(), 0.0f);
        m_lastMode = mode;
    }
    const int source = choice(Source, 3);
    const float rate = m_parameters[Rate].value();
    const double lfoStep = std::clamp(rate / m_sampleRate, 0.0, 0.5);
    const auto hold = std::max<std::size_t>(1, static_cast<std::size_t>(m_sampleRate / std::max(rate, 0.05f)));
    const float nyquist = static_cast<float>(m_sampleRate * 0.45);
    const float swing = msToSamples(kFmSwingMs, m_sampleRate);
    const float sampleRate = static_cast<float>(m_sampleRate);
    m_frequency.setTarget(m_parameters[Frequency].value());
    m_resonance.setTarget(m_parameters[Resonance].value());
    m_depth.setTarget(m_parameters[Depth].value());
    m_mix.setTarget(m_parameters[Mix].value());

    for (float& sample : buffer)
    {
        const float dry = std::isfinite(sample) ? sample : 0.0f;
        const float level = std::abs(dry);
        const float k = level > m_envelope ? m_envAttack : m_envRelease;
        m_envelope = flush(level + (m_envelope - level) * k);

        m_lfoPhase += lfoStep;
        if (m_lfoPhase >= 1.0) m_lfoPhase -= 1.0;
        float modulator = static_cast<float>(std::sin(kTwoPi * m_lfoPhase));
        if (source == Envelope)
        {
            modulator = std::min(m_envelope, 1.0f);
        }
        else if (source == SampleHold)
        {
            if (m_holdLeft == 0)
            {
                m_held = nextNoise();
                m_holdLeft = hold;
            }
            --m_holdLeft;
            modulator = m_held;
        }

        const float hz = std::clamp(m_frequency.nextValue() * std::exp2(kModOctaves * m_depth.nextValue() * modulator),
                                    1.0f, nyquist);
        const float feedback = m_resonance.nextValue();
        const float mix = m_mix.nextValue();
        m_carrierPhase += hz / m_sampleRate;
        if (m_carrierPhase >= 1.0) m_carrierPhase -= 1.0;
        const float carrier = static_cast<float>(std::sin(kTwoPi * m_carrierPhase));

        float wet = dry * carrier;
        if (mode == FrequencyMod)
        {
            push(dry);
            wet = readCubic(2.0f + swing * (1.0f + carrier));
        }
        else if (mode == ResonatorPlus || mode == ResonatorMinus)
        {
            const float sign = mode == ResonatorPlus ? 1.0f : -1.0f;
            const float y = flush(dry + sign * feedback * readCubic(sampleRate / hz));
            push(y);
            wet = y * (1.0f - feedback);
        }
        sample = dry * (1.0f - mix) + wet * mix;
    }
}
