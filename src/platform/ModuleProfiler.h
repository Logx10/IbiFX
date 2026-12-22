#pragma once

#include "ModuleChain.h"

#include <atomic>
#include <chrono>
#include <memory>

// Observer opcional. Um intervalo cobre o slot inteiro, inclusive o
// roteamento e a segunda via estéreo. Os relógios também têm custo.
class ModuleProfiler final : private ModuleChain::Observer
{
public:
    void prepare(std::size_t size)
    {
        m_slots = std::make_unique<Slot[]>(size);
        m_size = size;
        m_published = 0;
        m_current = 0;
        m_blocks = 0;
    }

    // Cada ativação inicia uma janela nova, mesmo se desligar e religar
    // antes do próximo callback. Gerações ímpares habilitam a medição.
    bool enabled() const { return (m_generation.load(std::memory_order_relaxed) & 1) != 0; }
    void enable(bool on)
    {
        if (on != enabled()) m_generation.fetch_add(1, std::memory_order_relaxed);
    }

    double micros(std::size_t index) const
    {
        if (!enabled() || index >= m_size || m_published.load(std::memory_order_acquire) != m_generation.load())
            return -1;
        return m_slots[index].average.load(std::memory_order_relaxed);
    }

    ModuleChain::Observer* beginBlock() noexcept
    {
        const auto generation = m_generation.load(std::memory_order_relaxed);
        if (!(generation & 1)) return nullptr;
        if (generation != m_current)
        {
            m_current = generation;
            m_blocks = 0;
        }
        return this;
    }

private:
    using Clock = std::chrono::steady_clock;
    struct Slot
    {
        double total = 0;
        std::atomic<double> average{0};
    };
    static constexpr unsigned batch = 32;
    std::unique_ptr<Slot[]> m_slots;
    std::size_t m_size = 0;
    std::atomic<unsigned> m_generation{0}, m_published{0};
    unsigned m_current = 0, m_blocks = 0;
    Clock::time_point m_last;

    void observe(std::size_t position, std::span<const float>) noexcept override
    {
        if (position > m_size)
        {
            if (++m_blocks == batch)
            {
                m_published.store(m_current, std::memory_order_release);
                m_blocks = 0;
            }
            return;
        }

        const auto now = Clock::now();
        if (position)
        {
            auto& slot = m_slots[position - 1];
            const double elapsed = std::chrono::duration<double, std::micro>(now - m_last).count();
            slot.total = m_blocks ? slot.total + elapsed : elapsed;
            if (m_blocks + 1 == batch)
                slot.average.store(slot.total / batch, std::memory_order_relaxed);
        }
        m_last = now;
    }
};
