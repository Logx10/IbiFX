#include "FrequencyShifter.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
// A diferença de 90° vale desta frequência até a mesma distância de Nyquist.
constexpr double kQuadratureLowHz = 20.0;
// Nível, relativo à entrada, em que a cauda da rede é dada por encerrada (−80 dB).
constexpr double kTailFloor = 1.0e-4;

enum Param : std::size_t { Frequency, Mode, Feedback, Mix, Voice };
enum ModeChoice : int { Up, Down, Both, Stereo };

// Média aritmético-geométrica de a e b (positivos).
double agm(double a, double b)
{
    for (int i = 0; i < 64; ++i)
    {
        const double m = 0.5 * (a + b), g = std::sqrt(a * b);
        a = m;
        b = g;
        if (std::abs(a - b) <= 1.0e-15 * a) break;
    }
    return a;
}

double flush(double x)
{
    return std::abs(x) > 1.0e-30 && std::isfinite(x) ? x : 0.0;
}

// Peso da quadratura: +1 banda de cima, −1 de baixo, 0 as duas a meio nível.
// A saída é linear nele, então uma rampa entre modos é um crossfade.
float sideband(int mode, int channel, bool stereo)
{
    switch (mode)
    {
    case Down: return -1.0f;
    case Both: return 0.0f;
    case Stereo: return stereo ? (channel == 0 ? -1.0f : 1.0f) : 0.0f;
    default: return 1.0f;
    }
}
}

double FrequencyShifter::Section::tick(double a, double x)
{
    // y[n] = a·(x[n] + y[n−2]) − x[n−2], ou seja (a − z⁻²)/(1 − a·z⁻²).
    const double y = flush(a * (x + y2) - x2);
    x2 = x1;
    x1 = x;
    y2 = y1;
    y1 = y;
    return y;
}

FrequencyShifter::FrequencyShifter()
{
    m_parameters.emplace_back("frequency", "Frequency", 0.01f, 5000.0f, 100.0f);
    // mode: 0 Up, 1 Down, 2 Up & Down, 3 Stereo.
    m_parameters.emplace_back("mode", "Mode", 0.0f, 3.0f, 0.0f);
    m_parameters.emplace_back("feedback", "Feedback", 0.0f, 0.7f, 0.0f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o Mix linear
    design();
    reset();
}

const char* FrequencyShifter::name() const
{
    return "FrequencyShifter";
}

bool FrequencyShifter::designQuadrature(double sampleRate, std::array<double, 2 * kSections>& coefficients)
{
    // Faixa de transição do meia-banda, em fração do sample rate, centrada em sr/4.
    const double tb = 2.0 * kQuadratureLowHz / sampleRate;
    if (!std::isfinite(tb) || tb <= 0.0 || tb >= 0.25) return false;
    const double t = std::tan((1.0 - 2.0 * tb) * kPi / 4.0);
    const double k = t * t;
    const double kc = std::sqrt((1.0 - k) * (1.0 + k));
    // Nomo q = exp(−π K(k')/K(k)), com K pela média aritmético-geométrica.
    const double q = std::exp(-kPi * agm(1.0, kc) / agm(1.0, k));
    const double order = static_cast<double>(4 * kSections + 1);
    for (std::size_t idx = 0; idx < coefficients.size(); ++idx)
    {
        const double i = static_cast<double>(idx + 1);
        double num = 0.0;
        for (int m = 0; m < 64; ++m)
        {
            const double sign = m % 2 == 0 ? 1.0 : -1.0;
            const double term = sign * std::pow(q, m * (m + 1)) * std::sin((2 * m + 1) * i * kPi / order);
            num += term;
            if (std::abs(term) < 1.0e-30) break;
        }
        double den = 0.5;
        for (int m = 1; m < 64; ++m)
        {
            const double sign = m % 2 == 0 ? 1.0 : -1.0;
            const double term = sign * std::pow(q, m * m) * std::cos(2.0 * m * i * kPi / order);
            den += term;
            if (std::abs(term) < 1.0e-30) break;
        }
        const double w = std::pow(q, 0.25) * num / den;
        const double w2 = w * w;
        const double x = std::sqrt(std::max(0.0, (1.0 - w2 * k) * (1.0 - w2 / k))) / (1.0 + w2);
        coefficients[idx] = (1.0 - x) / (1.0 + x);
    }
    return std::all_of(coefficients.begin(), coefficients.end(),
                       [](double a) { return std::isfinite(a) && a >= 0.0 && a < 1.0; });
}

void FrequencyShifter::design()
{
    // Uma taxa estranha cai na rede de 48 kHz, e no pior caso em atrasos puros.
    std::array<double, 2 * kSections> coefficients{};
    if (!designQuadrature(m_sampleRate, coefficients) && !designQuadrature(48000.0, coefficients))
        coefficients.fill(0.0);
    for (std::size_t i = 0; i < coefficients.size(); ++i)
        (i % 2 == 0 ? m_inPhaseCoefs : m_quadratureCoefs)[i / 2] = coefficients[i];
}

double FrequencyShifter::tailSilenceSeconds() const
{
    // O polo mais lento (a mais perto de 1) cai a cada duas amostras; o
    // feedback faz o sinal passar pela rede de novo.
    double slowest = 0.0;
    for (double a : m_inPhaseCoefs) slowest = std::max(slowest, a);
    for (double a : m_quadratureCoefs) slowest = std::max(slowest, a);
    const double ring = slowest > 0.0 && slowest < 1.0 ? 2.0 * std::log(kTailFloor) / std::log(slowest) : 0.0;
    const double fb = std::clamp<double>(m_parameters[Feedback].value(), 0.0, 0.99);
    const double samples = std::ceil(ring / (1.0 - fb));
    return std::isfinite(samples) && samples > 0.0 ? samples / m_sampleRate : 0.0;
}

void FrequencyShifter::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = std::isfinite(sampleRate) && sampleRate >= 1000.0 ? sampleRate : 48000.0;
    design();
    m_frequency.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Frequency].value());
    m_feedback.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Feedback].value());
    m_mix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[Mix].value());
    for (SmoothedValue& side : m_side) side.prepare(m_sampleRate, kDefaultRampSeconds, 1.0f);
    m_equalPower = m_parameters[Voice].value() >= 0.5f;
    reset();
}

