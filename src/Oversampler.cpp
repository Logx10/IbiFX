#include "Oversampler.h"

#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;

// Corte do passa-baixa em hertz, na escala de um motor a 48 kHz: 22 kHz.
// Ver o comentário do header sobre a escolha. O filtro escala com a taxa.
constexpr double kCutoffHz = 22000.0;
constexpr double kReferenceRate = 48000.0;

template <std::size_t Taps>
void design(std::array<float, Taps>& result, int factor)
{
    // Fração da taxa SOBREAMOSTRADA: 22 kHz de 192 kHz em 4×.
    const double cutoff = kCutoffHz / (kReferenceRate * factor);
    const double center = static_cast<double>(Taps - 1) / 2.0;
    double sum = 0.0;

    for (std::size_t n = 0; n < Taps; ++n)
    {
        const double x = static_cast<double>(n) - center;
        const double sinc = (std::fabs(x) < 1e-9)
            ? 2.0 * cutoff
            : std::sin(2.0 * kPi * cutoff * x) / (kPi * x);
        const double window = 0.42 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(n) / (Taps - 1))
                            + 0.08 * std::cos(4.0 * kPi * static_cast<double>(n) / (Taps - 1));

        const double tap = sinc * window;
        result[n] = static_cast<float>(tap);
        sum += tap;
    }

    // Ganho exatamente 1 em DC: um sinal grave passa sem mudar de volume.
    for (float& tap : result)
        tap = static_cast<float>(static_cast<double>(tap) / sum);
}
}

Oversampler::Oversampler(int factor)
{
    // Força o cálculo dos coeficientes aqui, ao construir o módulo, e não
    // na primeira chamada de process() — que seria na thread de áudio.
    tables();
    setFactor(factor);
}

bool Oversampler::setFactor(int factor)
{
    if (!validFactor(factor))
        return false;
    m_factor = factor;
    reset();
    return true;
}

void Oversampler::reset()
{
    m_upHistory.fill(0.0f);
    m_downHistory.fill(0.0f);
    m_upPosition = 0;
    m_downPosition = 0;
}

const Oversampler::Tables& Oversampler::tables()
{
    static const Tables result = []
    {
        Tables built;
        design(built.x2, 2);
        design(built.x4, 4);
        design(built.x8, 8);
        return built;
    }();
    return result;
}
