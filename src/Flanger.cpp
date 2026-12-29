#include "Flanger.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Interpolation.h"

namespace
{
// Atraso mínimo e máximo, em segundos — os medidos no Electric Mistress
// (ver o header).
constexpr double kMinDelay = 0.0008;
constexpr double kMaxDelay = 0.006;

// Voz 1, medida.
constexpr double kMeasuredMinDelay = 0.000547;
constexpr double kMeasuredDelaySpan = 0.005164;
constexpr double kColorReturn = 0.88;  // Color no máximo, 0,9, devolve 0,79
constexpr double kLineLimit = 0.213;
constexpr double kLineSlope = 0.36;

double saturateLine(double x)
{
    const double size = std::fabs(x);
    return size <= kLineLimit ? x : std::copysign(kLineLimit + kLineSlope * (size - kLineLimit), x);
}

// Vizinhas que a interpolação de Hermite lê além da amostra de base.
constexpr std::size_t kInterpolationMargin = 4;

// LFO triangular de 0 a 1: sobe em linha reta na primeira metade do ciclo,
// desce na segunda. O Electric Mistress usa triângulo, não seno — o pente
// passa o mesmo tempo em cada atraso, sem "parar" nas pontas.
double triangle(double phase)
{
    return phase < 0.5 ? 2.0 * phase : 2.0 - 2.0 * phase;
}
}

Flanger::Flanger()
{
    m_parameters.emplace_back("rate", "Rate", 0.07f, 10.0f, 0.3f);
    m_parameters.emplace_back("range", "Range", 0.0f, 1.0f, 0.7f);
    m_parameters.emplace_back("color", "Color", 0.0f, 0.9f, 0.5f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o modelo de antes
}

void Flanger::setRate(float hertz)
{
    m_parameters[0].setValue(hertz);
}

float Flanger::rate() const
{
    return m_parameters[0].value();
}

void Flanger::setRange(float amount)
{
    m_parameters[1].setValue(amount);
}

float Flanger::range() const
{
    return m_parameters[1].value();
}

void Flanger::setColor(float amount)
{
    m_parameters[2].setValue(amount);
}

float Flanger::color() const
{
    return m_parameters[2].value();
}

const char* Flanger::name() const
{
    return "Flanger";
}

void Flanger::Corner::set(double gain, double zeroHz, double poleHz, double sampleRate)
{
    const double zero = std::numbers::pi * zeroHz / sampleRate;
    const double pole = std::numbers::pi * poleHz / sampleRate;
    b0 = gain * (1.0 + zero) / (1.0 + pole);
    b1 = gain * (zero - 1.0) / (1.0 + pole);
    a1 = (pole - 1.0) / (1.0 + pole);
    z = 0.0;
}

double Flanger::Corner::process(double x)
{
    const double y = b0 * x + z;
    z = b1 * x - a1 * y;
    return y;
}

float Flanger::LowPass::process(float x)
{
    const double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return static_cast<float>(y);
}

void Flanger::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    // Bilinear com pré-distorção no corte (Q = 1/sqrt(2)).
    const double k = std::tan(std::numbers::pi * std::min(kBbdFilterHz, 0.45 * m_sampleRate) / m_sampleRate);
    const double norm = 1.0 / (1.0 + std::numbers::sqrt2 * k + k * k);
    for (LowPass* filter : {&m_antiAlias, &m_reconstruction})
    {
        filter->b0 = k * k * norm;
        filter->b1 = 2.0 * filter->b0;
        filter->b2 = filter->b0;
        filter->a1 = 2.0 * (k * k - 1.0) * norm;
        filter->a2 = (1.0 - std::numbers::sqrt2 * k + k * k) * norm;
    }
    // Atraso de grupo em DC de cada Butterworth digital: com a bilinear,
    // s = (1/k)(1 - z^-1)/(1 + z^-1), vale sqrt(2) / (2 fs k).
    m_filterDelay = 2.0 * std::numbers::sqrt2 / (2.0 * m_sampleRate * k);

    m_input[0].set(0.6816, 0.0, 17.5, m_sampleRate);
    m_input[1].set(1.0, 0.0, 38.5, m_sampleRate);
    m_input[2].set(1.0, 8550.0, 9422.0, m_sampleRate);
    m_copyTone.set(1.097, 466.0, 867.5, m_sampleRate);
    m_return[0].set(1.0, 0.0, 45.7, m_sampleRate);
    m_return[1].set(1.0, 130.9, 322.5, m_sampleRate);
    m_return[2].set(1.0, 5547.0, 6204.0, m_sampleRate);
    // Ganho 1 no grave; a volta desfaz a ida.
    m_emphasis.set(11466.0 / 1321.0, 1321.0, 11466.0, m_sampleRate);
    m_deemphasis.set(1321.0 / 11466.0, 11466.0, 1321.0, m_sampleRate);

    const std::size_t samples = static_cast<std::size_t>(std::ceil(kMaxDelay * m_sampleRate)) + kInterpolationMargin;
    m_circular.assign(samples, 0.0f);

    m_smoothedRange.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_smoothedColor.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());
    reset();
}

