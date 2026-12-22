#include "StreamResampler.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include <stdexcept>
#include <string>

namespace
{
constexpr double kPi = 3.14159265358979323846;
// Passagens por zero do sinc de cada lado, medidas na taxa mais baixa. Mais
// passagens estreitam a faixa de transição e custam mais multiplicações.
constexpr double kZeroCrossings = 24.0;
// Corte como fração da menor das duas Nyquist. A faixa de transição fica
// em torno dele; a 44,1 kHz, a resposta é plana até cerca de 18 kHz.
constexpr double kCutoff = 0.92;
// Janela de Kaiser com lóbulos laterais perto de -85 dB.
constexpr double kKaiserBeta = 8.6;
// Limite de fases da tabela. 44,1 ↔ 48 kHz usa 160 ou 147.
constexpr long long kMaxPhases = 4096;

double besselI0(double x)
{
    double sum = 1.0;
    double term = 1.0;
    for (int k = 1; k < 64; ++k)
    {
        const double ratio = x / (2.0 * k);
        term *= ratio * ratio;
        sum += term;
        if (term < 1e-15 * sum)
            break;
    }
    return sum;
}

long long integerRate(double rate)
{
    if (!std::isfinite(rate) || rate < 1.0 || rate > 1e7 || std::abs(rate - std::round(rate)) > 1e-6)
        throw std::invalid_argument("a conversão de taxa precisa de taxas inteiras e positivas, em Hz");
    return std::llround(rate);
}
}

void StreamResampler::prepare(double inputRate, double outputRate, int maxInputFrames)
{
    if (maxInputFrames <= 0)
        throw std::invalid_argument("StreamResampler::prepare precisa de bloco positivo");
    const long long in = integerRate(inputRate);
    const long long out = integerRate(outputRate);
    const long long common = std::gcd(in, out);
    const long long phases = out / common;
    const long long advance = in / common;
    if (phases > kMaxPhases)
        throw std::invalid_argument("as taxas " + std::to_string(in) + " e " + std::to_string(out)
                                    + " Hz não têm uma razão simples para conversão");

    const double cutoff = kCutoff * std::min(1.0, static_cast<double>(out) / static_cast<double>(in));
    const int half = static_cast<int>(std::ceil(kZeroCrossings / cutoff));
    const int taps = 2 * half;
    const double windowNorm = besselI0(kKaiserBeta);

    std::vector<float> table(static_cast<std::size_t>(phases * taps));
    std::vector<double> row(static_cast<std::size_t>(taps));
    for (long long phase = 0; phase < phases; ++phase)
    {
        const double fraction = static_cast<double>(phase) / static_cast<double>(phases);
        double sum = 0.0;
        for (int j = 0; j < taps; ++j)
        {
            // Distância, em amostras de entrada, entre o instante da saída e
            // a amostra j do núcleo.
            const double distance = fraction + half - 1 - j;
            const double x = distance / half;
            const double window = std::abs(x) < 1.0 ? besselI0(kKaiserBeta * std::sqrt(1.0 - x * x)) / windowNorm : 0.0;
            const double arg = kPi * cutoff * distance;
            const double sinc = std::abs(arg) < 1e-12 ? 1.0 : std::sin(arg) / arg;
            row[static_cast<std::size_t>(j)] = cutoff * sinc * window;
            sum += row[static_cast<std::size_t>(j)];
        }
        // Ganho exato de 1 em DC para toda posição fracionária.
        for (int j = 0; j < taps; ++j)
            table[static_cast<std::size_t>(phase * taps + j)] = static_cast<float>(row[static_cast<std::size_t>(j)] / sum);
    }

    m_table = std::move(table);
    m_taps = taps;
    m_half = half;
    m_phases = static_cast<int>(phases);
    m_advance = static_cast<int>(advance);
    m_maxInput = maxInputFrames;
    m_history.assign(static_cast<std::size_t>(taps + maxInputFrames), 0.0f);
    reset();
}

void StreamResampler::reset()
{
    std::fill(m_history.begin(), m_history.end(), 0.0f);
    // Silêncio antes da primeira amostra, para que a primeira saída fique
    // alinhada com a primeira entrada.
    m_filled = m_half - 1;
    m_index = 0;
    m_phase = 0;
}

