#include "ChannelStrip.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kButterworthQ = 0.70710678118654752;
constexpr double kShelfQ = 0.707;
constexpr std::size_t kChunk = 32;
constexpr float kSmoothMs = 20.0f;
constexpr float kMinDb = -144.0f;

// Valores fixos do original: o canal não expõe estes controles.
constexpr float kGateRatio = 100.0f;
constexpr float kGateAttackMs = 0.5f;
constexpr float kGateHoldMs = 50.0f;
constexpr float kGateEnvelopeMs = 5.0f;
constexpr float kCompKnee = 6.0f;

enum Index : std::size_t
{
    Input,
    GateOn, GateThreshold, GateRange, GateRelease,
    CompOn, CompThreshold, CompRatio, CompAttack, CompRelease, CompMakeup,
    EqOn, HpfOn, HpfFreq, LowGain, LowFreq, MidGain, MidFreq, MidQ, HighGain, HighFreq,
    Output
};

// Valores suavizados do EQ, na mesma ordem dos parâmetros a partir de HpfFreq.
enum EqValue : std::size_t { VHpfFreq, VLowGain, VLowFreq, VMidGain, VMidFreq, VMidQ, VHighGain, VHighFreq };

float timeCoefficient(float ms, double sampleRate)
{
    const double samples = std::max(0.0, ms * 0.001 * sampleRate);
    return samples < 1e-3 ? 0.0f : static_cast<float>(std::exp(-1.0 / samples));
}

float gainToDb(float gain)
{
    const float a = std::abs(gain);
    return a > 1e-8f ? std::max(kMinDb, 20.0f * std::log10(a)) : kMinDb;
}

float dbToGain(float db)
{
    return db <= kMinDb ? 0.0f : std::pow(10.0f, db / 20.0f);
}

float clean(float x)
{
    return std::isfinite(x) ? x : 0.0f;
}

double flush(double x)
{
    const double a = std::abs(x);
    return (a > 1e-25 && a < INFINITY) ? x : 0.0;
}

enum class Shape { HighPass, Peak, LowShelf, HighShelf };

// RBJ Audio EQ Cookbook, como em soundcraft-dsp/src/biquad.rs.
void cookbook(Shape shape, double frequency, double q, double gainDb, double sampleRate,
              double& b0, double& b1, double& b2, double& a1, double& a2)
{
    const double f = std::clamp(frequency, 1.0, sampleRate * 0.49);
    const double w0 = 2.0 * kPi * f / sampleRate;
    const double sw = std::sin(w0), cw = std::cos(w0);
    const double alpha = sw / (2.0 * std::clamp(q, 0.025, 100.0));
    const double a = std::pow(10.0, std::clamp(gainDb, -48.0, 48.0) / 40.0);
    double c0, c1, c2, d0, d1, d2;
    switch (shape)
    {
    case Shape::HighPass:
        c0 = (1.0 + cw) / 2.0; c1 = -(1.0 + cw); c2 = c0; d0 = 1.0 + alpha; d1 = -2.0 * cw; d2 = 1.0 - alpha;
        break;
    case Shape::Peak:
        c0 = 1.0 + alpha * a; c1 = -2.0 * cw; c2 = 1.0 - alpha * a;
        d0 = 1.0 + alpha / a; d1 = -2.0 * cw; d2 = 1.0 - alpha / a;
        break;
    case Shape::LowShelf:
    {
        const double s = 2.0 * std::sqrt(a) * alpha;
        c0 = a * ((a + 1.0) - (a - 1.0) * cw + s);
        c1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * cw);
        c2 = a * ((a + 1.0) - (a - 1.0) * cw - s);
        d0 = (a + 1.0) + (a - 1.0) * cw + s;
        d1 = -2.0 * ((a - 1.0) + (a + 1.0) * cw);
        d2 = (a + 1.0) + (a - 1.0) * cw - s;
        break;
    }
    case Shape::HighShelf:
    default:
    {
        const double s = 2.0 * std::sqrt(a) * alpha;
        c0 = a * ((a + 1.0) + (a - 1.0) * cw + s);
        c1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cw);
        c2 = a * ((a + 1.0) + (a - 1.0) * cw - s);
        d0 = (a + 1.0) - (a - 1.0) * cw + s;
        d1 = 2.0 * ((a - 1.0) - (a + 1.0) * cw);
        d2 = (a + 1.0) - (a - 1.0) * cw - s;
        break;
    }
    }
    const double n0 = c0 / d0, n1 = c1 / d0, n2 = c2 / d0, m1 = d1 / d0, m2 = d2 / d0;
    if (std::isfinite(n0) && std::isfinite(n1) && std::isfinite(n2) && std::isfinite(m1) && std::isfinite(m2))
    {
        b0 = n0; b1 = n1; b2 = n2; a1 = m1; a2 = m2;
    }
    else
    {
        b0 = 1.0; b1 = b2 = a1 = a2 = 0.0;
    }
}
}

