#include "StereoEffects.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
// Cruzamento do tempo antigo para o novo no Ping-Pong, voz 1.
constexpr double kPingPongFadeSeconds = 0.03;

// Mistura dos dois lados com o width descrito em StereoEffects.h.
inline void spread(float dryLeft, float dryRight, float a, float b, float mix, float width,
                   float& outLeft, float& outRight)
{
    const float near = 0.5f * (1.0f + width);
    const float far = 0.5f * (1.0f - width);
    outLeft = dryLeft * (1.0f - mix) + mix * (a * near + b * far);
    outRight = dryRight * (1.0f - mix) + mix * (b * near + a * far);
}
} // namespace

// ---------------------------------------------------------------- StereoChorus

StereoChorus::StereoChorus()
{
    m_parameters.emplace_back("rate", "Rate", 0.1f, 5.0f, 0.6f);
    m_parameters.emplace_back("depth", "Depth", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("width", "Width", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: a cópia do CE-2

    // Os dois chorus internos entregam só o molhado; a mistura é daqui.
    m_left.setMix(1.0f);
    m_right.setMix(1.0f);
    m_right.setStartPhase(0.5);
}

const char* StereoChorus::name() const
{
    return "StereoChorus";
}

void StereoChorus::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    const auto frames = static_cast<std::size_t>(std::max(blockSize, 64));
    m_wetLeft.assign(frames, 0.0f);
    m_wetRight.assign(frames, 0.0f);
    m_mono.assign(frames, 0.0f);
    for (Chorus* chorus : {&m_left, &m_right})
    {
        chorus->setRate(m_parameters[0].value());
        chorus->setDepth(m_parameters[1].value());
        chorus->prepare(sampleRate, blockSize);
    }
    m_mix.prepare(sampleRate, kDefaultRampSeconds, m_parameters[2].value());
    m_width.prepare(sampleRate, kDefaultRampSeconds, m_parameters[3].value());
}

void StereoChorus::reset()
{
    m_left.reset();
    m_right.reset();
    m_mix.snapTo(m_parameters[2].value());
    m_width.snapTo(m_parameters[3].value());
}

void StereoChorus::render(const float* inLeft, const float* inRight, float* outLeft, float* outRight,
                          std::size_t frames)
{
    const bool rack = m_parameters[4].value() >= 0.5f;
    for (Chorus* chorus : {&m_left, &m_right})
    {
        chorus->setRate(m_parameters[0].value());
        chorus->setDepth(m_parameters[1].value());
        chorus->setVoice(rack ? 2 : 0);
    }
    m_mix.setTarget(m_parameters[2].value());
    m_width.setTarget(m_parameters[3].value());

    // Os buffers internos têm o tamanho do bloco do prepare(); um bloco maior
    // vai em pedaços, sem realocar na thread de áudio.
    const std::size_t chunk = m_wetLeft.size();
    for (std::size_t start = 0; start < frames; start += chunk)
    {
        const std::size_t count = std::min(chunk, frames - start);
        m_wetLeft.resize(count);
        m_wetRight.resize(count);
        std::copy_n(inLeft + start, count, m_wetLeft.begin());
        std::copy_n(inRight + start, count, m_wetRight.begin());
        m_left.process(m_wetLeft);
        m_right.process(m_wetRight);
        for (std::size_t i = 0; i < count; ++i)
        {
            const std::size_t n = start + i;
            const float mix = m_mix.nextValue();
            const float width = m_width.nextValue();
            if (rack)
            {
                const float dry = std::sqrt(1.0f - mix);
                const float wet = std::sqrt(mix);
                const float near = wet * 0.5f * (1.0f + width);
                const float far = wet * 0.5f * (1.0f - width);
                const float a = m_wetLeft[i], b = m_wetRight[i];
                // No caminho mono, outLeft é o próprio inRight: lê antes de escrever.
                const float dryRight = dry * inRight[n];
                outLeft[n] = dry * inLeft[n] + a * near + b * far;
                outRight[n] = dryRight + b * near + a * far;
            }
            else
                spread(inLeft[n], inRight[n], m_wetLeft[i], m_wetRight[i], mix, width, outLeft[n], outRight[n]);
        }
        m_wetLeft.resize(chunk);
        m_wetRight.resize(chunk);
    }
}

void StereoChorus::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    if (m_wetLeft.empty()) return;
    const std::size_t frames = std::min(left.size(), right.size());
    render(left.data(), right.data(), left.data(), right.data(), frames);
}

