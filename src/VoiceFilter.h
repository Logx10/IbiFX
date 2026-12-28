#pragma once

#include <array>
#include <cmath>

// Filtro de segunda ordem para acertar a voz de um canal: sino ou prateleira,
// com as fórmulas do Audio EQ Cookbook, em double e forma direta II
// transposta. step é o período da taxa em que ele roda.
class VoiceFilter
{
public:
    void bell(double hertz, double decibels, double q, double step)
    {
        const double a = std::pow(10.0, decibels / 40.0), w = kTwoPi * hertz * step;
        const double c = std::cos(w), alpha = std::sin(w) / (2.0 * q), scale = 1.0 / (1.0 + alpha / a);
        m_gains = {scale * (1.0 + alpha * a), -2.0 * scale * c, scale * (1.0 - alpha * a),
                   -2.0 * scale * c, scale * (1.0 - alpha / a)};
        reset();
    }

    // side: -1 para graves, +1 para agudos.
    void shelf(int side, double hertz, double decibels, double step)
    {
        const double a = std::pow(10.0, decibels / 40.0), w = kTwoPi * hertz * step, s = side;
        const double c = s * std::cos(w), slope = std::sqrt(a) * std::sin(w) / 0.7;
        const double up = a + 1.0, down = a - 1.0, scale = 1.0 / (up - down * c + slope);
        m_gains = {scale * a * (up + down * c + slope), -2.0 * s * scale * a * (down + up * c),
                   scale * a * (up + down * c - slope), 2.0 * s * scale * (down - up * c),
                   scale * (up - down * c - slope)};
        reset();
    }

    void reset() { m_state = {}; }

    double process(double input)
    {
        const double output = m_gains[0] * input + m_state[0];
        m_state[0] = m_gains[1] * input - m_gains[3] * output + m_state[1];
        m_state[1] = m_gains[2] * input - m_gains[4] * output;
        return output;
    }

private:
    static constexpr double kTwoPi = 6.283185307179586;
    std::array<double, 5> m_gains{1.0, 0.0, 0.0, 0.0, 0.0};
    std::array<double, 2> m_state{};
};
