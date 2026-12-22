#include "PitchShifter.h"

#include <algorithm>
#include <cmath>

#include "Interpolation.h"

namespace
{
constexpr double kPi = 3.141592653589793;

// Janela que o atraso varre antes de saltar. Maior = trocas mais raras e
// mais suaves em notas graves, mas mais atraso (metade dela entra na
// latência). 20 ms equilibra as duas coisas para guitarra.
constexpr double kWindowSeconds = 0.020;

// Quanto a cabeça pode se deslocar para casar com a outra no salto. Cobre
// meio período de notas a partir de ~125 Hz; abaixo disso o casamento é
// parcial.
constexpr double kSearchSeconds = 0.004;

// Trecho comparado na busca.
constexpr double kMatchSeconds = 0.004;

// Hermite lê duas amostras à frente da posição: o atraso nunca fica abaixo
// disso, nem com o maior ajuste para trás.
constexpr double kInterpolationMargin = 4.0;

int parameterSemitones(float value)
{
    return static_cast<int>(std::lround(std::clamp(value, -12.0f, 12.0f)));
}
}

PitchShifter::PitchShifter()
{
    m_parameters.emplace_back("semitones", "Semitons", -12.0f, 12.0f, -1.0f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 1.0f);
}

const char* PitchShifter::name() const
{
    return "PitchShifter";
}

std::size_t PitchShifter::latencySamples() const
{
    return m_latency;
}

void PitchShifter::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    m_window = std::round(kWindowSeconds * m_sampleRate);
    m_search = std::round(kSearchSeconds * m_sampleRate);
    m_match = static_cast<std::size_t>(std::round(kMatchSeconds * m_sampleRate));
    m_minDelay = m_search + kInterpolationMargin;
    m_latency = static_cast<std::size_t>(std::lround(m_minDelay + m_window / 2.0));

    // Mais antigo que se lê: o maior atraso, o maior ajuste e o trecho da
    // busca, com folga para a interpolação.
    const auto needed = static_cast<std::size_t>(m_minDelay + m_window + 2.0 * m_search) + m_match + 8;
    std::size_t size = 1;
    while (size < needed)
        size <<= 1;
    m_circular.assign(size, 0.0f);
    m_mask = size - 1;

    const bool still = parameterSemitones(m_parameters[0].value()) == 0;
    m_fixed.prepare(m_sampleRate, kDefaultRampSeconds, still ? 1.0f : 0.0f);
    m_smoothedMix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    reset();
}

void PitchShifter::reset()
{
    std::fill(m_circular.begin(), m_circular.end(), 0.0f);
    m_write = m_circular.size();
    // A cabeça 0 começa no meio da janela, com peso 1 e atraso igual à
    // latência declarada; a 1 está com peso 0, pronta para saltar.
    m_heads[0] = {0.5, 0.0};
    m_heads[1] = {0.0, 0.0};
    m_fixed.snapTo(parameterSemitones(m_parameters[0].value()) == 0 ? 1.0f : 0.0f);
    m_smoothedMix.snapTo(m_parameters[1].value());
}

double PitchShifter::readAt(double delay) const
{
    const double position = static_cast<double>(m_write) - delay;
    const double floorPosition = std::floor(position);
    const auto base = static_cast<std::size_t>(floorPosition);
    const auto t = static_cast<float>(position - floorPosition);
    return hermite(m_circular[(base - 1) & m_mask], m_circular[base & m_mask],
                   m_circular[(base + 1) & m_mask], m_circular[(base + 2) & m_mask], t);
}

double PitchShifter::nominalDelay(double phase, double slope) const
{
    // Descendo, o atraso cresce ao longo da janela; subindo, diminui.
    return m_minDelay + m_window * (slope > 0.0 ? phase : 1.0 - phase);
}

