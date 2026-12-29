#include "Wah.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;

// Faixa do Ibanez WH-10 na chave de guitarra; a de baixo fica uma oitava
// abaixo.
constexpr float kLowestHz = 350.0f;
constexpr float kHighestHz = 2200.0f;
constexpr float kQ = 3.0f;

// Voz 1, ajustada a 49 respostas medidas (28 posições do pedal, 7 Depths e as
// duas faixas): erro de até 0,6 dB entre 50 Hz e 8 kHz.
constexpr float kHighPassHz = 30.4f;
constexpr double kLowPassHz = 10800.0;
constexpr float kBandDelaySeconds = 42.0e-6f;

float measuredGuitarKHz(float position)
{
    // 1/f², em kHz⁻², nos dois trechos do potenciômetro.
    const float t = std::clamp(position, 0.0f, 1.0f) - 0.5f;
    const float inverseSquare = t < 0.0f ? 1.5473f + t * (-17.6778f + 1.6422f * t)
                                         : 1.5473f + t * (-3.3145f + 1.1332f * t);
    return 1.0f / std::sqrt(inverseSquare);
}

float measuredQ(float guitarKHz)
{
    const float inverse = 1.0f / guitarKHz;
    return 1.5189f + inverse * (1.0425f + 0.0941f * inverse);
}

float onePoleG(double hz, double sampleRate)
{
    const double g = std::tan(kPi * std::min(hz, sampleRate * 0.45) / sampleRate);
    return static_cast<float>(g / (1.0 + g));
}
}

Wah::Wah()
{
    m_parameters.emplace_back("position", "Pedal", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("depth", "Depth", 6.0f, 12.0f, kDefaultDepthDb);
    m_parameters.emplace_back("range", "Range", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o modelo de antes
    updateMeasuredFilters();
    updateMeasuredMix(kDefaultDepthDb);
}

void Wah::setPosition(float position)
{
    m_parameters[0].setValue(position);
}

float Wah::position() const
{
    return m_parameters[0].value();
}

void Wah::setDepth(float depthDb)
{
    m_parameters[1].setValue(depthDb);
}

float Wah::depth() const
{
    return m_parameters[1].value();
}

void Wah::setRange(float range)
{
    m_parameters[2].setValue(range);
}

float Wah::centerFrequency(float position, float range, int voice)
{
    const float octaveDown = std::pow(0.5f, std::clamp(range, 0.0f, 1.0f));
    if (voice == 1) return octaveDown * 1000.0f * measuredGuitarKHz(position);
    return octaveDown * kLowestHz * std::pow(kHighestHz / kLowestHz, std::clamp(position, 0.0f, 1.0f));
}

const char* Wah::name() const
{
    return "Wah";
}

void Wah::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    m_smoothedPosition.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[0].value());
    m_smoothedDepth.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_smoothedRange.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());
    updateMeasuredFilters();
    reset();
}

void Wah::reset()
{
    m_ic1 = 0.0f;
    m_ic2 = 0.0f;
    m_smoothedPosition.snapTo(m_parameters[0].value());
    m_smoothedDepth.snapTo(m_parameters[1].value());
    m_smoothedRange.snapTo(std::round(m_parameters[2].value()));
    m_boost = std::pow(10.0f, m_smoothedDepth.current() / 20.0f) - 1.0f;
    m_voice = static_cast<int>(std::round(m_parameters[3].value()));
    m_highPass = m_lowPassA = m_lowPassB = 0.0f;
    m_delay.fill(0.0f);
    m_delayIndex = 0;
    updateMeasuredMix(m_smoothedDepth.current());
}

void Wah::updateMeasuredFilters()
{
    m_highPassG = onePoleG(kHighPassHz, m_sampleRate);
    m_lowPassG = onePoleG(kLowPassHz, m_sampleRate);
    m_delaySamples = std::min(kBandDelaySeconds * static_cast<float>(m_sampleRate), static_cast<float>(m_delay.size() - 2));
}

