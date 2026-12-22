#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

struct CallbackStats
{
    double sampleRate = 0;
    std::uint32_t frames = 0;
    std::size_t blocks = 0, window = 0, overBudget = 0;
    double budgetMs = 0, averageMs = 0, p95Ms = 0, p99Ms = 0, worstMs = 0;
    double loadPercent = 0;
    // Zero indica que o backend não informou a configuração dos buffers.
    double inputBufferMs = 0, outputBufferMs = 0;
};

// Um único escritor. O controle configura com o dispositivo parado e
// calcula percentis sob demanda, fora do callback.
class CallbackMonitor
{
public:
    static constexpr std::size_t windowSize = 512;
    void reset(double sampleRate, double inputMs = 0, double outputMs = 0);
    void record(std::uint32_t frames, double micros) noexcept;
    CallbackStats snapshot() const;
    std::size_t blocks() const { return m_count.load(std::memory_order_acquire); }
    std::size_t overBudget() const { return m_late.load(std::memory_order_relaxed); }
    double worstMicros() const { return m_worst.load(std::memory_order_relaxed); }
    double lastMicros() const;

private:
    struct Block { std::uint32_t frames; float micros; };
    static_assert(std::atomic<Block>::is_always_lock_free);
    static_assert(std::atomic<double>::is_always_lock_free);
    static_assert(std::atomic<std::size_t>::is_always_lock_free);
    std::array<std::atomic<Block>, 2 * windowSize> m_history{};
    std::atomic<std::size_t> m_count{0}, m_late{0};
    std::atomic<double> m_worst{0};
    double m_rate = 0, m_inputMs = 0, m_outputMs = 0;
};
