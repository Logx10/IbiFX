#include "Chorus.h"

#include <algorithm>
#include <cmath>

#include "Interpolation.h"

namespace
{
// Atraso mínimo e quanto o LFO pode somar a ele, em segundos — ver o
// comentário no .h. Abaixo de ~5 ms a soma vira filtro pente (flanger);
// acima de ~15 ms começa a soar como eco curto (slapback).
// BBD MN3007 dos Boss CE: 1024 estágios, atraso = 1024 / (2 · clock). O
// clock fica em ~110 kHz e o LFO o desloca até ±25,1% com Depth no máximo,
// de 3,7 a 6,2 ms.
constexpr double kBbdStages = 1024.0;
constexpr double kCenterClock = 110000.0;
constexpr double kClockSwing = 0.251;
constexpr double kLongestDelay = kBbdStages / (2.0 * kCenterClock * (1.0 - kClockSwing));

// Triângulo de -1 a 1, começando em 0 e subindo.
double triangle(double phase)
{
    return phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0;
}

// Vizinhas que a interpolação de Hermite (Interpolation.h) lê além da
// amostra de base: uma antes e duas depois. É a folga que o buffer precisa
// ter.
constexpr std::size_t kInterpolationMargin = 4;
}

Chorus::Chorus()
{
    m_parameters.emplace_back("rate", "Rate", 0.1f, 5.0f, 0.8f);
    m_parameters.emplace_back("depth", "Depth", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.5f);
}

const char* Chorus::name() const
{
    return "Chorus";
}

void Chorus::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    const std::size_t samples =
        static_cast<std::size_t>(std::ceil(kLongestDelay * m_sampleRate)) + kInterpolationMargin;

    m_circular.assign(samples, 0.0f);
    m_writePosition = 0;
    m_phase = m_startPhase;

    m_smoothedDepth.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_smoothedMix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());
}

void Chorus::reset()
{
    std::fill(m_circular.begin(), m_circular.end(), 0.0f);
    m_writePosition = 0;
    m_phase = m_startPhase;

    m_smoothedDepth.snapTo(m_parameters[1].value());
    m_smoothedMix.snapTo(m_parameters[2].value());
}

void Chorus::process(std::vector<float>& buffer)
{
    // Sem prepare(), não há buffer: passa o sinal intocado em vez de ler
    // fora da memória — mesma política do Delay.
    if (m_circular.empty())
        return;

    m_smoothedDepth.setTarget(m_parameters[1].value());
    m_smoothedMix.setTarget(m_parameters[2].value());

    const double phaseIncrement = static_cast<double>(m_parameters[0].value()) / m_sampleRate;
    const std::size_t size = m_circular.size();

    for (float& sample : buffer)
    {
        const float depthAmount = m_smoothedDepth.nextValue();
        const float mixAmount = m_smoothedMix.nextValue();

        // Escreve ANTES de ler: o atraso mínimo (5 ms) é muito maior que as
        // duas amostras à frente que a interpolação lê, então a leitura
        // nunca alcança a posição recém-escrita.
        m_circular[m_writePosition] = sample;

        const double clock = kCenterClock * (1.0 + kClockSwing * static_cast<double>(depthAmount) * triangle(m_phase));
        const double delaySamples = kBbdStages / (2.0 * clock) * m_sampleRate;

        // Posição de leitura com fração, recuada a partir da escrita.
        double readPosition = static_cast<double>(m_writePosition) - delaySamples;
        if (readPosition < 0.0)
            readPosition += static_cast<double>(size);

        const auto base = static_cast<std::size_t>(readPosition);
        const float fraction = static_cast<float>(readPosition - static_cast<double>(base));

        const float ym1 = m_circular[(base + size - 1) % size];
        const float y0 = m_circular[base % size];
        const float y1 = m_circular[(base + 1) % size];
        const float y2 = m_circular[(base + 2) % size];

        const float wet = hermite(ym1, y0, y1, y2, fraction);

        sample = sample * (1.0f - mixAmount) + wet * mixAmount;

        m_writePosition = (m_writePosition + 1) % size;

        m_phase += phaseIncrement;
        if (m_phase >= 1.0)
            m_phase -= 1.0;
    }
}

void Chorus::setRate(float hertz)
{
    m_parameters[0].setValue(hertz);
}

float Chorus::rate() const
{
    return m_parameters[0].value();
}

void Chorus::setDepth(float amount)
{
    m_parameters[1].setValue(amount);
}

float Chorus::depth() const
{
    return m_parameters[1].value();
}

void Chorus::setMix(float amount)
{
    m_parameters[2].setValue(amount);
}

float Chorus::mix() const
{
    return m_parameters[2].value();
}

std::size_t Chorus::bufferSize() const
{
    return m_circular.size();
}

void Chorus::setStartPhase(double cycles)
{
    m_startPhase = cycles - std::floor(cycles);
}
