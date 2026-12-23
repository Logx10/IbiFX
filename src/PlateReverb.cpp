#include "PlateReverb.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
constexpr double kTwoPi = 6.283185307179586;
constexpr float kMaxPredelayMs = 250.0f;
constexpr float kSizeMin = 0.35f;
constexpr float kSizeMax = 1.6f;
constexpr float kModMs = 0.4f;
constexpr float kModHz = 1.1f;
constexpr int kControlInterval = 32;

constexpr std::array<float, PlateReverb::kLines> kLineMs = {13.71f, 17.93f, 21.07f, 24.73f,
                                                             28.31f, 32.89f, 36.13f, 40.31f};
constexpr std::array<float, PlateReverb::kDiffusers> kDiffuserMs = {3.13f, 4.27f, 7.93f, 11.29f};
// O lado direito usa difusores 7,1 % mais longos.
constexpr float kRightSpread = 1.071f;

enum Param : std::size_t { Mix, Predelay, Decay, Size, Damping, Diffusion, Width, LowCut };

// Zera denormais e não finitos no caminho realimentado.
inline float flush(float x)
{
    const float a = std::abs(x);
    return (a > 1e-25f && a < std::numeric_limits<float>::infinity()) ? x : 0.0f;
}

inline float clean(float x)
{
    return std::isfinite(x) ? x : 0.0f;
}

float msToSamples(float ms, double sampleRate)
{
    return std::max(0.0f, static_cast<float>(ms * 0.001 * sampleRate));
}

// Size 0..1 vira o fator 0,35..1,6 sobre o comprimento das linhas.
float sizeFactor(float size)
{
    return kSizeMin + (kSizeMax - kSizeMin) * std::clamp(size, 0.0f, 1.0f);
}

// Hadamard 8×8 normalizada, rápida e no lugar.
void hadamard8(std::array<float, PlateReverb::kLines>& v)
{
    for (std::size_t h = 1; h < v.size(); h *= 2)
        for (std::size_t i = 0; i < v.size(); i += 2 * h)
            for (std::size_t j = i; j < i + h; ++j)
            {
                const float a = v[j], b = v[j + h];
                v[j] = a + b;
                v[j + h] = a - b;
            }
    const float scale = 1.0f / std::sqrt(static_cast<float>(v.size()));
    for (float& x : v) x *= scale;
}
} // namespace

// ------------------------------------------------------------------ peças

void PlateReverb::DelayLine::allocate(std::size_t maxDelay)
{
    std::size_t length = 4;
    while (length < maxDelay + 4) length *= 2;
    buffer.assign(length, 0.0f);
    mask = length - 1;
    pos = 0;
}

void PlateReverb::DelayLine::clear()
{
    std::fill(buffer.begin(), buffer.end(), 0.0f);
}

void PlateReverb::DelayLine::push(float x)
{
    buffer[pos] = x;
    pos = (pos + 1) & mask;
}

float PlateReverb::DelayLine::tap(std::size_t d) const
{
    return buffer[(pos - d) & mask];
}

float PlateReverb::DelayLine::read(float d) const
{
    const float maxDelay = std::max(1.0f, static_cast<float>(buffer.size()) - 3.0f);
    d = std::isfinite(d) ? std::clamp(d, 1.0f, maxDelay) : 1.0f;
    const auto i = static_cast<std::size_t>(d);
    const float f = d - static_cast<float>(i);
    const float a = tap(i);
    return a + (tap(i + 1) - a) * f;
}

float PlateReverb::Allpass::process(float x, float g)
{
    const float d = buffer[pos];
    const float v = x + g * d;
    buffer[pos] = flush(v);
    if (++pos >= buffer.size()) pos = 0;
    return d - g * v;
}

float PlateReverb::HighPass::process(float x)
{
    const double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    if (std::abs(z1) < 1e-30) z1 = 0;
    if (std::abs(z2) < 1e-30) z2 = 0;
    return static_cast<float>(y);
}

// ------------------------------------------------------------------ módulo

