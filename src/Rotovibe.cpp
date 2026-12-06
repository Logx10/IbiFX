#include "Rotovibe.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kPi = 3.141592653589793;
constexpr double kTwoPi = 2.0 * kPi;
// Prancha do calcanhar à ponta; o original vai de 0 (chave de cancelamento)
// a 7,6 Hz.
constexpr double kMinRate = 0.3;
constexpr double kMaxRate = 7.6;
constexpr int kControlInterval = 16;

// Valores medidos em um Uni-Vibe original (DAFx 2019, tabela 1).
constexpr std::array<double, 4> kPhaseCap{15e-9, 220e-9, 470e-12, 4.7e-9};
constexpr std::array<double, 4> kAlpha{1.01, 0.98, 0.97, 0.95};
constexpr std::array<double, 4> kBeta{1.11, 1.09, 1.10, 1.09};
constexpr std::array<double, 4> kLdrMin{12.7e3, 6.86e3, 7.69e3, 6.22e3};
constexpr std::array<double, 4> kLdrMax{2.79e6, 2.59e6, 3.32e6, 4.16e6};
// Resistor em série com o LDR e capacitor de bloqueio. O bloqueio foi
// estimado em 1 µF a partir da resposta do primeiro estágio no artigo.
constexpr double kSeriesResistor = 4700.0;
constexpr double kBlockCap = 1e-6;
// A lâmpada com os LDRs acende mais rápido do que apaga. As constantes
// aproximam essa assimetria; o artigo mediu as curvas em tabelas.
constexpr double kLightRise = 0.010;
constexpr double kLightFall = 0.050;

}

double Rotovibe::rateForPosition(float position)
{
    return kMinRate * std::pow(kMaxRate / kMinRate, static_cast<double>(std::clamp(position, 0.0f, 1.0f)));
}

Rotovibe::Rotovibe()
{
    m_parameters.emplace_back("position", "Treadle", 0.0f, 1.0f, 0.35f);
    m_parameters.emplace_back("intensity", "Intensity", 0.0f, 1.0f, 0.7f);
    m_parameters.emplace_back("mode", "Mode", 0.0f, 1.0f, 0.0f);
}

const char* Rotovibe::name() const
{
    return "Rotovibe";
}

void Rotovibe::targetCoefficients(double light, std::array<std::array<float, 3>, 4>& out) const
{
    const double limit = 0.45 * kPi; // ω0·T/2 abaixo de 0,45·π, perto de Nyquist
    for (std::size_t i = 0; i < 4; ++i)
    {
        // O LDR cai em escala logarítmica do escuro ao aceso.
        const double ldr = kLdrMax[i] * std::pow(kLdrMin[i] / kLdrMax[i], light);
        const double resistance = ldr + kSeriesResistor;
        const double cp = kPhaseCap[i];
        const double omega = (kBlockCap + cp) / (resistance * cp * kBlockCap);
        const double t = std::tan(std::min(omega / (2.0 * m_sampleRate), limit));
        const double kc = cp / (cp + kBlockCap);
        const double ke = kBlockCap / (cp + kBlockCap);
        // H = α·κe·ω0/(ω0+s) − β·(κc·ω0 + s)/(ω0+s), pela bilinear com
        // pré-distorção em ω0.
        const double a0 = t + 1.0;
        out[i][0] = static_cast<float>((kAlpha[i] * ke * t - kBeta[i] * (kc * t + 1.0)) / a0);
        out[i][1] = static_cast<float>((kAlpha[i] * ke * t - kBeta[i] * (kc * t - 1.0)) / a0);
        out[i][2] = static_cast<float>((t - 1.0) / a0);
    }
}

void Rotovibe::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    m_rate.prepare(m_sampleRate, kDefaultRampSeconds, static_cast<float>(rateForPosition(m_parameters[0].value())));
    m_intensity.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_wetMix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value() >= 0.5f ? 1.0f : 0.5f);
    reset();
}

void Rotovibe::reset()
{
    m_phase = 0.0;
    m_samplesUntilUpdate = 0;
    m_rate.snapTo(static_cast<float>(rateForPosition(m_parameters[0].value())));
    m_intensity.snapTo(m_parameters[1].value());
    m_wetMix.snapTo(m_parameters[2].value() >= 0.5f ? 1.0f : 0.5f);
    // A lâmpada começa no brilho do LFO na fase inicial.
    m_light = 0.5 * m_intensity.current();
    std::array<std::array<float, 3>, 4> target{};
    targetCoefficients(m_light, target);
    for (std::size_t i = 0; i < 4; ++i)
        m_stages[i] = {0.0f, 0.0f, target[i][0], target[i][1], target[i][2], 0.0f, 0.0f, 0.0f};
}

void Rotovibe::process(std::vector<float>& buffer)
{
    m_rate.setTarget(static_cast<float>(rateForPosition(m_parameters[0].value())));
    m_intensity.setTarget(m_parameters[1].value());
    m_wetMix.setTarget(m_parameters[2].value() >= 0.5f ? 1.0f : 0.5f);

    const double rise = 1.0 - std::exp(-1.0 / (kLightRise * m_sampleRate));
    const double fall = 1.0 - std::exp(-1.0 / (kLightFall * m_sampleRate));

    for (float& sample : buffer)
    {
        const double rate = m_rate.nextValue();
        const double intensity = m_intensity.nextValue();

        // A lâmpada segue o LFO senoidal escalado por Intensity.
        const double drive = intensity * (0.5 + 0.5 * std::sin(kTwoPi * m_phase));
        m_light += (drive > m_light ? rise : fall) * (drive - m_light);

        if (m_samplesUntilUpdate == 0)
        {
            // Novos alvos a cada 16 amostras, percorridos em linha reta para
            // evitar tan() por amostra e degraus nos filtros.
            std::array<std::array<float, 3>, 4> target{};
            targetCoefficients(m_light, target);
            for (std::size_t i = 0; i < 4; ++i)
            {
                Stage& stage = m_stages[i];
                stage.stepB0 = (target[i][0] - stage.b0) / kControlInterval;
                stage.stepB1 = (target[i][1] - stage.b1) / kControlInterval;
                stage.stepA1 = (target[i][2] - stage.a1) / kControlInterval;
            }
            m_samplesUntilUpdate = kControlInterval;
        }

        float wet = sample;
        for (Stage& stage : m_stages)
        {
            stage.b0 += stage.stepB0;
            stage.b1 += stage.stepB1;
            stage.a1 += stage.stepA1;
            const float output = stage.b0 * wet + stage.b1 * stage.previousInput - stage.a1 * stage.previousOutput;
            stage.previousInput = wet;
            stage.previousOutput = output;
            wet = output;
        }

        const float mix = m_wetMix.nextValue();
        sample = sample * (1.0f - mix) + wet * mix;

        --m_samplesUntilUpdate;
        m_phase += rate / m_sampleRate;
        if (m_phase >= 1.0)
            m_phase -= 1.0;
    }
}