void FrequencyShifter::reset()
{
    m_channels.fill(Channel{});
    m_phase = 0.0;
    m_appliedMix = -1.0f;
    m_frequency.snapTo(m_parameters[Frequency].value());
    m_feedback.snapTo(m_parameters[Feedback].value());
    m_mix.snapTo(m_parameters[Mix].value());
    const int mode = static_cast<int>(std::clamp<long>(std::lround(m_parameters[Mode].value()), 0, 3));
    // Assume o par L/R; a primeira chamada mono leva o canal 0 em rampa.
    m_side[0].snapTo(sideband(mode, 0, true));
    m_side[1].snapTo(sideband(mode, 1, true));
}

void FrequencyShifter::run(float* left, float* right, std::size_t frames)
{
    const int mode = static_cast<int>(std::clamp<long>(std::lround(m_parameters[Mode].value()), 0, 3));
    const bool stereo = right != nullptr;
    m_frequency.setTarget(m_parameters[Frequency].value());
    m_feedback.setTarget(m_parameters[Feedback].value());
    m_mix.setTarget(m_parameters[Mix].value());
    m_side[0].setTarget(sideband(mode, 0, stereo));
    m_side[1].setTarget(sideband(mode, 1, stereo));
    float* io[2] = {left, right};
    const int channels = stereo ? 2 : 1;

    for (std::size_t n = 0; n < frames; ++n)
    {
        const double angle = kTwoPi * m_phase;
        const double sine = std::sin(angle), cosine = std::cos(angle);
        m_phase += m_frequency.nextValue() / m_sampleRate;
        m_phase -= std::floor(m_phase);
        const double fb = m_feedback.nextValue();
        const float mix = m_mix.nextValue();
        if (mix != m_appliedMix)
        {
            m_appliedMix = mix;
            const double turn = 0.25 * kTwoPi * mix;
            m_dryGain = !m_equalPower ? 1.0f - mix : mix >= 1.0f ? 0.0f : static_cast<float>(std::cos(turn));
            m_wetGain = m_equalPower ? static_cast<float>(std::sin(turn)) : mix;
        }
        for (int c = 0; c < channels; ++c)
        {
            Channel& state = m_channels[static_cast<std::size_t>(c)];
            float& sample = io[c][n];
            const float dry = std::isfinite(sample) ? sample : 0.0f;
            const double input = dry + fb * state.last;
            double i = input;
            for (std::size_t s = 0; s < kSections; ++s) i = state.inPhase[s].tick(m_inPhaseCoefs[s], i);
            double q = state.delayed;
            for (std::size_t s = 0; s < kSections; ++s) q = state.quadrature[s].tick(m_quadratureCoefs[s], q);
            state.delayed = input;
            const double side = m_side[static_cast<std::size_t>(c)].nextValue();
            state.last = flush(i * cosine - side * q * sine);
            sample = dry * m_dryGain + static_cast<float>(state.last) * m_wetGain;
        }
    }
}

void FrequencyShifter::process(std::vector<float>& buffer)
{
    run(buffer.data(), nullptr, buffer.size());
}

void FrequencyShifter::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    run(left.data(), right.data(), std::min(left.size(), right.size()));
}
