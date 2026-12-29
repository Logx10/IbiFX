#include "SpaceReverb.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace
{
constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr int kControlInterval = 32;
constexpr double kDampingHz = 4000.0;
constexpr float kDiffusion = 0.65f;
constexpr double kSwingMs = 0.22;
constexpr double kSwingHz = 0.63;

struct Design
{
    double shortestMs, longestMs;    // comprimentos das linhas
    double earlyMs;                  // até onde vão as reflexões iniciais
    double earlyFall;                // queda delas ao longo desse trecho, em dB
    double predelayMs;               // antes da rede
    std::array<double, SpaceReverb::kDiffusers> diffuserMs;
    double shortestRt, rtRange;      // RT60 = shortestRt · rtRange^Decay
    double earlyGain, lateGain;
    double lowHz, lowDb, highHz;     // prateleira de graves e passa-baixas
};

constexpr std::array<Design, 2> kDesigns{{
    {17.3, 47.9, 24.0, 0.5, 6.0, {2.3, 3.7, 6.1, 8.9}, 0.4, 10.0, 0.264, 0.145, 820.0, -7.0, 4060.0},
    {38.1, 96.7, 46.0, 0.0, 12.0, {4.1, 6.7, 9.7, 14.3}, 1.0, 8.0, 0.245, 0.196, 840.0, -5.5, 9900.0},
}};

const Design& design(SpaceReverb::Space space)
{
    return kDesigns[space == SpaceReverb::Space::Room ? 0 : 1];
}

inline float flush(float x)
{
    const float a = std::abs(x);
    return (a > 1e-20f && a < std::numeric_limits<float>::infinity()) ? x : 0.0f;
}

bool prime(std::size_t n)
{
    if (n < 4) return n > 1;
    if (n % 2 == 0) return false;
    for (std::size_t k = 3; k * k <= n; k += 2)
        if (n % k == 0) return false;
    return true;
}

// Comprimentos primos não têm divisor comum: os ecos das linhas não caem
// juntos em taxa nenhuma.
std::size_t primeNear(double samples)
{
    auto n = static_cast<std::size_t>(std::max(2.0, std::round(samples)));
    while (!prime(n)) ++n;
    return n;
}

// Sequência fixa (LCG), para a sala ser sempre a mesma.
double nextRandom(unsigned& state)
{
    state = state * 1664525u + 1013904223u;
    return static_cast<double>(state >> 8) / 16777216.0;
}

void hadamard(std::array<float, SpaceReverb::kLines>& v)
{
    for (std::size_t h = 1; h < v.size(); h *= 2)
        for (std::size_t i = 0; i < v.size(); i += 2 * h)
            for (std::size_t j = i; j < i + h; ++j)
            {
                const float a = v[j], b = v[j + h];
                v[j] = a + b;
                v[j + h] = a - b;
            }
    for (float& x : v) x *= 0.25f;  // 1/√16
}
} // namespace

void SpaceReverb::Ring::allocate(std::size_t longest)
{
    std::size_t length = 4;
    while (length < longest + 4) length *= 2;
    buffer.assign(length, 0.0f);
    mask = length - 1;
    position = 0;
}

void SpaceReverb::Ring::clear()
{
    std::fill(buffer.begin(), buffer.end(), 0.0f);
}

float SpaceReverb::Allpass::process(float x)
{
    const float delayed = buffer[position];
    const float v = flush(x + kDiffusion * delayed);
    buffer[position] = v;
    if (++position >= buffer.size()) position = 0;
    return delayed - kDiffusion * v;
}

double SpaceReverb::rt60(Space space, float decay)
{
    const Design& d = design(space);
    return d.shortestRt * std::pow(d.rtRange, static_cast<double>(std::clamp(decay, 0.0f, 1.0f)));
}