PlateReverb::PlateReverb()
{
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.30f);
    m_parameters.emplace_back("predelay", "Pre-Delay", 0.0f, kMaxPredelayMs, 20.0f);
    m_parameters.emplace_back("decay", "Decay", 0.1f, 20.0f, 2.5f);
    m_parameters.emplace_back("size", "Size", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("damping", "HF Damping", 1000.0f, 20000.0f, 10000.0f);
    m_parameters.emplace_back("diffusion", "Diffusion", 0.0f, 1.0f, 0.85f);
    m_parameters.emplace_back("width", "Width", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("lowcut", "Low Cut", 20.0f, 1000.0f, 20.0f);
}

const char* PlateReverb::name() const
{
    return "PlateReverb";
}

double PlateReverb::tailSilenceSeconds() const
{
    const double longestLine = kLineMs.back() * kSizeMax * 0.001;
    return std::max(0.2, m_parameters[Predelay].value() * 0.001 + longestLine + 0.1);
}

void PlateReverb::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    const double sr = m_sampleRate;

    const auto preMax = static_cast<std::size_t>(msToSamples(kMaxPredelayMs, sr)) + 4;
    for (DelayLine& line : m_pre) line.allocate(preMax);
    for (std::size_t side = 0; side < 2; ++side)
    {
        const float spread = side == 0 ? 1.0f : kRightSpread;
        for (std::size_t k = 0; k < kDiffusers; ++k)
        {
            const auto length = static_cast<std::size_t>(msToSamples(kDiffuserMs[k] * spread, sr));
            m_diffusers[side][k].buffer.assign(std::max<std::size_t>(1, length), 0.0f);
            m_diffusers[side][k].pos = 0;
        }
    }
    m_modDepth = msToSamples(kModMs, sr);
    for (std::size_t i = 0; i < kLines; ++i)
    {
        m_lineSamples[i] = msToSamples(kLineMs[i], sr);
        m_lines[i].allocate(static_cast<std::size_t>(m_lineSamples[i] * kSizeMax + m_modDepth * 2.0f + 4.0f));
    }
    m_lfoStep = kModHz / sr;

    // Rampas do original: 30 ms para mix e width, 100 ms para o pré-atraso,
    // 200 ms para o tamanho. Os que só existiam como degrau ganham 50 ms.
    m_mix.prepare(sr, 0.03f, m_parameters[Mix].value());
    m_predelay.prepare(sr, 0.1f, m_parameters[Predelay].value());
    m_decay.prepare(sr, 0.05f, m_parameters[Decay].value());
    m_size.prepare(sr, 0.2f, m_parameters[Size].value());
    m_damping.prepare(sr, 0.05f, m_parameters[Damping].value());
    m_diffusion.prepare(sr, 0.05f, m_parameters[Diffusion].value());
    m_width.prepare(sr, 0.03f, m_parameters[Width].value());
    m_lowCut.prepare(sr, 0.05f, m_parameters[LowCut].value());
    m_prepared = true;
    reset();
}

void PlateReverb::reset()
{
    for (DelayLine& line : m_pre) line.clear();
    for (auto& side : m_diffusers)
        for (Allpass& allpass : side)
        {
            std::fill(allpass.buffer.begin(), allpass.buffer.end(), 0.0f);
            allpass.pos = 0;
        }
    for (DelayLine& line : m_lines) line.clear();
    m_lowpass.fill(0.0f);
    m_lowCutLeft.z1 = m_lowCutLeft.z2 = m_lowCutRight.z1 = m_lowCutRight.z2 = 0;
    m_lfo = 0.0;
    snapSmoothers();
    m_appliedDecay = m_appliedSize = m_appliedDamping = m_appliedLowCut = -1;
    updateCoefficients();
    m_controlCountdown = kControlInterval;
}

void PlateReverb::snapSmoothers()
{
    m_mix.snapTo(m_parameters[Mix].value());
    m_predelay.snapTo(m_parameters[Predelay].value());
    m_decay.snapTo(m_parameters[Decay].value());
    m_size.snapTo(m_parameters[Size].value());
    m_damping.snapTo(m_parameters[Damping].value());
    m_diffusion.snapTo(m_parameters[Diffusion].value());
    m_width.snapTo(m_parameters[Width].value());
    m_lowCut.snapTo(m_parameters[LowCut].value());
}

void PlateReverb::setTargets()
{
    m_mix.setTarget(m_parameters[Mix].value());
    m_predelay.setTarget(m_parameters[Predelay].value());
    m_decay.setTarget(m_parameters[Decay].value());
    m_size.setTarget(m_parameters[Size].value());
    m_damping.setTarget(m_parameters[Damping].value());
    m_diffusion.setTarget(m_parameters[Diffusion].value());
    m_width.setTarget(m_parameters[Width].value());
    m_lowCut.setTarget(m_parameters[LowCut].value());
}