double PitchShifter::alignedOffset(double nominal, double otherDelay) const
{
    const auto other = static_cast<std::size_t>(std::lround(otherDelay));
    double energyOther = 0.0;
    for (std::size_t n = 0; n < m_match; n += 2)
    {
        const float y = m_circular[(m_write - other - n) & m_mask];
        energyOther += static_cast<double>(y) * y;
    }
    if (energyOther < 1e-12)
        return 0.0;

    double best = 0.0;
    double bestScore = -2.0;
    const auto reach = static_cast<long>(m_search);
    for (long shift = -reach; shift <= reach; shift += 2)
    {
        const auto candidate = static_cast<std::size_t>(std::lround(nominal + static_cast<double>(shift)));
        double dot = 0.0;
        double energy = 0.0;
        for (std::size_t n = 0; n < m_match; n += 2)
        {
            const float x = m_circular[(m_write - candidate - n) & m_mask];
            const float y = m_circular[(m_write - other - n) & m_mask];
            dot += static_cast<double>(x) * y;
            energy += static_cast<double>(x) * x;
        }
        const double score = dot / std::sqrt(energy * energyOther + 1e-12);
        // Empate: fica com o ajuste menor, mais perto do atraso nominal.
        if (score > bestScore + 1e-9 || (std::fabs(score - bestScore) <= 1e-9 && std::fabs(shift) < std::fabs(best)))
        {
            bestScore = score;
            best = static_cast<double>(shift);
        }
    }
    return best;
}

void PitchShifter::process(std::vector<float>& buffer)
{
    // Sem prepare(), não há buffer: passa o sinal intocado.
    if (m_circular.empty())
        return;

    const int semitones = parameterSemitones(m_parameters[0].value());
    const double slope = semitones == 0 ? 0.0 : 1.0 - std::exp2(semitones / 12.0);
    // Inverter o sentido da varredura (de grave para agudo ou o contrário)
    // muda o atraso nominal de cada cabeça: espelha a fase para o atraso
    // continuar onde estava.
    if (slope * m_slope < 0.0)
        for (Head& head : m_heads)
            head.phase = 1.0 - head.phase;
    if (slope != 0.0)
        m_slope = slope;
    const double step = std::fabs(m_slope) / m_window;
    m_fixed.setTarget(semitones == 0 ? 1.0f : 0.0f);
    m_smoothedMix.setTarget(m_parameters[1].value());

    for (float& sample : buffer)
    {
        m_circular[m_write & m_mask] = sample;
        const float fixed = m_fixed.nextValue();
        const float mixAmount = m_smoothedMix.nextValue();

        double wet = 0.0;
        if (fixed < 1.0f)
        {
            double heads = 0.0;
            for (const Head& head : m_heads)
            {
                const double weight = std::sin(kPi * head.phase);
                heads += weight * weight * readAt(nominalDelay(head.phase, m_slope) + head.offset);
            }
            wet += (1.0 - fixed) * heads;
        }
        if (fixed > 0.0f)
            wet += fixed * m_circular[(m_write - m_latency) & m_mask];

        // Com 0 semitons as cabeças param; o atraso fixo assume o som.
        if (slope != 0.0)
        {
            for (int k = 0; k < 2; ++k)
            {
                Head& head = m_heads[k];
                head.phase += step;
                if (head.phase >= 1.0)
                {
                    head.phase -= 1.0;
                    const Head& other = m_heads[1 - k];
                    head.offset = alignedOffset(nominalDelay(head.phase, m_slope),
                                                nominalDelay(other.phase, m_slope) + other.offset);
                }
            }
        }

        ++m_write;
        sample = static_cast<float>(sample * (1.0f - mixAmount) + wet * mixAmount);
    }
}

void PitchShifter::setSemitones(float semitones)
{
    m_parameters[0].setValue(semitones);
}

float PitchShifter::semitones() const
{
    return m_parameters[0].value();
}

void PitchShifter::setMix(float amount)
{
    m_parameters[1].setValue(amount);
}

float PitchShifter::mix() const
{
    return m_parameters[1].value();
}

std::size_t PitchShifter::bufferSize() const
{
    return m_circular.size();
}