int StreamResampler::maxOutput(int inputFrames) const
{
    const long long available = static_cast<long long>(m_taps) + std::max(inputFrames, 0);
    return static_cast<int>(available * m_phases / m_advance + 2);
}

int StreamResampler::process(const float* input, int frames, float* output)
{
    int produced = 0;
    while (frames > 0)
    {
        const int chunk = std::min(frames, m_maxInput);
        std::memcpy(m_history.data() + m_filled, input, static_cast<std::size_t>(chunk) * sizeof(float));
        m_filled += chunk;
        input += chunk;
        frames -= chunk;

        while (m_index + m_taps <= m_filled)
        {
            const float* x = m_history.data() + m_index;
            const float* h = m_table.data() + static_cast<std::size_t>(m_phase) * static_cast<std::size_t>(m_taps);
            float sum = 0.0f;
            for (int j = 0; j < m_taps; ++j)
                sum += x[j] * h[j];
            output[produced++] = sum;
            m_phase += m_advance;
            m_index += m_phase / m_phases;
            m_phase %= m_phases;
        }

        // Descarta o que nenhuma saída futura usa. Numa redução grande de taxa,
        // o próximo núcleo pode começar depois do fim do que chegou: o resto do
        // salto fica em m_index e é descontado das próximas entradas.
        if (m_index >= m_filled)
        {
            m_index -= m_filled;
            m_filled = 0;
        }
        else if (m_index > 0)
        {
            m_filled -= m_index;
            std::memmove(m_history.data(), m_history.data() + m_index,
                         static_cast<std::size_t>(m_filled) * sizeof(float));
            m_index = 0;
        }
    }
    return produced;
}

void RateAdapter::prepare(double engineRate, double modelRate, int maxBlock)
{
    m_up.prepare(engineRate, modelRate, maxBlock);
    m_maxBlock = maxBlock;
    m_maxModelBlock = m_up.maxOutput(maxBlock);
    m_down.prepare(modelRate, engineRate, m_maxModelBlock);

    // Depois de N amostras do motor, a ida já entregou pelo menos o que
    // corresponde a N - metade do seu núcleo, e a volta, o que corresponde ao
    // que recebeu menos metade do núcleo dela, convertida para a taxa do motor.
    // Esse é o maior atraso de contagem; a fila começa com ele em zeros.
    const double lag = m_up.halfLength() + m_down.halfLength() * engineRate / modelRate;
    m_latency = static_cast<int>(std::ceil(lag)) + 1;

    m_modelBuffer.assign(static_cast<std::size_t>(m_maxModelBlock), 0.0f);
    m_downBuffer.assign(static_cast<std::size_t>(m_down.maxOutput(m_maxModelBlock)), 0.0f);
    m_fifo.assign(static_cast<std::size_t>(m_latency + 2 * maxBlock + 16), 0.0f);
    reset();
}

void RateAdapter::reset()
{
    m_up.reset();
    m_down.reset();
    std::fill(m_fifo.begin(), m_fifo.end(), 0.0f);
    m_read = 0;
    m_size = static_cast<std::size_t>(m_latency);
    m_underruns.store(0, std::memory_order_relaxed);
}

void RateAdapter::push(const float* samples, int count)
{
    const std::size_t capacity = m_fifo.size();
    for (int i = 0; i < count; ++i)
    {
        // A conta do atraso garante espaço. Se faltasse, a amostra mais nova
        // seria descartada em vez de sobrescrever a fila.
        if (m_size == capacity)
            return;
        m_fifo[(m_read + m_size) % capacity] = samples[i];
        ++m_size;
    }
}

void RateAdapter::pop(float* samples, int count)
{
    const std::size_t capacity = m_fifo.size();
    const int available = static_cast<int>(std::min<std::size_t>(m_size, static_cast<std::size_t>(count)));
    for (int i = 0; i < available; ++i)
    {
        samples[i] = m_fifo[m_read];
        m_read = (m_read + 1) % capacity;
    }
    m_size -= static_cast<std::size_t>(available);
    if (available < count)
    {
        std::fill(samples + available, samples + count, 0.0f);
        m_underruns.fetch_add(1, std::memory_order_relaxed);
    }
}
