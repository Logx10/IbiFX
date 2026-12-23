#include "StudioEQ.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kButterworthQ = 0.70710678118654752;
constexpr double kShelfQ = 0.70710678118654752;
constexpr std::size_t kChunk = 32;
constexpr double kSmoothSeconds = 0.02;

enum Index : std::size_t
{
    LowCut, LowFreq, LowGain,
    LowMidFreq, LowMidGain, LowMidQ,
    MidFreq, MidGain, MidQ,
    HighMidFreq, HighMidGain, HighMidQ,
    HighFreq, HighGain,
    HighCut, Level,
    Count
};

enum class Shape { LowPass, HighPass, Peak, LowShelf, HighShelf };

struct Coefficients
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

// RBJ Audio EQ Cookbook, como em soundcraft-dsp/src/biquad.rs.
Coefficients cookbook(Shape shape, double frequency, double q, double gainDb, double sampleRate)
{
    const double f = std::clamp(frequency, 1.0, sampleRate * 0.49);
    const double w0 = 2.0 * kPi * f / sampleRate;
    const double sw = std::sin(w0), cw = std::cos(w0);
    const double alpha = sw / (2.0 * std::clamp(q, 0.025, 100.0));
    const double a = std::pow(10.0, std::clamp(gainDb, -48.0, 48.0) / 40.0);
    double b0, b1, b2, a0, a1, a2;
    switch (shape)
    {
    case Shape::LowPass:
        b0 = (1.0 - cw) / 2.0; b1 = 1.0 - cw; b2 = b0; a0 = 1.0 + alpha; a1 = -2.0 * cw; a2 = 1.0 - alpha;
        break;
    case Shape::HighPass:
        b0 = (1.0 + cw) / 2.0; b1 = -(1.0 + cw); b2 = b0; a0 = 1.0 + alpha; a1 = -2.0 * cw; a2 = 1.0 - alpha;
        break;
    case Shape::Peak:
        b0 = 1.0 + alpha * a; b1 = -2.0 * cw; b2 = 1.0 - alpha * a;
        a0 = 1.0 + alpha / a; a1 = -2.0 * cw; a2 = 1.0 - alpha / a;
        break;
    case Shape::LowShelf:
    {
        const double s = 2.0 * std::sqrt(a) * alpha;
        b0 = a * ((a + 1.0) - (a - 1.0) * cw + s);
        b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * cw);
        b2 = a * ((a + 1.0) - (a - 1.0) * cw - s);
        a0 = (a + 1.0) + (a - 1.0) * cw + s;
        a1 = -2.0 * ((a - 1.0) + (a + 1.0) * cw);
        a2 = (a + 1.0) + (a - 1.0) * cw - s;
        break;
    }
    case Shape::HighShelf:
    default:
    {
        const double s = 2.0 * std::sqrt(a) * alpha;
        b0 = a * ((a + 1.0) + (a - 1.0) * cw + s);
        b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cw);
        b2 = a * ((a + 1.0) + (a - 1.0) * cw - s);
        a0 = (a + 1.0) - (a - 1.0) * cw + s;
        a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cw);
        a2 = (a + 1.0) - (a - 1.0) * cw - s;
        break;
    }
    }
    const Coefficients c{b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
    const bool finite = std::isfinite(c.b0) && std::isfinite(c.b1) && std::isfinite(c.b2)
        && std::isfinite(c.a1) && std::isfinite(c.a2);
    return finite ? c : Coefficients{};
}

double magnitudeDb(double b0, double b1, double b2, double a1, double a2, double frequency, double sampleRate)
{
    const std::complex<double> z1 = std::polar(1.0, -2.0 * kPi * frequency / sampleRate);
    const std::complex<double> z2 = z1 * z1;
    const std::complex<double> h = (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
    return 20.0 * std::log10(std::max(std::abs(h), 1e-15));
}

double dbToGain(double db)
{
    return std::pow(10.0, db / 20.0);
}
}

StudioEQ::StudioEQ()
{
    m_parameters.emplace_back("lowCut", "Low Cut", 20.0f, 400.0f, 20.0f);
    m_parameters.emplace_back("lowFreq", "Low Freq", 40.0f, 400.0f, 100.0f);
    m_parameters.emplace_back("lowGain", "Low", -15.0f, 15.0f, 0.0f);
    m_parameters.emplace_back("lowMidFreq", "Low Mid Freq", 100.0f, 1000.0f, 300.0f);
    m_parameters.emplace_back("lowMidGain", "Low Mid", -15.0f, 15.0f, 0.0f);
    m_parameters.emplace_back("lowMidQ", "Low Mid Q", 0.3f, 4.0f, 1.0f);
    m_parameters.emplace_back("midFreq", "Mid Freq", 400.0f, 4000.0f, 1200.0f);
    m_parameters.emplace_back("midGain", "Mid", -15.0f, 15.0f, 0.0f);
    m_parameters.emplace_back("midQ", "Mid Q", 0.3f, 4.0f, 1.0f);
    m_parameters.emplace_back("highMidFreq", "High Mid Freq", 1000.0f, 10000.0f, 3500.0f);
    m_parameters.emplace_back("highMidGain", "High Mid", -15.0f, 15.0f, 0.0f);
    m_parameters.emplace_back("highMidQ", "High Mid Q", 0.3f, 4.0f, 1.0f);
    m_parameters.emplace_back("highFreq", "High Freq", 2000.0f, 16000.0f, 8000.0f);
    m_parameters.emplace_back("highGain", "High", -15.0f, 15.0f, 0.0f);
    m_parameters.emplace_back("highCut", "High Cut", 2000.0f, 20000.0f, 20000.0f);
    m_parameters.emplace_back("level", "Level", -15.0f, 15.0f, 0.0f);
    m_current.assign(Count, 0.0f);
    for (std::size_t i = 0; i < Count; ++i) m_current[i] = m_parameters[i].value();
    redesign();
}