void Flanger::reset()
{
    std::fill(m_circular.begin(), m_circular.end(), 0.0f);
    m_writePosition = 0;
    m_phase = 0.0;
    m_antiAlias.z1 = m_antiAlias.z2 = 0.0;
    m_reconstruction.z1 = m_reconstruction.z2 = 0.0;
    for (Corner* corner : {&m_input[0], &m_input[1], &m_input[2], &m_copyTone, &m_return[0], &m_return[1],
                           &m_return[2], &m_emphasis, &m_deemphasis})
        corner->z = 0.0;
    m_lastOutput = 0.0;

    m_smoothedRange.snapTo(m_parameters[1].value());
    m_smoothedColor.snapTo(m_parameters[2].value());
}

float Flanger::readLine(double delaySamples) const
{
    const std::size_t size = m_circular.size();
    double position = static_cast<double>(m_writePosition) - delaySamples;
    if (position < 0.0)
        position += static_cast<double>(size);
    const auto base = static_cast<std::size_t>(position);
    return hermite(m_circular[(base + size - 1) % size], m_circular[base % size], m_circular[(base + 1) % size],
                   m_circular[(base + 2) % size], static_cast<float>(position - static_cast<double>(base)));
}

void Flanger::processMeasured(std::vector<float>& buffer)
{
    const double phaseIncrement = static_cast<double>(m_parameters[0].value()) / m_sampleRate;

    for (float& sample : buffer)
    {
        const double range = m_smoothedRange.nextValue();
        const double color = m_smoothedColor.nextValue();
        const double delay = kMeasuredMinDelay + range * kMeasuredDelaySpan * triangle(m_phase);

        // O atraso mínimo, de 26 amostras a 48 kHz, passa longe da escrita.
        const double copy = m_deemphasis.process(readLine(delay * m_sampleRate));
        double dry = sample;
        for (Corner& corner : m_input)
            dry = corner.process(dry);
        double back = m_lastOutput;
        for (Corner& corner : m_return)
            back = corner.process(back);

        const double line = m_copyTone.process(dry) + kColorReturn * color * back;
        m_circular[m_writePosition] = static_cast<float>(saturateLine(m_emphasis.process(line)));
        m_lastOutput = dry + copy;
        sample = static_cast<float>(m_lastOutput);

        m_writePosition = (m_writePosition + 1) % m_circular.size();
        m_phase += phaseIncrement;
        if (m_phase >= 1.0)
            m_phase -= 1.0;
    }
}

void Flanger::process(std::vector<float>& buffer)
{
    // Sem prepare(), não há buffer: passa o sinal intocado — mesma política
    // do Chorus e do Delay.
    if (m_circular.empty())
        return;

    m_smoothedRange.setTarget(m_parameters[1].value());
    m_smoothedColor.setTarget(m_parameters[2].value());

    if (m_parameters[3].value() >= 0.5f)
    {
        processMeasured(buffer);
        return;
    }

    const double phaseIncrement = static_cast<double>(m_parameters[0].value()) / m_sampleRate;
    const std::size_t size = m_circular.size();

    for (float& sample : buffer)
    {
        const double rangeAmount = m_smoothedRange.nextValue();
        const float colorAmount = m_smoothedColor.nextValue();

        // O atraso vai do mínimo até onde o Range deixa.
        const double delay = kMinDelay + rangeAmount * (kMaxDelay - kMinDelay) * triangle(m_phase);
        // Os dois filtros já atrasam o sinal; a linha entrega o resto, e o
        // atraso total segue o medido na unidade.
        double readPosition = static_cast<double>(m_writePosition) - (delay - m_filterDelay) * m_sampleRate;
        if (readPosition < 0.0)
            readPosition += static_cast<double>(size);

        const auto base = static_cast<std::size_t>(readPosition);
        const float fraction = static_cast<float>(readPosition - static_cast<double>(base));

        // Lê ANTES de escrever: a amostra atual ainda não está na linha, e
        // o atraso mínimo (~38 amostras a 48 kHz) é muito maior que as duas
        // vizinhas à frente que a interpolação usa.
        // O BBD amostra o sinal: passa-baixa antes (anti-aliasing) e depois
        // (reconstrução). A realimentação sai depois da reconstrução e volta
        // pelo anti-aliasing, então Color não ressoa acima do corte.
        const float wet = m_reconstruction.process(
            hermite(m_circular[(base + size - 1) % size], m_circular[base % size],
                    m_circular[(base + 1) % size], m_circular[(base + 2) % size], fraction));

        m_circular[m_writePosition] = m_antiAlias.process(sample + colorAmount * wet);

        sample = 0.5f * (sample + wet);

        m_writePosition = (m_writePosition + 1) % size;
        m_phase += phaseIncrement;
        if (m_phase >= 1.0)
            m_phase -= 1.0;
    }
}
