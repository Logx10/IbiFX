#include "OutputAnalyzer.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;

float lufs(double energy)
{
    return energy <= 1e-20 ? OutputAnalyzer::kFloorDb : static_cast<float>(-0.691 + 10.0 * std::log10(energy));
}

float clean(float x)
{
    return std::isfinite(x) ? x : 0.0f;
}
}

OutputAnalyzer::OutputAnalyzer()
{
    // Interpolação do true peak: sinc no Nyquist original com janela
    // Blackman, dividida em quatro fases de 12 coeficientes.
    constexpr std::size_t total = kTaps * kPhases;
    const double center = (static_cast<double>(total) - 1.0) / 2.0;
    for (std::size_t i = 0; i < total; ++i)
    {
        const double t = (static_cast<double>(i) - center) / static_cast<double>(kPhases);
        const double sinc = std::abs(t) < 1e-12 ? 1.0 : std::sin(kPi * t) / (kPi * t);
        const double x = static_cast<double>(i) / (static_cast<double>(total) - 1.0);
        const double window = 0.42 - 0.5 * std::cos(2.0 * kPi * x) + 0.08 * std::cos(4.0 * kPi * x);
        m_tpCoefficients[i / kPhases][i % kPhases] = static_cast<float>(sinc * window);
    }
    for (std::size_t p = 0; p < kPhases; ++p)
    {
        float sum = 0;
        for (const auto& tap : m_tpCoefficients) sum += tap[p];
        if (std::abs(sum) > 1e-6f)
            for (auto& tap : m_tpCoefficients) tap[p] /= sum;
    }
    for (auto& sample : m_ring) sample.store(0.0f, std::memory_order_relaxed);
}

double OutputAnalyzer::bandCenter(std::size_t band)
{
    return 20.0 * std::pow(2.0, static_cast<double>(band) / 6.0);
}

void OutputAnalyzer::prepare(double sampleRate)
{
    m_sampleRate = sampleRate > 0 ? sampleRate : 48000.0;
    // Filtro K para qualquer taxa (prewarp bilinear), como no SoundCraft.
    const auto prewarp = [&](double f0) { return std::tan(kPi * std::min(f0, m_sampleRate * 0.49) / m_sampleRate); };
    Biquad shelf, highPass;
    {
        const double f0 = 1681.974450955533, g = 3.999843853973347, q = 0.7071752369554196;
        const double k = prewarp(f0);
        const double vh = std::pow(10.0, g / 20.0);
        const double vb = std::pow(vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;
        shelf.b0 = (vh + vb * k / q + k * k) / a0;
        shelf.b1 = 2.0 * (k * k - vh) / a0;
        shelf.b2 = (vh - vb * k / q + k * k) / a0;
        shelf.a1 = 2.0 * (k * k - 1.0) / a0;
        shelf.a2 = (1.0 - k / q + k * k) / a0;
    }
    {
        const double f0 = 38.13547087602444, q = 0.5003270373238773;
        const double k = prewarp(f0);
        const double a0 = 1.0 + k / q + k * k;
        highPass.b0 = 1.0; highPass.b1 = -2.0; highPass.b2 = 1.0;
        highPass.a1 = 2.0 * (k * k - 1.0) / a0;
        highPass.a2 = (1.0 - k / q + k * k) / a0;
    }
    for (auto& channel : m_filters) channel = {shelf, highPass};
    m_blockLength = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(m_sampleRate * 0.1)));
    m_histogramCount.assign(kHistogramBins, 0);
    m_histogramEnergy.assign(kHistogramBins, 0.0);
    {
        std::lock_guard lock(m_readLock);
        m_fft.prepare(kSpectrumSize);
        m_scratch.assign(kSpectrumSize, {});
        m_window.resize(kSpectrumSize);
        for (std::size_t i = 0; i < kSpectrumSize; ++i)
            m_window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / kSpectrumSize));
    }
    for (auto& sample : m_ring) sample.store(0.0f, std::memory_order_relaxed);
    m_ringRate.store(m_sampleRate, std::memory_order_relaxed);
    clear();
}