const char* StudioEQ::name() const
{
    return "StudioEQ";
}

std::array<StudioEQ::Section, StudioEQ::kSectionCount> StudioEQ::design(const Values& v, double sampleRate)
{
    std::array<Coefficients, kSectionCount> c{};
    // Os cortes nas pontas da faixa ficam desligados, e uma banda em 0 dB
    // vira identidade: com tudo neutro o sinal passa intacto.
    if (v[LowCut] > 20.5f) c[0] = cookbook(Shape::HighPass, v[LowCut], kButterworthQ, 0.0, sampleRate);
    if (std::abs(v[LowGain]) > 1e-3f) c[1] = cookbook(Shape::LowShelf, v[LowFreq], kShelfQ, v[LowGain], sampleRate);
    if (std::abs(v[LowMidGain]) > 1e-3f) c[2] = cookbook(Shape::Peak, v[LowMidFreq], v[LowMidQ], v[LowMidGain], sampleRate);
    if (std::abs(v[MidGain]) > 1e-3f) c[3] = cookbook(Shape::Peak, v[MidFreq], v[MidQ], v[MidGain], sampleRate);
    if (std::abs(v[HighMidGain]) > 1e-3f) c[4] = cookbook(Shape::Peak, v[HighMidFreq], v[HighMidQ], v[HighMidGain], sampleRate);
    if (std::abs(v[HighGain]) > 1e-3f) c[5] = cookbook(Shape::HighShelf, v[HighFreq], kShelfQ, v[HighGain], sampleRate);
    if (v[HighCut] < 19999.0f && v[HighCut] < sampleRate * 0.49)
        c[6] = cookbook(Shape::LowPass, v[HighCut], kButterworthQ, 0.0, sampleRate);
    std::array<Section, kSectionCount> sections{};
    for (std::size_t i = 0; i < kSectionCount; ++i)
        sections[i] = {c[i].b0, c[i].b1, c[i].b2, c[i].a1, c[i].a2, 0.0, 0.0};
    return sections;
}

void StudioEQ::redesign()
{
    const auto next = design(m_current, m_sampleRate);
    for (std::size_t i = 0; i < kSectionCount; ++i)
    {
        // Os coeficientes mudam, o histórico fica: a varredura não estala.
        const double z1 = m_sections[i].z1, z2 = m_sections[i].z2;
        m_sections[i] = next[i];
        m_sections[i].z1 = z1;
        m_sections[i].z2 = z2;
    }
    m_level = dbToGain(m_current[Level]);
}

void StudioEQ::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    m_step = 1.0 - std::exp(-static_cast<double>(kChunk) / (kSmoothSeconds * m_sampleRate));
    for (std::size_t i = 0; i < Count; ++i) m_current[i] = m_parameters[i].value();
    m_settled = true;
    redesign();
    reset();
}

void StudioEQ::reset()
{
    for (Section& s : m_sections) s.z1 = s.z2 = 0.0;
}

void StudioEQ::process(std::vector<float>& buffer)
{
    for (std::size_t start = 0; start < buffer.size(); start += kChunk)
    {
        bool moved = false;
        for (std::size_t i = 0; i < Count; ++i)
        {
            const float target = m_parameters[i].value();
            float& current = m_current[i];
            if (current == target) continue;
            const float next = static_cast<float>(current + (target - current) * m_step);
            // Perto o bastante: encaixa no alvo e para de refazer.
            current = std::abs(target - next) < std::max(1e-4f, std::abs(target) * 1e-4f) ? target : next;
            moved = true;
        }
        if (moved || !m_settled)
        {
            redesign();
            m_settled = true;
        }
        const std::size_t end = std::min(buffer.size(), start + kChunk);
        for (std::size_t n = start; n < end; ++n)
        {
            double y = buffer[n];
            for (Section& s : m_sections)
            {
                const double x = y;
                y = s.b0 * x + s.z1;
                s.z1 = s.b1 * x - s.a1 * y + s.z2;
                s.z2 = s.b2 * x - s.a2 * y;
            }
            if (!std::isfinite(y))
            {
                reset();
                y = 0.0;
            }
            buffer[n] = static_cast<float>(y * m_level);
        }
    }
}

double StudioEQ::responseDb(double frequency) const
{
    Values values(Count);
    for (std::size_t i = 0; i < Count; ++i) values[i] = m_parameters[i].value();
    double db = values[Level];
    for (const Section& s : design(values, m_sampleRate))
        db += magnitudeDb(s.b0, s.b1, s.b2, s.a1, s.a2, frequency, m_sampleRate);
    return db;
}
