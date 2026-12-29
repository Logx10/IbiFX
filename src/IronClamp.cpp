#include "IronClamp.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double kRatio = 12.0;
constexpr double kReferenceDb = -12.0; // palhetada forte que sai no mesmo nível
constexpr double kHoldSeconds = 0.020;
constexpr double kAttackSeconds = 0.001;
constexpr double kReleaseSeconds = 0.030;
// Centrado no limiar efetivo da receita anterior: -30 dB depois de 2x de ganho.
constexpr double kThresholdTop = -28.020599913279624;
constexpr double kThresholdSpan = 16.0;
// Curso do taper 1. IronClamp::kWideSensitivity é onde ele passa pelo limiar de
// fábrica, o do meio do taper 0.
constexpr double kWideTop = -8.0, kWideSpan = 36.0;
constexpr double kOutputFloorDb = -24.0;
constexpr double kOutputSpanDb = 36.0;

double coefficient(double seconds, double rate)
{
    return 1.0 - std::exp(-1.0 / (seconds * rate));
}

double reductionDb(double levelDb, double thresholdDb)
{
    const double over = levelDb - thresholdDb;
    return over > 0.0 ? over * (1.0 - 1.0 / kRatio) : 0.0;
}
}

IronClamp::IronClamp()
{
    m_parameters.emplace_back("sensitivity", "Sensitivity", 0.0f, 1.0f, kDefaultSensitivity);
    m_parameters.emplace_back("blend", "Blend", 0.0f, 1.0f, kDefaultBlend);
    m_parameters.emplace_back("output", "Output", 0.0f, 1.0f, kDefaultOutput);
    m_parameters.emplace_back("taper", "Taper", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o curso de antes
    prepare(48000.0, 0);
}

const char* IronClamp::name() const
{
    return "IronClamp";
}

float IronClamp::thresholdDb(float sensitivity, bool wide)
{
    const double p = std::clamp(std::isfinite(sensitivity) ? static_cast<double>(sensitivity) : 0.5, 0.0, 1.0);
    if (wide) return static_cast<float>(kWideTop - kWideSpan * p);
    return static_cast<float>(kThresholdTop - kThresholdSpan * p);
}

float IronClamp::sensitivityForThreshold(float threshold)
{
    const double t = std::isfinite(threshold) ? threshold : kThresholdTop - kThresholdSpan * 0.5;
    return static_cast<float>(std::clamp((kThresholdTop - t) / kThresholdSpan, 0.0, 1.0));
}

float IronClamp::outputDb(float position)
{
    const double p = std::clamp(std::isfinite(position) ? static_cast<double>(position) : 0.0, 0.0, 1.0);
    return static_cast<float>(kOutputFloorDb + kOutputSpanDb * p);
}

float IronClamp::outputForDb(float gainDb)
{
    const double g = std::isfinite(gainDb) ? gainDb : kOutputFloorDb;
    return static_cast<float>(std::clamp((g - kOutputFloorDb) / kOutputSpanDb, 0.0, 1.0));
}

IronClamp::Positions IronClamp::fromLegacy(float inputGain, float mix, float outputGain)
{
    // A receita anterior: limiar de -30 dB depois do ganho, ratio 12 e o
    // seco também multiplicado pelos dois ganhos.
    const double gain = std::clamp(std::isfinite(inputGain) ? static_cast<double>(inputGain) : 2.0, 1.0, 6.0);
    const double m = std::clamp(std::isfinite(mix) ? static_cast<double>(mix) : 0.9, 0.0, 1.0);
    const double out = std::clamp(std::isfinite(outputGain) ? static_cast<double>(outputGain) : 3.0, 0.0, 8.0);
    const double gainDb = 20.0 * std::log10(gain);
    const double compressed = std::pow(10.0, -reductionDb(kReferenceDb + gainDb, -30.0) / 20.0);
    const double dryShare = 1.0 - m;
    const double wetShare = m * compressed;
    const double blend = wetShare / (dryShare + wetShare);
    const double total = gain * out * (dryShare + wetShare);
    const float output = total > 0.0 ? outputForDb(static_cast<float>(20.0 * std::log10(total))) : 0.0f;
    const double sensitivity = std::clamp((kThresholdTop - (-30.0 - gainDb)) / kThresholdSpan, 0.0, 1.0);
    // Os ajustes de fábrica antigos levam exatamente aos padrões novos, que
    // são este mesmo cálculo arredondado.
    if (inputGain == 2.0f && mix == 0.9f && outputGain == 3.0f)
        return {kDefaultSensitivity, kDefaultBlend, kDefaultOutput};
    return {static_cast<float>(sensitivity), static_cast<float>(blend), output};
}

void IronClamp::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    m_holdSamples = kHoldSeconds * rate;
    m_attack = coefficient(kAttackSeconds, rate);
    m_release = coefficient(kReleaseSeconds, rate);
    m_sensitivity.prepare(rate, kDefaultRampSeconds, m_parameters[0].defaultValue());
    m_blend.prepare(rate, kDefaultRampSeconds, m_parameters[1].defaultValue());
    m_output.prepare(rate, kDefaultRampSeconds, m_parameters[2].defaultValue());
    m_wide = m_parameters[3].value() >= 0.5f;
    reset();
}

void IronClamp::reset()
{
    const auto value = [this](std::size_t index) {
        const auto& parameter = m_parameters[index];
        const float current = parameter.value();
        return std::isfinite(current) ? current : parameter.defaultValue();
    };
    m_sensitivity.snapTo(value(0));
    m_blend.snapTo(value(1));
    m_output.snapTo(value(2));
    updateThreshold(m_sensitivity.current());
    m_outputGain = std::pow(10.0, outputDb(m_output.current()) / 20.0);
    m_windowMax = m_previousMax = m_reduction = 0.0;
    m_windowLeft = m_holdSamples;
}

void IronClamp::updateThreshold(float position)
{
    m_threshold = thresholdDb(position, m_wide);
    m_makeup = reductionDb(kReferenceDb, m_threshold);
}

void IronClamp::process(std::vector<float>& buffer)
{
    const auto value = [this](std::size_t index) {
        const auto& parameter = m_parameters[index];
        const float current = parameter.value();
        return std::isfinite(current) ? current : parameter.defaultValue();
    };
    m_sensitivity.setTarget(value(0));
    m_blend.setTarget(value(1));
    m_output.setTarget(value(2));
    for (float& sample : buffer)
    {
        if (m_sensitivity.isSmoothing()) updateThreshold(m_sensitivity.nextValue());
        const double blend = m_blend.nextValue();
        if (m_output.isSmoothing()) m_outputGain = std::pow(10.0, outputDb(m_output.nextValue()) / 20.0);
        const double dry = std::isfinite(sample) ? sample : 0.0;

        // Máximo das duas últimas janelas de 20 ms: sempre contém um ciclo
        // inteiro do grave, então o nível não cai no vale da onda.
        m_windowMax = std::max(m_windowMax, std::abs(dry));
        if ((m_windowLeft -= 1.0) <= 0.0)
        {
            m_previousMax = m_windowMax;
            m_windowMax = 0.0;
            m_windowLeft += m_holdSamples;
        }
        const double level = std::max(m_windowMax, m_previousMax);
        const double target = level > 1e-6 ? reductionDb(20.0 * std::log10(level), m_threshold) : 0.0;
        m_reduction += (target > m_reduction ? m_attack : m_release) * (target - m_reduction);
        const double compressed = dry * std::pow(10.0, (m_makeup - m_reduction) / 20.0);
        sample = static_cast<float>(m_outputGain * (dry + blend * (compressed - dry)));
    }
}