void OutputAnalyzer::clear()
{
    for (auto& channel : m_filters)
        for (auto& filter : channel) filter.z1 = filter.z2 = 0;
    m_blockAt = 0;
    m_blockEnergy = {};
    m_sub = {};
    m_subAt = m_subFilled = 0;
    std::fill(m_histogramCount.begin(), m_histogramCount.end(), 0u);
    std::fill(m_histogramEnergy.begin(), m_histogramEnergy.end(), 0.0);
    for (auto& history : m_tpHistory) history.fill(0.0f);
    m_tpAt = {};
    m_truePeak = 0;
    m_momentary.store(kFloorDb, std::memory_order_relaxed);
    m_shortTerm.store(kFloorDb, std::memory_order_relaxed);
    m_integrated.store(kFloorDb, std::memory_order_relaxed);
    m_truePeakDb.store(kFloorDb, std::memory_order_relaxed);
}

void OutputAnalyzer::requestReset()
{
    m_resetRequested.store(true, std::memory_order_release);
}

float OutputAnalyzer::truePeak(std::size_t channel, float x)
{
    auto& history = m_tpHistory[channel];
    std::size_t& at = m_tpAt[channel];
    // Anel espelhado: a janela de kTaps amostras é sempre contígua.
    at = (at + kTaps - 1) % kTaps;
    history[at] = x;
    history[at + kTaps] = x;
    std::array<float, kPhases> y{};
    for (std::size_t tap = 0; tap < kTaps; ++tap)
    {
        const float sample = history[at + tap];
        for (std::size_t p = 0; p < kPhases; ++p) y[p] += m_tpCoefficients[tap][p] * sample;
    }
    float peak = std::abs(x);
    for (float v : y) peak = std::max(peak, std::abs(v));
    return peak;
}

void OutputAnalyzer::process(const float* left, const float* right, std::size_t frames, std::size_t stride)
{
    if (m_histogramCount.empty() || left == nullptr) return;
    if (m_resetRequested.exchange(false, std::memory_order_acq_rel))
    {
        // Só o integrado e o pico: o Momentary segue a janela corrente.
        std::fill(m_histogramCount.begin(), m_histogramCount.end(), 0u);
        std::fill(m_histogramEnergy.begin(), m_histogramEnergy.end(), 0.0);
        for (auto& history : m_tpHistory) history.fill(0.0f);
        m_truePeak = 0;
        m_integrated.store(kFloorDb, std::memory_order_relaxed);
        m_truePeakDb.store(kFloorDb, std::memory_order_relaxed);
    }
    const std::size_t channels = right ? 2 : 1;
    std::uint32_t ringAt = m_ringAt.load(std::memory_order_relaxed);
    float peak = m_truePeak;
    for (std::size_t n = 0; n < frames; ++n)
    {
        const float l = clean(left[n * stride]);
        const float r = right ? clean(right[n * stride]) : l;
        const float samples[2] = {l, r};
        for (std::size_t c = 0; c < channels; ++c)
        {
            const double y = m_filters[c][1].process(m_filters[c][0].process(samples[c]));
            m_blockEnergy[c] += y * y;
            // Um canal só é ouvido nas duas caixas: conta como L e R iguais.
            if (channels == 1) m_blockEnergy[1] += y * y;
            peak = std::max(peak, truePeak(c, samples[c]));
        }
        m_ring[ringAt % kSpectrumSize].store(0.5f * (l + r), std::memory_order_relaxed);
        ++ringAt;
        if (++m_blockAt >= m_blockLength) finishSubBlock();
    }
    m_ringAt.store(ringAt, std::memory_order_release);
    if (peak > m_truePeak)
    {
        m_truePeak = peak;
        m_truePeakDb.store(peak > 1e-8f ? 20.0f * std::log10(peak) : kFloorDb, std::memory_order_relaxed);
    }
}

void OutputAnalyzer::finishSubBlock()
{
    const double length = static_cast<double>(std::max<std::size_t>(1, m_blockAt));
    // Soma de L e R com peso 1, como na BS.1770.
    const double energy = (m_blockEnergy[0] + m_blockEnergy[1]) / length;
    m_blockEnergy = {};
    m_blockAt = 0;
    m_sub[m_subAt] = energy;
    m_subAt = (m_subAt + 1) % kSubBlocks;
    m_subFilled = std::min(m_subFilled + 1, kSubBlocks);
    if (m_subFilled < 4) return;
    const double momentaryEnergy = recentEnergy(4);
    const float momentary = lufs(momentaryEnergy);
    if (momentary > kHistogramMin)
    {
        const auto bin = std::min(kHistogramBins - 1,
            static_cast<std::size_t>((momentary - kHistogramMin) / kHistogramStep));
        ++m_histogramCount[bin];
        m_histogramEnergy[bin] += momentaryEnergy;
    }
    m_momentary.store(momentary, std::memory_order_relaxed);
    m_shortTerm.store(lufs(recentEnergy(kSubBlocks)), std::memory_order_relaxed);
    m_integrated.store(integrated(), std::memory_order_relaxed);
}