void SpaceReverb::prepare(Space space, double sampleRate, const Controls& controls)
{
    m_space = space;
    m_sampleRate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    const Design& d = design(space);
    const double ms = m_sampleRate * 0.001;

    // Uma reflexão por fatia de tempo, sorteada dentro dela.
    unsigned random = space == Space::Room ? 20261u : 77003u;
    std::size_t longest = 1;
    for (std::size_t side = 0; side < 2; ++side)
        for (std::size_t i = 0; i < kTaps; ++i)
        {
            const double at = (static_cast<double>(i) + 0.15 + 0.7 * nextRandom(random)) / static_cast<double>(kTaps);
            m_tapDelays[side][i] = 1 + static_cast<std::size_t>(std::round(at * d.earlyMs * ms));
            const double level = std::pow(10.0, -d.earlyFall * at / 20.0) * d.earlyGain;
            m_tapGains[side][i] = static_cast<float>(nextRandom(random) < 0.5 ? -level : level);
            longest = std::max(longest, m_tapDelays[side][i]);
        }
    m_predelay = 1 + static_cast<std::size_t>(std::round(d.predelayMs * ms));
    for (Ring& input : m_inputs) input.allocate(std::max(longest, m_predelay));

    for (std::size_t side = 0; side < 2; ++side)
        for (std::size_t i = 0; i < kDiffusers; ++i)
            m_diffusers[side][i].buffer.assign(primeNear(d.diffuserMs[i] * (side == 0 ? 1.0 : 1.083) * ms), 0.0f);

    m_swing = static_cast<float>(kSwingMs * ms);
    m_phaseStep = kSwingHz / m_sampleRate;
    for (std::size_t i = 0; i < kLines; ++i)
    {
        // Progressão geométrica, do mais curto ao mais longo.
        const double position = static_cast<double>(i) / static_cast<double>(kLines - 1);
        m_lengths[i] = primeNear(d.shortestMs * std::pow(d.longestMs / d.shortestMs, position) * ms);
        m_lines[i].allocate(m_lengths[i] + static_cast<std::size_t>(2.0f * m_swing) + 2);
    }

    m_lowPole = static_cast<float>(std::exp(-kTwoPi * d.lowHz / m_sampleRate));
    m_lowGain = static_cast<float>(std::pow(10.0, d.lowDb / 20.0));
    m_highPole = static_cast<float>(std::exp(-kTwoPi * std::min(d.highHz, 0.45 * m_sampleRate) / m_sampleRate));

    m_decay.prepare(m_sampleRate, 0.05f, controls.decay);
    m_damping.prepare(m_sampleRate, 0.05f, controls.damping);
    m_mix.prepare(m_sampleRate, 0.03f, controls.mix);
    m_width.prepare(m_sampleRate, 0.03f, controls.width);
    reset(controls);
}

void SpaceReverb::reset(const Controls& controls)
{
    for (Ring& input : m_inputs) input.clear();
    for (auto& side : m_diffusers)
        for (Allpass& allpass : side)
        {
            std::fill(allpass.buffer.begin(), allpass.buffer.end(), 0.0f);
            allpass.position = 0;
        }
    for (Ring& line : m_lines) line.clear();
    m_states.fill(0.0f);
    m_tones = {};
    m_phase = 0.0;
    m_decay.snapTo(controls.decay);
    m_damping.snapTo(controls.damping);
    m_mix.snapTo(controls.mix);
    m_width.snapTo(controls.width);
    m_appliedDecay = m_appliedDamping = m_appliedMix = -1.0f;
    m_countdown = kControlInterval;
    updateMix();
    updateCoefficients();
}

void SpaceReverb::setTargets(const Controls& controls)
{
    m_decay.setTarget(controls.decay);
    m_damping.setTarget(controls.damping);
    m_mix.setTarget(controls.mix);
    m_width.setTarget(controls.width);
}

void SpaceReverb::updateMix()
{
    const float mix = m_mix.current();
    if (mix == m_appliedMix) return;
    m_appliedMix = mix;
    const double angle = 0.5 * std::numbers::pi * std::clamp(mix, 0.0f, 1.0f);
    m_dryGain = mix >= 1.0f ? 0.0f : static_cast<float>(std::cos(angle));
    m_wetGain = static_cast<float>(std::sin(angle));
}

void SpaceReverb::updateCoefficients()
{
    const float decay = m_decay.current();
    const float damping = m_damping.current();
    if (decay == m_appliedDecay && damping == m_appliedDamping) return;
    m_appliedDecay = decay;
    m_appliedDamping = damping;

    // Damping leva o RT60 em 4 kHz de 100% a 20% do RT60 dos médios.
    const double low = rt60(m_space, decay);
    const double high = low * (1.0 - 0.8 * static_cast<double>(std::clamp(damping, 0.0f, 1.0f)));
    const double cosine = std::cos(kTwoPi * std::min(kDampingHz, 0.4 * m_sampleRate) / m_sampleRate);
    for (std::size_t i = 0; i < kLines; ++i)
    {
        // g(1-b)/(1-b z⁻¹): ganho g em DC; b sai de igualar o módulo em 4 kHz
        // ao ganho pedido lá, uma equação do segundo grau.
        const double seconds = static_cast<double>(m_lengths[i]) / m_sampleRate;
        const double gain = std::pow(10.0, -3.0 * seconds / low);
        const double ratio = std::pow(10.0, -3.0 * seconds * (1.0 / high - 1.0 / low));
        const double square = ratio * ratio;
        double pole = 0.0;
        if (square < 1.0 - 1e-9)
        {
            const double p = 1.0 - square * cosine, q = 1.0 - square;
            pole = (p - std::sqrt(std::max(0.0, p * p - q * q))) / q;
        }
        m_poles[i] = static_cast<float>(pole);
        m_gains[i] = static_cast<float>(gain * (1.0 - pole));
    }
}

