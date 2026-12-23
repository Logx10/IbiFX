#include "StudioDynamics.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr float kLookaheadMs = 1.5f;

// Coeficiente de um polo para uma constante de tempo em ms.
float timeCoefficient(float ms, double sampleRate)
{
    const double samples = ms * 0.001 * sampleRate;
    return samples < 1e-3 ? 0.0f : static_cast<float>(std::exp(-1.0 / samples));
}

float gainToDb(float gain)
{
    return gain > 1e-8f ? 20.0f * std::log10(gain) : -160.0f;
}

float dbToGain(float db)
{
    return std::pow(10.0f, db / 20.0f);
}

float clean(float x)
{
    return std::isfinite(x) ? x : 0.0f;
}

enum Compressor : std::size_t { Threshold, Ratio, Attack, Release, Knee, Makeup, DetectorHp, Mix };
enum Max : std::size_t { MaxThreshold, Ceiling, MaxRelease };
}

// ---------------------------------------------------------------------------
// Studio Compressor

float StudioCompressor::HighPass::process(float x)
{
    const double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return static_cast<float>(y);
}

StudioCompressor::StudioCompressor()
{
    m_parameters.emplace_back("threshold", "Threshold", -60.0f, 0.0f, -18.0f);
    m_parameters.emplace_back("ratio", "Ratio", 1.0f, 20.0f, 3.0f);
    m_parameters.emplace_back("attack", "Attack", 0.1f, 100.0f, 10.0f);
    m_parameters.emplace_back("release", "Release", 10.0f, 1000.0f, 150.0f);
    m_parameters.emplace_back("knee", "Knee", 0.0f, 12.0f, 6.0f);
    m_parameters.emplace_back("makeup", "Makeup", 0.0f, 24.0f, 0.0f);
    m_parameters.emplace_back("detectorHp", "Detector HP", 20.0f, 300.0f, 80.0f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 1.0f);
}

const char* StudioCompressor::name() const
{
    return "StudioCompressor";
}

float StudioCompressor::staticReductionDb(float levelDb, float threshold, float ratio, float knee)
{
    const float slope = 1.0f - 1.0f / std::max(ratio, 1.0f);
    const float over = levelDb - threshold;
    if (knee > 1e-3f && 2.0f * std::abs(over) <= knee)
    {
        const float t = over + knee / 2.0f;
        return slope * t * t / (2.0f * knee);
    }
    return over > 0.0f ? slope * over : 0.0f;
}

void StudioCompressor::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = sampleRate > 0 ? sampleRate : 48000.0;
    m_smooth = timeCoefficient(20.0f, m_sampleRate);
    m_detectorHz = -1;
    update();
    m_makeup = dbToGain(parameterAt(Makeup).value());
    m_mix = parameterAt(Mix).value();
    reset();
}

void StudioCompressor::reset()
{
    m_hpLeft.z1 = m_hpLeft.z2 = m_hpRight.z1 = m_hpRight.z2 = 0;
    m_reduction = 0;
    clearMeter();
}

void StudioCompressor::update()
{
    m_attack = timeCoefficient(parameterAt(Attack).value(), m_sampleRate);
    m_release = timeCoefficient(parameterAt(Release).value(), m_sampleRate);
    const float hz = parameterAt(DetectorHp).value();
    if (hz == m_detectorHz) return;
    m_detectorHz = hz;
    HighPass design;
    if (hz > 20.5f)
    {
        // Passa-altas Butterworth (RBJ), só no detector.
        const double w0 = 2.0 * kPi * std::min<double>(hz, m_sampleRate * 0.45) / m_sampleRate;
        const double cw = std::cos(w0), alpha = std::sin(w0) / (2.0 * 0.70710678118654752);
        const double a0 = 1.0 + alpha;
        design.b0 = (1.0 + cw) / 2.0 / a0;
        design.b1 = -(1.0 + cw) / a0;
        design.b2 = design.b0;
        design.a1 = -2.0 * cw / a0;
        design.a2 = (1.0 - alpha) / a0;
    }
    for (HighPass* filter : {&m_hpLeft, &m_hpRight})
    {
        filter->b0 = design.b0; filter->b1 = design.b1; filter->b2 = design.b2;
        filter->a1 = design.a1; filter->a2 = design.a2;
    }
}

void StudioCompressor::run(float* left, float* right, std::size_t frames)
{
    update();
    const float threshold = parameterAt(Threshold).value();
    const float ratio = parameterAt(Ratio).value();
    const float knee = parameterAt(Knee).value();
    const float makeupTarget = dbToGain(parameterAt(Makeup).value());
    const float mixTarget = parameterAt(Mix).value();
    float maxReduction = 0;
    for (std::size_t n = 0; n < frames; ++n)
    {
        const float l = clean(left[n]);
        const float r = right ? clean(right[n]) : l;
        float level = std::abs(m_hpLeft.process(l));
        if (right) level = std::max(level, std::abs(m_hpRight.process(r)));
        const float target = staticReductionDb(gainToDb(level), threshold, ratio, knee);
        const float coefficient = target > m_reduction ? m_attack : m_release;
        m_reduction = target + (m_reduction - target) * coefficient;
        if (!std::isfinite(m_reduction)) m_reduction = 0;
        maxReduction = std::max(maxReduction, m_reduction);
        m_makeup = makeupTarget + (m_makeup - makeupTarget) * m_smooth;
        m_mix = mixTarget + (m_mix - mixTarget) * m_smooth;
        const float wet = dbToGain(-m_reduction) * m_makeup;
        const float gain = (1.0f - m_mix) + wet * m_mix;
        left[n] = l * gain;
        if (right) right[n] = r * gain;
    }
    publish(maxReduction);
}

