#include "Phaser.h"

#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;

// Faixa da frequência de corte dos all-pass. O piso vem dos vales medidos
// do Phase 90 (ver o header); o teto é uma estimativa — a ElectroSmash não
// publica o extremo agudo —, escolhida para o segundo vale (2,414·fc)
// chegar perto de 4 kHz, onde a guitarra ainda tem harmônicos audíveis.
constexpr double kLowestHz = 141.0;
constexpr double kHighestHz = 1600.0;

// Voz 1, medida: extremos do corte e curvatura da subida e da descida.
constexpr double kMeasuredLowHz = 696.0;
constexpr double kMeasuredHighHz = 2077.0;
constexpr double kRiseBend = 0.26;
constexpr double kFallBend = 0.445;

// Carga exponencial de 0 a 1.
double charge(double at, double bend)
{
    return (1.0 - std::exp(-bend * at)) / (1.0 - std::exp(-bend));
}

// Coeficiente do all-pass de 1ª ordem pela transformada bilinear — a mesma
// conta do Rotovibe:  y[n] = a·x[n] + x[n-1] - a·y[n-1].
float allPassCoefficient(double frequency, double sampleRate)
{
    const double tangent = std::tan(kPi * frequency / sampleRate);
    return static_cast<float>((tangent - 1.0) / (tangent + 1.0));
}
}

Phaser::Phaser()
{
    m_parameters.emplace_back("rate", "Speed", 0.1f, 8.0f, 0.5f);
    m_parameters.emplace_back("feedback", "Feedback", 0.0f, 0.7f, 0.0f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o modelo de antes
}

void Phaser::setRate(float hertz)
{
    m_parameters[0].setValue(hertz);
}

float Phaser::rate() const
{
    return m_parameters[0].value();
}

void Phaser::setFeedback(float amount)
{
    m_parameters[1].setValue(amount);
}

float Phaser::feedback() const
{
    return m_parameters[1].value();
}

const char* Phaser::name() const
{
    return "Phaser";
}

void Phaser::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    m_smoothedFeedback.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    reset();
}

void Phaser::reset()
{
    m_stages = {};
    m_phase = 0.0;
    m_smoothedFeedback.snapTo(m_parameters[1].value());
}

void Phaser::processMeasured(std::vector<float>& buffer)
{
    const double phaseIncrement = static_cast<double>(m_parameters[0].value()) / m_sampleRate;

    for (float& sample : buffer)
    {
        // A fase 0 fica no meio da subida, como na voz 0.
        const double turn = m_phase < 0.75 ? m_phase + 0.25 : m_phase - 0.75;
        const double sweep = turn < 0.5 ? charge(2.0 * turn, kRiseBend) : 1.0 - charge(2.0 * turn - 1.0, kFallBend);
        const double warped = kPi * (kMeasuredLowHz + (kMeasuredHighHz - kMeasuredLowHz) * sweep) / m_sampleRate;
        const float a = static_cast<float>((warped - 1.0) / (warped + 1.0));
        const float feedback = m_smoothedFeedback.nextValue();

        const auto carry = [a](const Stage& stage) { return stage.previousInput - a * stage.previousOutput; };
        const float c2 = carry(m_stages[1]);
        const float c3 = carry(m_stages[2]);
        const float c4 = carry(m_stages[3]);
        const float y1 = a * sample + carry(m_stages[0]);
        // Entrada do segundo: x2 = y1 + f·y4, com y4 = a³·x2 + a²·c2 + a·c3 + c4.
        const float x2 = (y1 + feedback * (a * (a * c2 + c3) + c4)) / (1.0f - feedback * a * a * a);
        const float y2 = a * x2 + c2;
        const float y3 = a * y2 + c3;
        const float y4 = a * y3 + c4;
        m_stages[0] = {sample, y1};
        m_stages[1] = {x2, y2};
        m_stages[2] = {y2, y3};
        m_stages[3] = {y3, y4};

        sample += y4;

        m_phase += phaseIncrement;
        if (m_phase >= 1.0)
            m_phase -= 1.0;
    }
}

void Phaser::process(std::vector<float>& buffer)
{
    m_smoothedFeedback.setTarget(m_parameters[1].value());
    if (m_parameters[2].value() >= 0.5f)
    {
        processMeasured(buffer);
        return;
    }

    const double phaseIncrement = static_cast<double>(m_parameters[0].value()) / m_sampleRate;

    for (float& sample : buffer)
    {
        // Triângulo de 0 a 1 começando no meio, subindo, como o seno antigo.
        const double ramp = m_phase < 0.25 ? 0.5 + 2.0 * m_phase
                          : m_phase < 0.75 ? 1.5 - 2.0 * m_phase
                                           : 2.0 * m_phase - 1.5;
        const double cutoff = kLowestHz + (kHighestHz - kLowestHz) * ramp;
        const float a = allPassCoefficient(cutoff, m_sampleRate);
        const float feedback = m_smoothedFeedback.nextValue();

        // Cada all-pass: y = a·x + c, com c = x[n-1] - a·y[n-1].
        const auto carry = [a](const Stage& stage) { return stage.previousInput - a * stage.previousOutput; };
        const auto advance = [](Stage& stage, float input, float output) {
            stage.previousInput = input;
            stage.previousOutput = output;
        };
        const float y1 = a * sample + carry(m_stages[0]);
        const float c2 = carry(m_stages[1]);
        const float c3 = carry(m_stages[2]);
        const float c4 = carry(m_stages[3]);
        // y2 = a·y1 + c2 - f·y4 e y4 = a²·y2 + a·c3 + c4.
        const float y2 = (a * y1 + c2 - feedback * (a * c3 + c4)) / (1.0f + feedback * a * a);
        const float y3 = a * y2 + c3;
        const float y4 = a * y3 + c4;
        // A entrada do segundo all-pass é y1; o termo realimentado entra
        // na soma do amplificador, depois do filtro.
        advance(m_stages[0], sample, y1);
        advance(m_stages[1], y1, y2 + feedback * y4);
        advance(m_stages[2], y2, y3);
        advance(m_stages[3], y3, y4);

        sample = 0.5f * (sample + y4);

        m_phase += phaseIncrement;
        if (m_phase >= 1.0)
            m_phase -= 1.0;
    }
}