float SpaceReverb::shape(Tone& tone, float x) const
{
    tone.low = flush(x + (tone.low - x) * m_lowPole);
    const float shelved = x + (m_lowGain - 1.0f) * tone.low;
    tone.high = flush(shelved + (tone.high - shelved) * m_highPole);
    return tone.high;
}

void SpaceReverb::tick(float inLeft, float inRight, float& outLeft, float& outRight)
{
    m_mix.nextValue();
    updateMix();
    m_decay.nextValue();
    m_damping.nextValue();
    if (--m_countdown <= 0)
    {
        m_countdown = kControlInterval;
        updateCoefficients();
    }

    const std::array<float, 2> input{std::isfinite(inLeft) ? inLeft : 0.0f, std::isfinite(inRight) ? inRight : 0.0f};
    std::array<float, 2> early{}, fed{};
    for (std::size_t side = 0; side < 2; ++side)
    {
        Ring& ring = m_inputs[side];
        ring.push(input[side]);
        for (std::size_t i = 0; i < kTaps; ++i) early[side] += m_tapGains[side][i] * ring.at(m_tapDelays[side][i]);
        fed[side] = ring.at(m_predelay);
        for (Allpass& allpass : m_diffusers[side]) fed[side] = allpass.process(fed[side]);
    }

    m_phase += m_phaseStep;
    if (m_phase >= 1.0) m_phase -= 1.0;
    const float sine = static_cast<float>(std::sin(kTwoPi * m_phase));
    const float cosine = static_cast<float>(std::cos(kTwoPi * m_phase));

    std::array<float, kLines> feedback;
    std::array<float, 2> late{};
    for (std::size_t i = 0; i < kLines; ++i)
    {
        float read;
        if (i % 4 == 1)
        {
            // Linhas 1 e 9 com o seno, 5 e 13 com o cosseno, em oposição.
            const float wave = (i % 8 == 1 ? sine : cosine) * (i < 8 ? 1.0f : -1.0f);
            const float offset = m_swing * (1.0f + wave);
            const auto whole = static_cast<std::size_t>(offset);
            const float a = m_lines[i].at(m_lengths[i] + whole);
            read = a + (m_lines[i].at(m_lengths[i] + whole + 1) - a) * (offset - static_cast<float>(whole));
        }
        else
            read = m_lines[i].at(m_lengths[i]);
        m_states[i] = flush(m_gains[i] * read + m_poles[i] * m_states[i]);
        feedback[i] = m_states[i];
        late[i % 2] += (i / 2) % 2 == 0 ? read : -read;
    }
    hadamard(feedback);
    for (std::size_t i = 0; i < kLines; ++i)
        m_lines[i].push(feedback[i] + ((i / 4) % 2 == 0 ? fed[i % 2] : -fed[i % 2]));

    const float lateGain = static_cast<float>(design(m_space).lateGain);
    const float a = shape(m_tones[0], early[0] + lateGain * late[0]);
    const float b = shape(m_tones[1], early[1] + lateGain * late[1]);
    const float width = m_width.nextValue();
    const float near = 0.5f * (1.0f + width), far = 0.5f * (1.0f - width);
    outLeft = m_dryGain * input[0] + m_wetGain * (near * a + far * b);
    outRight = m_dryGain * input[1] + m_wetGain * (near * b + far * a);
}

void SpaceReverb::processStereo(const Controls& controls, std::vector<float>& left, std::vector<float>& right)
{
    setTargets(controls);
    const std::size_t frames = std::min(left.size(), right.size());
    for (std::size_t i = 0; i < frames; ++i) tick(left[i], right[i], left[i], right[i]);
}

void SpaceReverb::process(const Controls& controls, std::vector<float>& buffer)
{
    setTargets(controls);
    for (float& sample : buffer)
    {
        float left = 0.0f, right = 0.0f;
        tick(sample, sample, left, right);
        sample = 0.5f * (left + right);
    }
}
