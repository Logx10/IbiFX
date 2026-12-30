#include "PickupSimulator.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace
{
constexpr double kPi = 3.14159265358979323846;
// Medianas dos ajustes das curvas -LD.csv do pickupAnalyseR-data (200 kOhm,
// 470 pF). Reproduziveis com tools/fit_pickup_profiles.py. Nao incluem a
// captacao espacial da corda nem a carga exata da guitarra do usuario.
constexpr double kSingleHz = 2850.0;
constexpr double kSingleQ = 1.14;
constexpr double kHumbuckerHz = 1900.0;
constexpr double kHumbuckerQ = 1.11;
// Diferenca de nivel aproximada: as curvas de resposta eletrica medidas nao
// calibram a sensibilidade magnetica absoluta entre captadores distintos.
constexpr double kLevelDifferenceDb = 5.0;
// Efeito medio, nas seis cordas, da posicao e das duas bobinas. Ajuste de
// tools/fit_pickup_position.py, com 0,4 a 0,5 dB de erro.
struct Section { double hz, q, db; };
constexpr Section kBridgePeak{3470.0, 1.0, -5.8};
constexpr Section kBridgeShelf{7500.0, 1.0, -12.0};
constexpr Section kNeckShelf{5880.0, 0.5, -10.4};
constexpr double kToneHz = 2000.0;

double decibels(double db) { return std::pow(10.0, db / 20.0); }
}

float PickupSimulator::Biquad::process(float sample)
{
    const double output = b0 * sample + z1;
    z1 = b1 * sample - a1 * output + z2;
    z2 = b2 * sample - a2 * output;
    return static_cast<float>(output);
}

void PickupSimulator::Biquad::reset()
{
    z1 = z2 = 0.0;
}

PickupSimulator::Biquad PickupSimulator::makeConversion(double sampleRate,
                                                        double sourceHz, double sourceQ,
                                                        double targetHz, double targetQ,
                                                        double levelDb)
{
    // A resposta eletrica de cada captador e aproximada por um passa-baixas
    // ressonante de segunda ordem. A conversao aplica H_alvo / H_origem:
    // zeros retiram a ressonancia da origem; polos inserem a do destino.
    // Prewarp preserva a frequencia das duas ressonancias na transformacao
    // bilinear para qualquer taxa de amostragem suportada.
    const double source = 2.0 * sampleRate * std::tan(kPi * sourceHz / sampleRate);
    const double target = 2.0 * sampleRate * std::tan(kPi * targetHz / sampleRate);
    const double k = 2.0 * sampleRate;
    const double gain = std::pow(10.0, levelDb / 20.0);
    const double ratio = gain * target * target / (source * source);

    const double a0 = k * k + target / targetQ * k + target * target;
    Biquad filter;
    filter.b0 = ratio * (k * k + source / sourceQ * k + source * source) / a0;
    filter.b1 = ratio * (-2.0 * k * k + 2.0 * source * source) / a0;
    filter.b2 = ratio * (k * k - source / sourceQ * k + source * source) / a0;
    filter.a1 = (-2.0 * k * k + 2.0 * target * target) / a0;
    filter.a2 = (k * k - target / targetQ * k + target * target) / a0;
    return filter;
}

// Secoes RBJ. A frequencia fica abaixo de Nyquist nas taxas baixas.
PickupSimulator::Biquad PickupSimulator::makePeak(double sampleRate, double hz, double q, double db)
{
    const double a = std::pow(10.0, db / 40.0);
    const double w = 2.0 * kPi * std::min(hz, sampleRate * 0.45) / sampleRate;
    const double alpha = std::sin(w) / (2.0 * q), c = std::cos(w), a0 = 1.0 + alpha / a;
    Biquad filter;
    filter.b0 = (1.0 + alpha * a) / a0;
    filter.b1 = filter.a1 = -2.0 * c / a0;
    filter.b2 = (1.0 - alpha * a) / a0;
    filter.a2 = (1.0 - alpha / a) / a0;
    return filter;
}

PickupSimulator::Biquad PickupSimulator::makeHighShelf(double sampleRate, double hz, double q, double db)
{
    const double a = std::pow(10.0, db / 40.0);
    const double w = 2.0 * kPi * std::min(hz, sampleRate * 0.45) / sampleRate;
    const double r = 2.0 * std::sqrt(a) * std::sin(w) / (2.0 * q), c = std::cos(w);
    const double a0 = (a + 1.0) - (a - 1.0) * c + r;
    Biquad filter;
    filter.b0 = a * ((a + 1.0) + (a - 1.0) * c + r) / a0;
    filter.b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * c) / a0;
    filter.b2 = a * ((a + 1.0) + (a - 1.0) * c - r) / a0;
    filter.a1 = 2.0 * ((a - 1.0) - (a + 1.0) * c) / a0;
    filter.a2 = ((a + 1.0) - (a - 1.0) * c - r) / a0;
    return filter;
}