double OutputAnalyzer::recentEnergy(std::size_t count) const
{
    count = std::min(count, m_subFilled);
    if (count == 0) return 0;
    double sum = 0;
    for (std::size_t k = 1; k <= count; ++k) sum += m_sub[(m_subAt + kSubBlocks - k) % kSubBlocks];
    return sum / static_cast<double>(count);
}

float OutputAnalyzer::integrated() const
{
    std::uint64_t count = 0;
    double energy = 0;
    for (std::size_t i = 0; i < kHistogramBins; ++i)
    {
        count += m_histogramCount[i];
        energy += m_histogramEnergy[i];
    }
    if (count == 0) return kFloorDb;
    const float gate = lufs(energy / static_cast<double>(count)) - 10.0f;
    std::uint64_t gatedCount = 0;
    double gatedEnergy = 0;
    for (std::size_t i = 0; i < kHistogramBins; ++i)
    {
        const float center = kHistogramMin + (static_cast<float>(i) + 0.5f) * kHistogramStep;
        if (center <= gate) continue;
        gatedCount += m_histogramCount[i];
        gatedEnergy += m_histogramEnergy[i];
    }
    return gatedCount == 0 ? kFloorDb : lufs(gatedEnergy / static_cast<double>(gatedCount));
}

OutputAnalyzer::Loudness OutputAnalyzer::loudness() const
{
    return {m_momentary.load(std::memory_order_relaxed), m_shortTerm.load(std::memory_order_relaxed),
            m_integrated.load(std::memory_order_relaxed), m_truePeakDb.load(std::memory_order_relaxed)};
}

bool OutputAnalyzer::spectrum(std::array<float, kBands>& bands) const
{
    std::lock_guard lock(m_readLock);
    const double rate = m_ringRate.load(std::memory_order_relaxed);
    if (rate <= 0 || m_scratch.size() != kSpectrumSize) return false;
    // As 4096 amostras mais recentes, da mais velha para a mais nova.
    const std::uint32_t end = m_ringAt.load(std::memory_order_acquire);
    for (std::size_t i = 0; i < kSpectrumSize; ++i)
    {
        const float x = m_ring[(end + i) % kSpectrumSize].load(std::memory_order_relaxed);
        m_scratch[i] = {x * m_window[i], 0.0f};
    }
    m_fft.forward(m_scratch);
    // Ganho coerente da Hann é 0,5 e o seno se divide entre +f e -f.
    const double scale = 2.0 / (static_cast<double>(kSpectrumSize) * 0.5);
    const double binHz = rate / static_cast<double>(kSpectrumSize);
    const std::size_t lastBin = kSpectrumSize / 2;
    const auto power = [&](std::size_t k) {
        const double magnitude = std::abs(m_scratch[std::min(k, lastBin)]) * scale;
        return magnitude * magnitude;
    };
    for (std::size_t b = 0; b < kBands; ++b)
    {
        const double center = bandCenter(b);
        const double low = center * std::pow(2.0, -1.0 / 12.0), high = center * std::pow(2.0, 1.0 / 12.0);
        const auto first = static_cast<std::size_t>(std::ceil(low / binHz));
        const auto last = std::min(lastBin, static_cast<std::size_t>(std::floor(high / binHz)));
        double value = 0;
        if (first <= last && center < rate / 2)
            for (std::size_t k = first; k <= last; ++k) value = std::max(value, power(k));
        else if (center < rate / 2)
        {
            // Banda mais estreita que um bin: interpola entre os vizinhos.
            const double position = center / binHz;
            const auto k = static_cast<std::size_t>(position);
            const double t = position - static_cast<double>(k);
            value = power(k) * (1.0 - t) + power(k + 1) * t;
        }
        bands[b] = value > 1e-15 ? static_cast<float>(10.0 * std::log10(value)) : kFloorDb;
    }
    return true;
}
