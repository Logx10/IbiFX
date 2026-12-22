#include "CallbackMonitor.h"

#include <algorithm>

void CallbackMonitor::reset(double sampleRate, double inputMs, double outputMs)
{
    m_rate = sampleRate;
    m_inputMs = inputMs;
    m_outputMs = outputMs;
    m_count = 0;
    m_worst = 0;
    m_late = 0;
}

void CallbackMonitor::record(std::uint32_t frames, double micros) noexcept
{
    const auto index = m_count.load(std::memory_order_relaxed);
    m_history[index % m_history.size()].store({frames, static_cast<float>(micros)},
                                             std::memory_order_relaxed);
    if (micros > worstMicros())
        m_worst.store(micros, std::memory_order_relaxed);
    if (micros * m_rate > frames * 1'000'000.0)
        m_late.store(overBudget() + 1, std::memory_order_relaxed);
    m_count.store(index + 1, std::memory_order_release);
}

double CallbackMonitor::lastMicros() const
{
    const auto count = blocks();
    return count ? m_history[(count - 1) % m_history.size()].load(std::memory_order_relaxed).micros : 0;
}

CallbackStats CallbackMonitor::snapshot() const
{
    CallbackStats stats;
    stats.sampleRate = m_rate;
    stats.inputBufferMs = m_inputMs;
    stats.outputBufferMs = m_outputMs;
    stats.blocks = blocks();
    stats.overBudget = overBudget();
    stats.worstMs = worstMicros() / 1000;
    if (!stats.blocks || m_rate <= 0) return stats;

    const auto n = std::min(stats.blocks, windowSize);
    std::array<float, windowSize> times;
    double totalMicros = 0, totalFrames = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const auto index = (stats.blocks - n + i) % m_history.size();
        const auto block = m_history[index].load(std::memory_order_relaxed);
        times[i] = block.micros;
        totalMicros += block.micros;
        totalFrames += block.frames;
        stats.frames = block.frames;
    }
    // A segunda metade do anel dá folga à leitura. Se a UI ficou
    // suspensa por uma janela inteira, descarte a amostra incompleta.
    if (blocks() - stats.blocks > windowSize || !totalFrames) return stats;

    std::sort(times.begin(), times.begin() + n);
    stats.window = n;
    stats.budgetMs = stats.frames * 1000.0 / m_rate;
    stats.averageMs = totalMicros / (1000.0 * n);
    stats.p95Ms = times[(95 * n - 1) / 100] / 1000.0;
    stats.p99Ms = times[(99 * n - 1) / 100] / 1000.0;
    // Ponderação pelo áudio efetivamente entregue, inclusive com blocos variáveis.
    stats.loadPercent = totalMicros * m_rate / (totalFrames * 10000.0);
    return stats;
}
