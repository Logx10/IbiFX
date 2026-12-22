#pragma once

#include "SmoothedValue.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

enum class BypassMode : std::uint8_t { Hard, Smooth, Trails };

struct BypassSettings
{
    BypassMode mode = BypassMode::Trails;
    bool presetTrails = false;
    std::uint16_t maxSeconds = 10;
};

// Relógio em amostras. Uma pausa entre ecos não significa fim da cauda.
// A saída chega a zero por rampa, inclusive ao atingir o limite de tempo.
class TailDecay
{
public:
    void start(double rate, double silenceSeconds, int maxSeconds)
    {
        m_quiet = 0;
        m_window = std::max<std::size_t>(1, std::ceil(rate * silenceSeconds));
        m_remaining = static_cast<std::size_t>(rate * std::clamp(maxSeconds, 1, 30));
        m_release = std::max<std::size_t>(1, std::lround(rate * 0.005));
    }

    void shorten() { m_remaining = std::min(m_remaining, m_release); }
    bool finished() const { return m_remaining == 0; }

    float next(float peak)
    {
        if (!m_remaining) return 0;
        m_quiet = peak < 0.00001f ? m_quiet + 1 : 0;
        if (m_quiet >= m_window) shorten();
        --m_remaining;
        return m_remaining >= m_release ? 1.0f : static_cast<float>(m_remaining) / m_release;
    }

private:
    std::size_t m_quiet = 0, m_window = 0, m_remaining = 0, m_release = 1;
};

struct BypassState
{
    SmoothedValue send, wet;
    TailDecay decay;
    bool bypassed = false;
    bool sleeping = false;
    bool trails = false;

    void prepare(double rate, bool off)
    {
        bypassed = sleeping = off;
        trails = false;
        send.prepare(rate, 0.005f, 1);
        wet.prepare(rate, 0.005f, off ? 0 : 1);
    }
};
