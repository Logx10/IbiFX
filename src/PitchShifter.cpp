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

// Voz 1.
constexpr double kSpliceRangeSeconds = 0.030;
constexpr double kSpliceSearchSeconds = 0.020;
constexpr double kSpliceMatchSeconds = 0.014;
constexpr double kSpliceDelaySeconds = 0.008;
constexpr double kSpliceMaxSeconds = 0.120;
constexpr double kSpliceLatencySeconds = 0.019;
constexpr double kSpliceBufferSeconds = 0.080;

int parameterSemitones(float value)
{
    return static_cast<int>(std::lround(std::clamp(value, -12.0f, 12.0f)));
}
}

PitchShifter::PitchShifter()
{
    m_parameters.emplace_back("semitones", "Semitons", -12.0f, 12.0f, -1.0f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o modelo de antes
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
    m_voice = static_cast<int>(std::lround(m_parameters[2].value()));
    m_latency = static_cast<std::size_t>(std::lround(m_voice == 1 ? kSpliceLatencySeconds * m_sampleRate
                                                                   : m_minDelay + m_window / 2.0));

    // Mais antigo que se lê: o maior atraso, o maior ajuste e o trecho da
    // busca, com folga para a interpolação.
    const auto needed = std::max(static_cast<std::size_t>(m_minDelay + m_window + 2.0 * m_search) + m_match + 8,
                                 static_cast<std::size_t>(kSpliceBufferSeconds * m_sampleRate));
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
    m_delay = m_oldDelay = static_cast<double>(m_latency);
    m_fade = m_similarity = 1.0;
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

double PitchShifter::bestSplice(double from, double to, double current, double& similarity) const
{
    // Busca grossa a ~12 kHz, que basta para os períodos da guitarra, e ajuste
    // fino amostra a amostra em volta do melhor ponto.
    const long coarse = std::max(1L, std::lround(m_sampleRate / 12000.0));
    const auto length = static_cast<long>(kSpliceMatchSeconds * m_sampleRate);
    const auto at = [&](long delay) { return m_circular[(m_write - static_cast<std::size_t>(delay)) & m_mask]; };
    const long reference = std::lround(current);

    const auto score = [&](long candidate, long step) {
        double dot = 0.0, energy = 0.0, energyReference = 0.0;
        for (long n = 0; n < length; n += step)
        {
            const double x = at(candidate + n), y = at(reference + n);
            dot += x * y;
            energy += x * x;
            energyReference += y * y;
        }
        return dot / std::sqrt(energy * energyReference + 1e-18);
    };

    const long first = std::lround(from), last = std::lround(to);
    long best = first;
    double bestScore = -2.0;
    for (long candidate = first; candidate <= last; candidate += coarse)
        if (const double value = score(candidate, coarse); value > bestScore)
        {
            bestScore = value;
            best = candidate;
        }
    const long center = best;
    const long fine = std::max(1L, coarse / 2);
    bestScore = -2.0;
    for (long candidate = std::max(first, center - coarse + 1); candidate <= std::min(last, center + coarse - 1); ++candidate)
        if (const double value = score(candidate, fine); value > bestScore)
        {
            bestScore = value;
            best = candidate;
        }
    similarity = std::clamp(bestScore, 0.0, 1.0);
    // O pico real cai entre amostras: a parábola pelos três pontos acha a
    // fração. Sem ela, o mesmo erro se repetiria em toda emenda e desafinaria.
    double peak = 0.0;
    if (best > first && best < last)
    {
        const double before = score(best - 1, fine), after = score(best + 1, fine);
        const double curve = before - 2.0 * bestScore + after;
        if (curve < -1e-12) peak = std::clamp(0.5 * (before - after) / curve, -0.5, 0.5);
    }
    return static_cast<double>(best) + peak + current - static_cast<double>(reference);
}

void PitchShifter::processSpliced(std::vector<float>& buffer, double slope)
{
    const double speed = std::max(std::fabs(slope), 1e-6);
    const double spend = kSpliceDelaySeconds * m_sampleRate;
    const double fadeStep = 1.0 / std::min(spend / speed, kSpliceMaxSeconds * m_sampleRate);
    // Subindo, o atraso ainda diminui durante a emenda: começa antes.
    const double low = kInterpolationMargin + (slope < 0.0 ? spend : 0.0);
    const double high = low + kSpliceRangeSeconds * m_sampleRate;
    const double search = kSpliceSearchSeconds * m_sampleRate;
    const double furthest = static_cast<double>(m_mask) - 4.0;

    for (float& sample : buffer)
    {
        m_circular[m_write & m_mask] = sample;
        const float fixed = m_fixed.nextValue();
        const float mixAmount = m_smoothedMix.nextValue();

        double wet = 0.0;
        if (fixed < 1.0f)
        {
            double head = readAt(m_delay);
            if (m_fade < 1.0)
            {
                const double in = 0.5 - 0.5 * std::cos(kPi * m_fade);
                const double out = 1.0 - in;
                head = (in * head + out * readAt(m_oldDelay))
                       / std::sqrt(in * in + out * out + 2.0 * in * out * m_similarity);
            }
            wet += (1.0 - fixed) * head;
        }
        if (fixed > 0.0f)
            wet += fixed * m_circular[(m_write - m_latency) & m_mask];

        if (slope != 0.0)
        {
            m_fade = std::min(1.0, m_fade + fadeStep);
            m_delay = std::clamp(m_delay + slope, kInterpolationMargin, furthest);
            m_oldDelay = std::clamp(m_oldDelay + slope, kInterpolationMargin, furthest);
            if (m_fade >= 1.0 && (slope > 0.0 ? m_delay >= high : m_delay <= low))
            {
                m_oldDelay = m_delay;
                m_delay = slope > 0.0 ? bestSplice(low, low + search, m_oldDelay, m_similarity)
                                      : bestSplice(high - search, high, m_oldDelay, m_similarity);
                m_fade = 0.0;
            }
        }

        ++m_write;
        sample = static_cast<float>(sample * (1.0f - mixAmount) + wet * mixAmount);
    }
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
    if (m_voice == 1)
    {
        processSpliced(buffer, slope);
        return;
    }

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