void StudioCompressor::process(std::vector<float>& buffer)
{
    run(buffer.data(), nullptr, buffer.size());
}

void StudioCompressor::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    run(left.data(), right.data(), std::min(left.size(), right.size()));
}

// ---------------------------------------------------------------------------
// Maximizer

Maximizer::Maximizer()
{
    m_parameters.emplace_back("threshold", "Threshold", -24.0f, 0.0f, 0.0f);
    m_parameters.emplace_back("ceiling", "Ceiling", -12.0f, 0.0f, -1.0f);
    m_parameters.emplace_back("release", "Release", 1.0f, 1000.0f, 50.0f);
}

const char* Maximizer::name() const
{
    return "Maximizer";
}

std::size_t Maximizer::latencySamples() const
{
    return m_lookahead - 1;
}

void Maximizer::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = sampleRate > 0 ? sampleRate : 48000.0;
    m_lookahead = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(kLookaheadMs * 0.001 * m_sampleRate)));
    const std::size_t delay = std::max<std::size_t>(1, m_lookahead - 1);
    m_delayLeft.assign(delay, 0.0f);
    m_delayRight.assign(delay, 0.0f);
    m_windowTime.assign(m_lookahead, 0);
    m_windowValue.assign(m_lookahead, 1.0f);
    m_smooth.assign(m_lookahead, 1.0f);
    m_driveStep = 1.0f - timeCoefficient(20.0f, m_sampleRate);
    m_drive = dbToGain(-parameterAt(MaxThreshold).value());
    reset();
}

void Maximizer::reset()
{
    std::fill(m_delayLeft.begin(), m_delayLeft.end(), 0.0f);
    std::fill(m_delayRight.begin(), m_delayRight.end(), 0.0f);
    m_delayAt = 0;
    m_windowHead = m_windowLength = 0;
    m_clock = 0;
    std::fill(m_smooth.begin(), m_smooth.end(), 1.0f);
    m_smoothAt = 0;
    m_sum = static_cast<double>(m_smooth.size());
    m_held = 1.0f;
    clearMeter();
}

// Menor pedido de ganho entre os últimos m_lookahead instantes, em O(1)
// amortizado: a fila guarda só os pedidos que ainda podem ser o mínimo.
float Maximizer::windowMin(float request)
{
    const std::size_t capacity = m_windowValue.size();
    const std::uint64_t now = m_clock++;
    if (capacity == 0) return std::min(request, 1.0f);
    while (m_windowLength > 0 && m_windowTime[m_windowHead] + m_lookahead <= now)
    {
        m_windowHead = (m_windowHead + 1) % capacity;
        --m_windowLength;
    }
    while (m_windowLength > 0 && m_windowValue[(m_windowHead + m_windowLength - 1) % capacity] >= request)
        --m_windowLength;
    if (m_windowLength == capacity)
    {
        m_windowHead = (m_windowHead + 1) % capacity;
        --m_windowLength;
    }
    const std::size_t slot = (m_windowHead + m_windowLength) % capacity;
    m_windowTime[slot] = now;
    m_windowValue[slot] = request;
    ++m_windowLength;
    return std::min(m_windowValue[m_windowHead], 1.0f);
}

void Maximizer::run(float* left, float* right, std::size_t frames)
{
    if (m_smooth.empty()) return; // sem prepare(): passa direto
    const float driveTarget = dbToGain(-parameterAt(MaxThreshold).value());
    // O teto é garantia: muda na hora.
    const float ceiling = dbToGain(parameterAt(Ceiling).value());
    m_release = timeCoefficient(parameterAt(MaxRelease).value(), m_sampleRate);
    const std::size_t lookahead = m_smooth.size();
    const std::size_t delay = m_lookahead - 1;
    float minGain = 1.0f;
    for (std::size_t n = 0; n < frames; ++n)
    {
        m_drive += (driveTarget - m_drive) * m_driveStep;
        const float l = clean(left[n]) * m_drive;
        const float r = right ? clean(right[n]) * m_drive : l;
        const float peak = std::max(std::abs(l), std::abs(r));
        const float request = peak > ceiling ? ceiling / peak : 1.0f;
        const float hold = windowMin(request);
        m_held = hold < m_held ? hold : hold + (m_held - hold) * m_release;
        m_sum += static_cast<double>(m_held) - m_smooth[m_smoothAt];
        m_smooth[m_smoothAt] = m_held;
        m_smoothAt = (m_smoothAt + 1) % lookahead;
        // Soma de novo a cada janela para não acumular erro de arredondamento.
        if (m_smoothAt == 0)
        {
            m_sum = 0;
            for (float v : m_smooth) m_sum += v;
        }
        const float gain = std::clamp(static_cast<float>(m_sum / static_cast<double>(lookahead)), 0.0f, 1.0f);
        minGain = std::min(minGain, gain);
        float delayedLeft = l, delayedRight = r;
        if (delay > 0)
        {
            delayedLeft = m_delayLeft[m_delayAt];
            delayedRight = m_delayRight[m_delayAt];
            m_delayLeft[m_delayAt] = l;
            m_delayRight[m_delayAt] = r;
            m_delayAt = (m_delayAt + 1) % delay;
        }
        left[n] = std::clamp(delayedLeft * gain, -ceiling, ceiling);
        if (right) right[n] = std::clamp(delayedRight * gain, -ceiling, ceiling);
    }
    publish(-gainToDb(minGain));
}

void Maximizer::process(std::vector<float>& buffer)
{
    run(buffer.data(), nullptr, buffer.size());
}

void Maximizer::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    run(left.data(), right.data(), std::min(left.size(), right.size()));
}

float takeGainReductionDb(AudioModule& module)
{
    if (auto* meter = dynamic_cast<GainReductionMeter*>(&module)) return meter->takeGainReductionDb();
    return -1.0f;
}