void Wah::updateMeasuredMix(float depthDb)
{
    const float x = (depthDb - 6.0f) / 6.0f;
    m_band = 1.0f / (0.3468f - x * (0.040f + 0.147f * x));
    m_dry = 0.228f * (1.0f - x);
}

void Wah::processMeasured(std::vector<float>& buffer)
{
    const std::size_t mask = m_delay.size() - 1;
    const auto whole = static_cast<std::size_t>(m_delaySamples);
    const float fraction = m_delaySamples - static_cast<float>(whole);

    const auto filter = [&](float position, float range, float& g, float& k) {
        const float guitar = measuredGuitarKHz(position);
        const double hz = 1000.0 * guitar * std::pow(0.5f, range);
        g = static_cast<float>(std::tan(kPi * hz / m_sampleRate));
        k = 1.0f / measuredQ(guitar);
    };
    float g = 0.0f, k = 0.0f;
    filter(m_smoothedPosition.current(), m_smoothedRange.current(), g, k);

    for (float& sample : buffer)
    {
        if (m_smoothedPosition.isSmoothing() || m_smoothedRange.isSmoothing())
        {
            const float position = m_smoothedPosition.nextValue();
            filter(position, m_smoothedRange.nextValue(), g, k);
        }
        if (m_smoothedDepth.isSmoothing()) updateMeasuredMix(m_smoothedDepth.nextValue());

        const float h = m_highPassG * (sample - m_highPass);
        const float low = m_highPass + h;
        m_highPass = low + h;
        const float x = sample - low;

        m_delay[m_delayIndex] = x;
        const float near = m_delay[(m_delayIndex - whole) & mask];
        const float far = m_delay[(m_delayIndex - whole - 1) & mask];
        m_delayIndex = (m_delayIndex + 1) & mask;
        const float delayed = near + fraction * (far - near);

        const float v1 = (m_ic1 + g * (delayed - m_ic2)) / (1.0f + g * (g + k));
        const float v2 = m_ic2 + g * v1;
        m_ic1 = 2.0f * v1 - m_ic1;
        m_ic2 = 2.0f * v2 - m_ic2;

        const float mixed = m_band * (m_dry * x - k * v1);
        const float a = m_lowPassG * (mixed - m_lowPassA);
        const float first = m_lowPassA + a;
        m_lowPassA = first + a;
        const float b = m_lowPassG * (first - m_lowPassB);
        sample = m_lowPassB + b;
        m_lowPassB = sample + b;
    }
}

void Wah::process(std::vector<float>& buffer)
{
    m_smoothedPosition.setTarget(m_parameters[0].value());
    m_smoothedDepth.setTarget(m_parameters[1].value());
    // A chave tem duas posições; a rampa só evita o degrau ao trocar.
    m_smoothedRange.setTarget(std::round(m_parameters[2].value()));
    const int voice = static_cast<int>(std::round(m_parameters[3].value()));
    if (voice != m_voice)
        reset();
    if (voice == 1)
    {
        processMeasured(buffer);
        return;
    }
    if (!m_smoothedDepth.isSmoothing())
        m_boost = std::pow(10.0f, m_smoothedDepth.current() / 20.0f) - 1.0f;

    constexpr float k = 1.0f / kQ;
    for (float& sample : buffer)
    {
        // O centro é recalculado a cada amostra: a forma TPT aguenta isso.
        const double center = centerFrequency(m_smoothedPosition.nextValue(), m_smoothedRange.nextValue());
        const float g = static_cast<float>(std::tan(kPi * center / m_sampleRate));
        if (m_smoothedDepth.isSmoothing())
            m_boost = std::pow(10.0f, m_smoothedDepth.nextValue() / 20.0f) - 1.0f;

        const float v3 = sample - m_ic2;
        const float v1 = (m_ic1 + g * v3) / (1.0f + g * (g + k));
        const float v2 = m_ic2 + g * v1;

        m_ic1 = 2.0f * v1 - m_ic1;
        m_ic2 = 2.0f * v2 - m_ic2;

        sample += m_boost * k * v1;
    }
}