void PickupSimulator::prepare(double sampleRate)
{
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    m_singleToHumbucker = makeConversion(rate, kSingleHz, kSingleQ,
                                         kHumbuckerHz, kHumbuckerQ, kLevelDifferenceDb);
    m_humbuckerToSingle = makeConversion(rate, kHumbuckerHz, kHumbuckerQ,
                                         kSingleHz, kSingleQ, -kLevelDifferenceDb);
    m_bridgePeak = makePeak(rate, kBridgePeak.hz, kBridgePeak.q, kBridgePeak.db);
    m_bridgeShelf = makeHighShelf(rate, kBridgeShelf.hz, kBridgeShelf.q, kBridgeShelf.db);
    m_neckShelf = makeHighShelf(rate, kNeckShelf.hz, kNeckShelf.q, kNeckShelf.db);
    m_activeMode = m_mode.load(std::memory_order_relaxed);
    m_weights.fill(0.0);
    m_weights[static_cast<std::size_t>(m_activeMode)] = 1.0;
    m_tone = decibels(m_toneDb.load(std::memory_order_relaxed));
    m_level = decibels(m_levelDb.load(std::memory_order_relaxed));
    m_low = 0.0;
    m_lowCoefficient = 1.0 - std::exp(-2.0 * kPi * kToneHz / rate);
    m_transition = 1.0 / std::max(1.0, rate * 0.01);
}

void PickupSimulator::setMode(Mode mode)
{
    m_mode.store(mode, std::memory_order_relaxed);
}

PickupSimulator::Mode PickupSimulator::mode() const
{
    return m_mode.load(std::memory_order_relaxed);
}

void PickupSimulator::setTrim(double toneDb, double levelDb)
{
    m_toneDb.store(std::clamp(toneDb, -kTrimDb, kTrimDb), std::memory_order_relaxed);
    m_levelDb.store(std::clamp(levelDb, -kTrimDb, kTrimDb), std::memory_order_relaxed);
}

double PickupSimulator::toneDb() const { return m_toneDb.load(std::memory_order_relaxed); }
double PickupSimulator::levelDb() const { return m_levelDb.load(std::memory_order_relaxed); }

void PickupSimulator::process(std::vector<float>& buffer)
{
    const Mode target = m_mode.load(std::memory_order_relaxed);
    const auto selected = static_cast<std::size_t>(target);
    const double tone = decibels(m_toneDb.load(std::memory_order_relaxed));
    const double level = decibels(m_levelDb.load(std::memory_order_relaxed));

    // Os filtros acompanham continuamente a entrada, mesmo em Original.
    // Ao mudar de modo, o estado ja corresponde ao sinal recente. O peso
    // muda em 10 ms sem alocacao nem operacao na thread de controle.
    for (float& sample : buffer)
    {
        const float original = sample;
        const float humbucker = m_singleToHumbucker.process(original);
        const float single = m_humbuckerToSingle.process(original);
        const float bridge = m_bridgeShelf.process(m_bridgePeak.process(humbucker));
        const float neck = m_neckShelf.process(humbucker);

        if (target != m_activeMode || m_weights[selected] < 1.0)
        {
            for (std::size_t i = 0; i < m_weights.size(); ++i)
            {
                const double destination = i == selected ? 1.0 : 0.0;
                const double remaining = destination - m_weights[i];
                m_weights[i] += std::clamp(remaining, -m_transition, m_transition);
            }
        }

        const double converted = m_weights[1] * humbucker + m_weights[2] * single
                               + m_weights[3] * bridge + m_weights[4] * neck;
        // Brilho: so a parte aguda muda de ganho. Com os dois ajustes em zero
        // a conta devolve o proprio sinal convertido.
        m_low += m_lowCoefficient * (converted - m_low);
        m_tone += std::clamp(tone - m_tone, -m_transition, m_transition);
        m_level += std::clamp(level - m_level, -m_transition, m_transition);
        const double trimmed = m_level * (converted + (m_tone - 1.0) * (converted - m_low));

        sample = static_cast<float>(m_weights[0] * original + trimmed);
    }

    m_activeMode = target;
}
