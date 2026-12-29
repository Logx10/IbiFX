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

// Voz 1, medida em um CE-1: triângulo no próprio atraso, que para no limite
// do chip antes de virar. O corte está um pouco acima do medido porque a
// interpolação já tira parte do agudo.
constexpr double kEnsembleCenter = 1.90e-3;
constexpr double kEnsembleSwing = 0.90e-3;
constexpr double kEnsembleShortest = 1.27e-3;
constexpr double kEnsembleTrebleHz = 15000.0;

// Voz 2, medida em um chorus de rack.
constexpr double kRackCenter = 12.0e-3;
constexpr double kRackSwing = 4.0e-3;

// Voz 3: peças do esquema do CE-2. Três resistores de 10k em cada passa-baixa,
// e os passa-altas de C5/R8, antes do BBD, e C10/R15, depois.
constexpr double kPi = 3.141592653589793;
constexpr double kFilterR = 10.0e3;
constexpr double kFilterC1 = 3.3e-9;
constexpr double kFilterC2 = 8.2e-9; // na realimentação
constexpr double kFilterC3 = 470.0e-12;
constexpr double kFilterMatchHz = 6600.0;
constexpr std::array<double, 2> kBassCutHz{48.2, 14.6};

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

void Chorus::BbdLowPass::prepare(double sampleRate)
{
    // H(s) = 1 / (1 + d1·s + d2·s² + d3·s³), com s = k·(1 − z⁻¹)/(1 + z⁻¹) e
    // k ajustado para o corte cair no lugar em qualquer taxa.
    const double omega = 2.0 * kPi * kFilterMatchHz;
    const double k = omega / std::tan(0.5 * omega / sampleRate);
    const double d1 = k * kFilterR * (kFilterC1 + 3.0 * kFilterC3);
    const double d2 = k * k * 2.0 * kFilterR * kFilterR * kFilterC3 * (kFilterC1 + kFilterC2);
    const double d3 = k * k * k * kFilterR * kFilterR * kFilterR * kFilterC1 * kFilterC2 * kFilterC3;
    const double scale = 1.0 / (1.0 + d1 + d2 + d3);
    b0 = scale;
    a1 = scale * (3.0 + d1 - d2 - 3.0 * d3);
    a2 = scale * (3.0 - d1 - d2 + 3.0 * d3);
    a3 = scale * (1.0 - d1 + d2 - d3);
}

double Chorus::BbdLowPass::process(double input)
{
    // Forma direta II transposta; o numerador é b0·(1 + z⁻¹)³.
    const double feed = b0 * input;
    const double output = feed + state[0];
    state[0] = 3.0 * feed - a1 * output + state[1];
    state[1] = 3.0 * feed - a2 * output + state[2];
    state[2] = feed - a3 * output;
    return output;
}

void Chorus::clearFilters()
{
    m_wetState = 0.0f;
    m_antiAlias.state = {};
    m_reconstruction.state = {};
    m_bassState = {};
}

Chorus::Chorus()
{
    m_parameters.emplace_back("rate", "Rate", 0.1f, 5.0f, 0.8f);
    m_parameters.emplace_back("depth", "Depth", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 3.0f, 0.0f);  // ausente em presets antigos: o CE-2
}

const char* Chorus::name() const
{
    return "Chorus";
}

void Chorus::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    m_shortSize = static_cast<std::size_t>(std::ceil(kLongestDelay * m_sampleRate)) + kInterpolationMargin;
    m_circular.assign(static_cast<std::size_t>(std::ceil((kRackCenter + kRackSwing) * m_sampleRate))
                          + kInterpolationMargin, 0.0f);
    m_writePosition = 0;
    m_phase = m_startPhase;
    clearFilters();
    m_antiAlias.prepare(m_sampleRate);
    m_reconstruction.prepare(m_sampleRate);
    for (std::size_t i = 0; i < kBassCutHz.size(); ++i)
        m_bassCoefficient[i] = 1.0 - std::exp(-2.0 * kPi * kBassCutHz[i] / m_sampleRate);
    m_wetCoefficient = static_cast<float>(1.0 - std::exp(-6.283185307179586 * kEnsembleTrebleHz / m_sampleRate));

    m_smoothedDepth.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_smoothedMix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());
}

void Chorus::reset()
{
    std::fill(m_circular.begin(), m_circular.end(), 0.0f);
    m_writePosition = 0;
    m_phase = m_startPhase;
    clearFilters();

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
    const int voice = static_cast<int>(std::lround(m_parameters[3].value()));
    const bool ensemble = voice == 1;
    const bool rack = voice == 2;
    const bool filtered = voice == 3;
    const std::size_t size = rack ? m_circular.size() : m_shortSize;
    if (m_writePosition >= size)
        m_writePosition = 0;

    for (float& sample : buffer)
    {
        const float depthAmount = m_smoothedDepth.nextValue();
        const float mixAmount = m_smoothedMix.nextValue();

        // Escreve ANTES de ler: o atraso mínimo (5 ms) é muito maior que as
        // duas amostras à frente que a interpolação lê, então a leitura
        // nunca alcança a posição recém-escrita.
        m_circular[m_writePosition] = filtered ? static_cast<float>(m_antiAlias.process(sample)) : sample;

        const double sweep = static_cast<double>(depthAmount) * triangle(m_phase);
        const double delaySamples = m_sampleRate
            * (rack       ? kRackCenter + kRackSwing * sweep
               : ensemble ? std::max(kEnsembleShortest, kEnsembleCenter + kEnsembleSwing * sweep)
                          : kBbdStages / (2.0 * kCenterClock * (1.0 + kClockSwing * sweep)));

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

        float wet = hermite(ym1, y0, y1, y2, fraction);
        float level = 1.0f;
        if (ensemble)
        {
            m_wetState += m_wetCoefficient * (wet - m_wetState);
            wet = m_wetState;
        }
        else if (filtered)
        {
            double copy = m_reconstruction.process(wet);
            for (std::size_t i = 0; i < m_bassState.size(); ++i)
            {
                m_bassState[i] += m_bassCoefficient[i] * (copy - m_bassState[i]);
                copy -= m_bassState[i];
            }
            wet = static_cast<float>(copy);
        }
        // 1 nas pontas do Mix, 1,5 no meio.
        if (ensemble || filtered)
            level += 2.0f * mixAmount * (1.0f - mixAmount);

        sample = level * (sample * (1.0f - mixAmount) + wet * mixAmount);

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

void Chorus::setVoice(int voice)
{
    m_parameters[3].setValue(static_cast<float>(voice));
}

void Chorus::setStartPhase(double cycles)
{
    m_startPhase = cycles - std::floor(cycles);
}