void StereoChorus::process(std::vector<float>& buffer)
{
    // Mono: os dois lados recebem o mesmo sinal e a saída é a média de L e R.
    if (m_wetLeft.empty()) return;
    const std::size_t chunk = m_mono.size();
    for (std::size_t start = 0; start < buffer.size(); start += chunk)
    {
        const std::size_t count = std::min(chunk, buffer.size() - start);
        float* data = buffer.data() + start;
        std::copy_n(data, count, m_mono.begin());
        render(data, data, data, m_mono.data(), count);
        for (std::size_t i = 0; i < count; ++i) data[i] = 0.5f * (data[i] + m_mono[i]);
    }
}

// --------------------------------------------------------------- PingPongDelay

PingPongDelay::PingPongDelay()
{
    m_parameters.emplace_back("time", "Time", 0.02f, 1.0f, 0.32f);
    m_parameters.emplace_back("feedback", "Feedback", 0.0f, 0.9f, 0.45f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.35f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o eco de antes
}

const char* PingPongDelay::name() const
{
    return "PingPongDelay";
}

double PingPongDelay::tailSilenceSeconds() const
{
    // Cada lado só ecoa a cada duas voltas.
    return 2.0 * m_parameters[0].value() + 0.05;
}

void PingPongDelay::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    const auto samples =
        static_cast<std::size_t>(std::ceil(m_parameters[0].maxValue() * m_sampleRate)) + 1;
    m_left.assign(samples, 0.0f);
    m_right.assign(samples, 0.0f);
    m_write = 0;
    m_feedback.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_mix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());
    m_equalPower = m_parameters[3].value() >= 0.5f;
    m_fadeLength = std::max(1, static_cast<int>(std::lround(kPingPongFadeSeconds * m_sampleRate)));
    updateTargets();
    m_delay = m_wanted;
    m_fadeLeft = 0;
    m_appliedMix = -1.0f;
}

void PingPongDelay::reset()
{
    std::fill(m_left.begin(), m_left.end(), 0.0f);
    std::fill(m_right.begin(), m_right.end(), 0.0f);
    m_write = 0;
    m_feedback.snapTo(m_parameters[1].value());
    m_mix.snapTo(m_parameters[2].value());
    m_fadeLeft = 0;
    m_appliedMix = -1.0f;
    if (m_left.empty()) return;
    updateTargets();
    m_delay = m_wanted;
}

void PingPongDelay::updateTargets()
{
    m_wanted = std::clamp<std::size_t>(
        static_cast<std::size_t>(std::lround(m_parameters[0].value() * m_sampleRate)), 1, m_left.size() - 1);
    if (!m_equalPower) m_delay = m_wanted;
    m_feedback.setTarget(m_parameters[1].value());
    m_mix.setTarget(m_parameters[2].value());
}

void PingPongDelay::tick(float inLeft, float inRight, float& outLeft, float& outRight)
{
    const std::size_t size = m_left.size();
    const std::size_t read = (m_write + size - m_delay) % size;
    float echoLeft = m_left[read];
    float echoRight = m_right[read];
    if (m_equalPower)
    {
        // Um giro que chega no meio de um cruzamento espera ele terminar.
        if (m_fadeLeft == 0 && m_wanted != m_delay)
        {
            m_next = m_wanted;
            m_fadeLeft = m_fadeLength;
        }
        if (m_fadeLeft > 0)
        {
            const std::size_t other = (m_write + size - m_next) % size;
            const float done = 1.0f - static_cast<float>(m_fadeLeft) / static_cast<float>(m_fadeLength);
            echoLeft += (m_left[other] - echoLeft) * done;
            echoRight += (m_right[other] - echoRight) * done;
            if (--m_fadeLeft == 0) m_delay = m_next;
        }
    }
    const float feedback = m_feedback.nextValue();
    const float mix = m_mix.nextValue();

    // A entrada entra só pela esquerda; a esquerda alimenta a direita e a
    // direita volta para a esquerda. Ecos: L em T, R em 2T, L em 3T...
    m_left[m_write] = 0.5f * (inLeft + inRight) + echoRight * feedback;
    m_right[m_write] = echoLeft * feedback;
    m_write = (m_write + 1) % size;

    if (mix != m_appliedMix)
    {
        m_appliedMix = mix;
        const float angle = 0.5f * std::numbers::pi_v<float> * mix;
        m_dryGain = !m_equalPower ? 1.0f - mix : mix >= 1.0f ? 0.0f : std::cos(angle);
        m_wetGain = m_equalPower ? std::sin(angle) : mix;
    }
    outLeft = inLeft * m_dryGain + echoLeft * m_wetGain;
    outRight = inRight * m_dryGain + echoRight * m_wetGain;
}