// ---------------------------------------------------------------------------

float ChannelStrip::Smoother::next()
{
    if (current != target)
    {
        current = target + (current - target) * coef;
        if (std::abs(current - target) <= 1e-6f * (1.0f + std::abs(target))) current = target;
    }
    return current;
}

float ChannelStrip::Smoother::advance(std::size_t samples)
{
    if (current != target)
    {
        current = target + (current - target) * std::pow(coef, static_cast<float>(samples));
        if (std::abs(current - target) <= 1e-6f * (1.0f + std::abs(target))) current = target;
    }
    return current;
}

double ChannelStrip::Biquad::process(double x)
{
    const double y = b0 * x + z1;
    z1 = flush(b1 * x - a1 * y + z2);
    z2 = flush(b2 * x - a2 * y);
    if (std::isfinite(y)) return y;
    z1 = z2 = 0.0;
    return 0.0;
}

// ---------------------------------------------------------------------------

ChannelStrip::ChannelStrip()
{
    m_parameters.emplace_back("input", "Input", -24.0f, 24.0f, 0.0f);
    m_parameters.emplace_back("gate_on", "Gate", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("gate_threshold", "Gate Threshold", -80.0f, 0.0f, -50.0f);
    m_parameters.emplace_back("gate_range", "Gate Range", 0.0f, 80.0f, 40.0f);
    m_parameters.emplace_back("gate_release", "Gate Release", 1.0f, 4000.0f, 150.0f);
    m_parameters.emplace_back("comp_on", "Comp", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("comp_threshold", "Comp Threshold", -60.0f, 0.0f, -18.0f);
    m_parameters.emplace_back("comp_ratio", "Comp Ratio", 1.0f, 100.0f, 3.0f);
    m_parameters.emplace_back("comp_attack", "Comp Attack", 0.01f, 300.0f, 10.0f);
    m_parameters.emplace_back("comp_release", "Comp Release", 5.0f, 3000.0f, 120.0f);
    m_parameters.emplace_back("comp_makeup", "Comp Makeup", 0.0f, 40.0f, 0.0f);
    m_parameters.emplace_back("eq_on", "EQ", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("eq_hpf_on", "HPF", 0.0f, 1.0f, 0.0f);
    m_parameters.emplace_back("eq_hpf_freq", "HPF Freq", 10.0f, 2000.0f, 80.0f);
    m_parameters.emplace_back("eq_low_gain", "Low Gain", -24.0f, 24.0f, 0.0f);
    m_parameters.emplace_back("eq_low_freq", "Low Freq", 20.0f, 1000.0f, 100.0f);
    m_parameters.emplace_back("eq_mid_gain", "Mid Gain", -24.0f, 24.0f, 0.0f);
    m_parameters.emplace_back("eq_mid_freq", "Mid Freq", 100.0f, 8000.0f, 1000.0f);
    m_parameters.emplace_back("eq_mid_q", "Mid Q", 0.1f, 10.0f, 1.0f);
    m_parameters.emplace_back("eq_high_gain", "High Gain", -24.0f, 24.0f, 0.0f);
    m_parameters.emplace_back("eq_high_freq", "High Freq", 1000.0f, 20000.0f, 8000.0f);
    m_parameters.emplace_back("output", "Output", -24.0f, 24.0f, 0.0f);
    // Sem prepare os suavizadores saltam; o estado já nasce coerente.
    reset();
}

const char* ChannelStrip::name() const
{
    return "ChannelStrip";
}

void ChannelStrip::prepare(double sampleRate, int blockSize)
{
    AudioModule::prepare(sampleRate, blockSize);
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const float coef = timeCoefficient(kSmoothMs, m_sampleRate);
    for (Smoother& s : m_eqValues) s.coef = coef;
    for (Smoother* s : {&m_input, &m_output, &m_makeup, &m_gateAmount, &m_compAmount, &m_eqAmount, &m_hpfAmount})
        s->coef = coef;
    reset();
}

void ChannelStrip::reset()
{
    m_gateEnv = m_gateReduction = 0.0f;
    m_gateHoldLeft = 0;
    m_compReduction = 0.0f;
    readTargets();
    for (Smoother& s : m_eqValues) s.snap();
    for (Smoother* s : {&m_input, &m_output, &m_makeup, &m_gateAmount, &m_compAmount, &m_eqAmount, &m_hpfAmount})
        s->snap();
    redesignEq();
    for (EqChannel& channel : m_eq)
        for (Biquad& b : channel) b.z1 = b.z2 = 0.0;
    m_eqActive = m_hpfActive = false;
    clearMeter();
}

void ChannelStrip::readTargets()
{
    const auto value = [this](Index i) { return m_parameters[i].value(); };
    const auto on = [&](Index i) { return value(i) >= 0.5f ? 1.0f : 0.0f; };
    m_input.set(dbToGain(value(Input)));
    m_output.set(dbToGain(value(Output)));
    m_makeup.set(dbToGain(value(CompMakeup)));
    m_gateAmount.set(on(GateOn));
    m_compAmount.set(on(CompOn));
    m_eqAmount.set(on(EqOn));
    m_hpfAmount.set(on(HpfOn));
    for (std::size_t i = 0; i < kEqValues; ++i) m_eqValues[i].set(m_parameters[HpfFreq + i].value());

    m_gateAttack = timeCoefficient(kGateAttackMs, m_sampleRate);
    m_gateRelease = timeCoefficient(value(GateRelease), m_sampleRate);
    m_gateEnvRelease = timeCoefficient(kGateEnvelopeMs, m_sampleRate);
    m_gateHold = static_cast<std::size_t>(kGateHoldMs * 0.001 * m_sampleRate);
    m_compAttack = timeCoefficient(value(CompAttack), m_sampleRate);
    m_compRelease = timeCoefficient(value(CompRelease), m_sampleRate);
}

void ChannelStrip::redesignEq()
{
    const auto v = [this](EqValue i) { return static_cast<double>(m_eqValues[i].current); };
    std::array<Biquad, kEqSections> next{};
    // O passa-altas é sempre desenhado; a chave dele é um crossfade.
    Biquad& hp = next[0];
    cookbook(Shape::HighPass, v(VHpfFreq), kButterworthQ, 0.0, m_sampleRate, hp.b0, hp.b1, hp.b2, hp.a1, hp.a2);
    // Banda em 0 dB vira identidade, como no original.
    if (std::abs(v(VLowGain)) > 1e-4)
        cookbook(Shape::LowShelf, v(VLowFreq), kShelfQ, v(VLowGain), m_sampleRate, next[1].b0, next[1].b1, next[1].b2, next[1].a1, next[1].a2);
    if (std::abs(v(VMidGain)) > 1e-4)
        cookbook(Shape::Peak, v(VMidFreq), v(VMidQ), v(VMidGain), m_sampleRate, next[2].b0, next[2].b1, next[2].b2, next[2].a1, next[2].a2);
    if (std::abs(v(VHighGain)) > 1e-4)
        cookbook(Shape::HighShelf, v(VHighFreq), kShelfQ, v(VHighGain), m_sampleRate, next[3].b0, next[3].b1, next[3].b2, next[3].a1, next[3].a2);
    for (EqChannel& channel : m_eq)
        for (std::size_t i = 0; i < kEqSections; ++i)
        {
            // Os coeficientes mudam, o histórico fica: a varredura não estala.
            Biquad& b = channel[i];
            b.b0 = next[i].b0; b.b1 = next[i].b1; b.b2 = next[i].b2; b.a1 = next[i].a1; b.a2 = next[i].a2;
        }
}

// Redução em dB (>= 0) do expansor para o pico ligado de L e R.
float ChannelStrip::gateTick(float level)
{
    m_gateEnv = std::max(std::isfinite(level) ? level : 0.0f, m_gateEnv * m_gateEnvRelease);
    const float levelDb = gainToDb(m_gateEnv);
    const float threshold = m_parameters[GateThreshold].value();
    float target = levelDb < threshold
        ? std::min((threshold - levelDb) * (kGateRatio - 1.0f), m_parameters[GateRange].value())
        : 0.0f;
    if (target <= 0.0f)
        m_gateHoldLeft = m_gateHold;
    else if (target > m_gateReduction && m_gateHoldLeft > 0)
    {
        --m_gateHoldLeft;
        target = m_gateReduction;
    }
    // Abrir (menos redução) usa o ataque; fechar usa o release.
    const float c = target < m_gateReduction ? m_gateAttack : m_gateRelease;
    m_gateReduction = target + (m_gateReduction - target) * c;
    if (!std::isfinite(m_gateReduction)) m_gateReduction = 0.0f;
    return m_gateReduction;
}

float ChannelStrip::compTick(float level)
{
    const float target = StudioCompressor::staticReductionDb(
        gainToDb(level), m_parameters[CompThreshold].value(), m_parameters[CompRatio].value(), kCompKnee);
    const float c = target > m_compReduction ? m_compAttack : m_compRelease;
    m_compReduction = target + (m_compReduction - target) * c;
    if (!std::isfinite(m_compReduction)) m_compReduction = 0.0f;
    return m_compReduction;
}

void ChannelStrip::run(float* left, float* right, std::size_t frames)
{
    readTargets();
    const std::size_t channels = right ? 2 : 1;
    float maxReduction = 0.0f;
    for (std::size_t start = 0; start < frames; start += kChunk)
    {
        const std::size_t end = std::min(frames, start + kChunk);
        bool moving = false;
        for (Smoother& s : m_eqValues) moving = moving || s.settling();
        if (moving)
        {
            for (Smoother& s : m_eqValues) s.advance(end - start);
            redesignEq();
        }
        for (std::size_t n = start; n < end; ++n)
        {
            float x[2] = {clean(left[n]), right ? clean(right[n]) : 0.0f};
            const float input = m_input.next();
            for (std::size_t c = 0; c < channels; ++c) x[c] *= input;
            float reduction = 0.0f;

            // Gate.
            const float gateAmount = m_gateAmount.next();
            if (gateAmount > 0.0f)
            {
                const float applied = gateTick(std::max(std::abs(x[0]), std::abs(x[1]))) * gateAmount;
                const float g = dbToGain(-applied);
                for (std::size_t c = 0; c < channels; ++c) x[c] *= g;
                reduction += applied;
            }

            // Compressor.
            const float makeup = m_makeup.next();
            const float compAmount = m_compAmount.next();
            if (compAmount > 0.0f)
            {
                const float applied = compTick(std::max(std::abs(x[0]), std::abs(x[1]))) * compAmount;
                const float g = dbToGain(-applied) * (1.0f + (makeup - 1.0f) * compAmount);
                for (std::size_t c = 0; c < channels; ++c) x[c] *= g;
                reduction += applied;
            }
            maxReduction = std::max(maxReduction, reduction);

            // EQ.
            const float eqAmount = m_eqAmount.next();
            const float hpfAmount = m_hpfAmount.next();
            if (eqAmount > 0.0f)
            {
                if (!m_eqActive)
                    for (EqChannel& channel : m_eq)
                        for (Biquad& b : channel) b.z1 = b.z2 = 0.0;
                m_eqActive = true;
                const bool hpf = hpfAmount > 0.0f;
                if (hpf && !m_hpfActive)
                    for (EqChannel& channel : m_eq) channel[0].z1 = channel[0].z2 = 0.0;
                m_hpfActive = hpf;
                for (std::size_t c = 0; c < channels; ++c)
                {
                    EqChannel& eq = m_eq[c];
                    const double dry = x[c];
                    double y = dry;
                    if (hpf) y += (eq[0].process(y) - y) * hpfAmount;
                    for (std::size_t i = 1; i < kEqSections; ++i) y = eq[i].process(y);
                    x[c] = static_cast<float>(dry + (y - dry) * eqAmount);
                }
            }
            else
            {
                m_eqActive = m_hpfActive = false;
            }

            const float output = m_output.next();
            left[n] = x[0] * output;
            if (right) right[n] = x[1] * output;
        }
    }
    publish(maxReduction);
}

void ChannelStrip::process(std::vector<float>& buffer)
{
    run(buffer.data(), nullptr, buffer.size());
}

void ChannelStrip::processStereo(std::vector<float>& left, std::vector<float>& right)
{
    run(left.data(), right.data(), std::min(left.size(), right.size()));
}