void PlateReverb::updateCoefficients()
{
    const float decay = m_decay.current();
    const float size = m_size.current();
    if (decay != m_appliedDecay || size != m_appliedSize)
    {
        // Ganho por linha para o RT60 pedido no comprimento atual dela.
        const float rt60 = std::max(decay, 0.05f);
        const float factor = sizeFactor(size);
        for (std::size_t i = 0; i < kLines; ++i)
        {
            const float seconds = kLineMs[i] * factor * 0.001f;
            m_gains[i] = std::min(std::pow(10.0f, -3.0f * seconds / rt60), 0.9999f);
        }
        m_appliedDecay = decay;
        m_appliedSize = size;
    }
    const float damping = m_damping.current();
    if (damping != m_appliedDamping)
    {
        m_damp = static_cast<float>(std::exp(-kTwoPi * damping / m_sampleRate));
        m_appliedDamping = damping;
    }
    const float lowCut = m_lowCut.current();
    if (lowCut != m_appliedLowCut)
    {
        // Butterworth (Q = 1/√2), como o biquad do original.
        const double hz = std::min<double>(lowCut, m_sampleRate * 0.45);
        const double w0 = kTwoPi * hz / m_sampleRate;
        const double cw = std::cos(w0), alpha = std::sin(w0) / (2.0 * 0.70710678118654752);
        const double a0 = 1.0 + alpha;
        for (HighPass* filter : {&m_lowCutLeft, &m_lowCutRight})
        {
            filter->b0 = (1.0 + cw) / 2.0 / a0;
            filter->b1 = -(1.0 + cw) / a0;
            filter->b2 = filter->b0;
            filter->a1 = -2.0 * cw / a0;
            filter->a2 = (1.0 - alpha) / a0;
        }
        m_appliedLowCut = lowCut;
    }
}

void PlateReverb::tick(float inLeft, float inRight, float& wetLeft, float& wetRight)
{
    // Parâmetros desta amostra.
    const float predelay = msToSamples(m_predelay.nextValue(), m_sampleRate);
    const float diffusion = 0.7f * m_diffusion.nextValue();
    const float size = sizeFactor(m_size.nextValue());
    m_decay.nextValue();
    m_damping.nextValue();
    m_lowCut.nextValue();
    if (--m_controlCountdown <= 0)
    {
        m_controlCountdown = kControlInterval;
        updateCoefficients();
    }

    // Pré-atraso e difusão, um lado por vez.
    std::array<float, 2> ins = {inLeft, inRight};
    for (std::size_t side = 0; side < 2; ++side)
    {
        DelayLine& pre = m_pre[side];
        pre.push(ins[side]);
        float v = predelay < 1.0f ? ins[side] : pre.read(predelay);
        for (Allpass& allpass : m_diffusers[side]) v = allpass.process(v, diffusion);
        ins[side] = v;
    }

    // LFO de modulação: seno e cosseno em quadratura, sinais alternados.
    m_lfo += m_lfoStep;
    if (m_lfo >= 1.0) m_lfo -= 1.0;
    const float s = static_cast<float>(std::sin(kTwoPi * m_lfo));
    const float c = static_cast<float>(std::cos(kTwoPi * m_lfo));
    const std::array<float, kLines> mods = {0.0f, s, 0.0f, c, 0.0f, -s, 0.0f, -c};

    std::array<float, kLines> out{};
    std::array<float, kLines> feedback{};
    for (std::size_t i = 0; i < kLines; ++i)
    {
        const float raw = m_lines[i].read(m_lineSamples[i] * size + m_modDepth * (1.0f + mods[i]));
        m_lowpass[i] = flush(raw + (m_lowpass[i] - raw) * m_damp);
        out[i] = raw;
        feedback[i] = m_lowpass[i] * m_gains[i];
    }
    hadamard8(feedback);
    for (std::size_t i = 0; i < kLines; ++i)
        m_lines[i].push(flush(feedback[i] + ins[i % 2] * 0.5f));

    // Saídas de linhas diferentes para L e R: caudas descorrelacionadas.
    wetLeft = m_lowCutLeft.process(0.4f * (out[0] - out[2] + out[4] - out[6]));
    wetRight = m_lowCutRight.process(0.4f * (out[1] - out[3] + out[5] - out[7]));
}

void PlateReverb::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    if (!m_prepared) return;
    setTargets();
    const std::size_t frames = std::min(left.size(), right.size());
    for (std::size_t n = 0; n < frames; ++n)
    {
        const float dryLeft = clean(left[n]);
        const float dryRight = clean(right[n]);
        float wetLeft = 0, wetRight = 0;
        tick(dryLeft, dryRight, wetLeft, wetRight);
        // Width: interpola entre (L, R) e a média, sem mexer na soma mono.
        const float mid = 0.5f * (wetLeft + wetRight);
        const float side = 0.5f * (wetLeft - wetRight) * m_width.nextValue();
        const float mix = m_mix.nextValue();
        left[n] = dryLeft * (1.0f - mix) + (mid + side) * mix;
        right[n] = dryRight * (1.0f - mix) + (mid - side) * mix;
    }
}

void PlateReverb::process(std::vector<float>& buffer)
{
    // Mono: a mesma entrada nos dois lados, saída na média deles.
    if (!m_prepared) return;
    setTargets();
    for (float& sample : buffer)
    {
        const float dry = clean(sample);
        float wetLeft = 0, wetRight = 0;
        tick(dry, dry, wetLeft, wetRight);
        m_width.nextValue();
        const float mix = m_mix.nextValue();
        sample = dry * (1.0f - mix) + 0.5f * (wetLeft + wetRight) * mix;
    }
}