void PingPongDelay::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    if (m_left.empty()) return;
    updateTargets();
    const std::size_t frames = std::min(left.size(), right.size());
    for (std::size_t i = 0; i < frames; ++i) tick(left[i], right[i], left[i], right[i]);
}

void PingPongDelay::process(std::vector<float>& buffer)
{
    // Em mono os ecos não se sobrepõem no tempo: somar os dois lados devolve
    // um delay comum, com cada eco no volume cheio.
    if (m_left.empty()) return;
    updateTargets();
    for (float& sample : buffer)
    {
        float outLeft = 0, outRight = 0;
        tick(sample, sample, outLeft, outRight);
        sample = outLeft + outRight - sample * m_dryGain;
    }
}

// ------------------------------------------------------------------ StereoHall

StereoHall::StereoHall()
{
    m_parameters.emplace_back("decay", "Decay", 0.0f, 0.98f, 0.82f);
    m_parameters.emplace_back("damping", "Damping", 0.0f, 1.0f, 0.4f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.3f);
    m_parameters.emplace_back("width", "Width", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: os combs
    m_right.setSpread(23);
}

const char* StereoHall::name() const
{
    return "StereoHall";
}

SpaceReverb::Controls StereoHall::spaceControls() const
{
    return {m_parameters[0].value() / 0.98f, m_parameters[1].value(), m_parameters[2].value(), m_parameters[3].value()};
}

void StereoHall::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_voice = static_cast<int>(std::lround(m_parameters[4].value()));
    if (m_voice != 0)
    {
        m_space.prepare(SpaceReverb::Space::Hall, sampleRate, spaceControls());
        return;
    }
    for (Reverb* reverb : {&m_left, &m_right})
    {
        reverb->setDecay(m_parameters[0].value());
        reverb->setDamping(m_parameters[1].value());
        reverb->prepare(sampleRate, blockSize);
    }
    m_mix.prepare(sampleRate, kDefaultRampSeconds, m_parameters[2].value());
    m_width.prepare(sampleRate, kDefaultRampSeconds, m_parameters[3].value());
}

void StereoHall::reset()
{
    if (m_voice != 0)
    {
        m_space.reset(spaceControls());
        return;
    }
    m_left.reset();
    m_right.reset();
    m_mix.snapTo(m_parameters[2].value());
    m_width.snapTo(m_parameters[3].value());
}

void StereoHall::tick(float inLeft, float inRight, float& outLeft, float& outRight)
{
    // As duas caudas nascem da mesma soma, como no Freeverb; só os
    // comprimentos das linhas mudam de um lado para o outro.
    const float input = 0.5f * (inLeft + inRight);
    const float a = m_left.processWetSample(input);
    const float b = m_right.processWetSample(input);
    spread(inLeft, inRight, a, b, m_mix.nextValue(), m_width.nextValue(), outLeft, outRight);
}

void StereoHall::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    if (m_voice != 0)
    {
        m_space.processStereo(spaceControls(), left, right);
        return;
    }
    for (Reverb* reverb : {&m_left, &m_right})
    {
        reverb->setDecay(m_parameters[0].value());
        reverb->setDamping(m_parameters[1].value());
    }
    m_mix.setTarget(m_parameters[2].value());
    m_width.setTarget(m_parameters[3].value());
    const std::size_t frames = std::min(left.size(), right.size());
    for (std::size_t i = 0; i < frames; ++i) tick(left[i], right[i], left[i], right[i]);
}

void StereoHall::process(std::vector<float>& buffer)
{
    if (m_voice != 0)
    {
        m_space.process(spaceControls(), buffer);
        return;
    }
    for (Reverb* reverb : {&m_left, &m_right})
    {
        reverb->setDecay(m_parameters[0].value());
        reverb->setDamping(m_parameters[1].value());
    }
    m_mix.setTarget(m_parameters[2].value());
    m_width.setTarget(m_parameters[3].value());
    for (float& sample : buffer)
    {
        float outLeft = 0, outRight = 0;
        tick(sample, sample, outLeft, outRight);
        sample = 0.5f * (outLeft + outRight);
    }
}
