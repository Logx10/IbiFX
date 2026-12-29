#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <thread>

// A passagem entre a thread de áudio de um DAW e a de controle.
//
// No Studio, remontar o rig para o dispositivo e o liga de novo. Dentro de um
// DAW ninguém pode parar o host: ele chama process() quando quer. A thread de
// controle fecha a porta, mexe na cadeia e abre; enquanto isso o áudio
// devolve silêncio, sem esperar. Antes de fechar, o som desce em 8 ms, e
// depois sobe do mesmo jeito: a troca vira uma pausa de uns 50 ms, não um
// estalo.
class AudioGate
{
public:
    // --- controle ---
    void close()
    {
        if (m_closed) return;
        m_closed = true;
        m_wanted.store(false, std::memory_order_relaxed);
        // Sem blocos chegando não há o que esperar.
        for (int tries = 0; tries < 80 && !idle() && !m_silent.load(std::memory_order_acquire); ++tries)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        int expected = kOpen;
        while (!m_state.compare_exchange_weak(expected, kClosed, std::memory_order_acquire))
        {
            expected = kOpen;
            std::this_thread::sleep_for(std::chrono::microseconds(50));
        }
    }

    void open()
    {
        if (!m_closed) return;
        m_closed = false;
        m_silent.store(false, std::memory_order_relaxed);
        m_wanted.store(true, std::memory_order_relaxed);
        m_state.store(kOpen, std::memory_order_release);
    }

    // Nenhum bloco há um décimo de segundo: o host não está tocando.
    bool idle() const { return now() - m_lastBlock.load(std::memory_order_relaxed) > 100'000'000; }

    // --- dono do bloco (áudio, ou o controle com o host parado) ---
    bool enter()
    {
        int expected = kOpen;
        return m_state.compare_exchange_strong(expected, kBusy, std::memory_order_acquire);
    }
    void leave() { m_state.store(kOpen, std::memory_order_release); }

    // Áudio: marca que o host está tocando.
    void beat() { m_lastBlock.store(now(), std::memory_order_relaxed); }

    // Áudio, dentro do bloco: a rampa em volta de uma troca.
    void fade(float* left, float* right, std::size_t frames, double sampleRate)
    {
        const bool wanted = m_wanted.load(std::memory_order_relaxed);
        const float target = wanted ? 1.0f : 0.0f;
        // Um rig recém-montado recebe a guitarra no meio de uma nota: os
        // filtros dele assentam calados antes de o som subir.
        if (wanted && m_settle > 0.0)
        {
            m_settle -= static_cast<double>(frames) / sampleRate;
            for (std::size_t i = 0; i < frames; ++i) left[i] = right[i] = 0.0f;
            return;
        }
        if (m_gain != target)
        {
            const auto step = static_cast<float>(1.0 / (0.008 * sampleRate));
            for (std::size_t i = 0; i < frames; ++i)
            {
                m_gain = wanted ? m_gain + step : m_gain - step;
                if (wanted ? m_gain > 1.0f : m_gain < 0.0f) m_gain = target;
                left[i] *= m_gain;
                right[i] *= m_gain;
            }
        }
        else if (!wanted)
            for (std::size_t i = 0; i < frames; ++i) left[i] = right[i] = 0.0f;
        if (!wanted && m_gain == 0.0f)
        {
            m_settle = 0.03;
            m_silent.store(true, std::memory_order_release);
        }
    }

private:
    static constexpr int kOpen = 0, kBusy = 1, kClosed = 2;
    static std::int64_t now()
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    std::atomic<int> m_state{kOpen};
    std::atomic<bool> m_wanted{true}, m_silent{false};
    std::atomic<std::int64_t> m_lastBlock{0};
    float m_gain = 1.0f;    // só do dono do bloco, como a espera
    double m_settle = 0.0;
    bool m_closed = false;  // só do controle
};
