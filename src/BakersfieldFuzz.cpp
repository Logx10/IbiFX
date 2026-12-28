#include "BakersfieldFuzz.h"

#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace
{
constexpr std::size_t kBase1 = 0, kCollector1 = 1, kBase2 = 2, kCollector2 = 3;
constexpr double kSupply = 9.0;
constexpr double kConductance = 1.0 / 470000.0; // cargas dos coletores e realimentação de base
constexpr double kDepthPot = 350000.0;
constexpr double kVolumePot = 33000.0;
constexpr double kSourceResistance = 5000.0;
constexpr double kOutputVoltsPerUnit = 3.0;
// Voz 1 (docs/plano-revisao-pedais.md): sem ela o pedal fica mais baixo que a guitarra.
constexpr float kVoicedLevel = 6.3f;

// Voz 2, ajustada aos harmônicos de 49 tons por posição do Depth (de 50 Hz a 6 kHz e de
// -60 a -6 dBFS). Depth muda os cortes, o ganho e a excursão; do 7,5 ao 10 nada muda.
struct StarvedPoint { double inputHz, outputHz, trebleHz, gain, swing; };
constexpr std::array<StarvedPoint, 5> kStarved{{
    {299.7, 195.6, 4899.0, 0.05927, 1.865}, {295.4, 124.0, 2237.0, 0.03852, 1.240},
    {326.3, 104.4, 7987.0, 0.03655, 1.093}, {327.5, 123.3, 40000.0, 0.03975, 1.175},
    {327.5, 123.3, 40000.0, 0.03975, 1.175},
}};
constexpr double kStarvedBlockHz = 30.1, kStarvedVolts = 0.0094931, kStarvedKnee = 0.8614;
constexpr float kStarvedLevel = 2.0f;  // Volume no meio dá o nível da referência

void addTransistor(const circuit::Voltages& nodes, circuit::Voltages& current, circuit::Matrix& slopes,
                   std::size_t base, std::size_t collector)
{
    constexpr double thermalVoltage = 0.02585;
    constexpr double alphaForward = 120.0 / 121.0;
    constexpr double alphaReverse = 2.0 / 3.0;
    constexpr double saturationCurrent = 6.7e-15;
    const auto junction = [](double voltage, double scale) {
        constexpr double maxExponent = 34.0;
        const double x = voltage / thermalVoltage;
        const double e = std::exp(std::min(x, maxExponent));
        return std::pair{scale * (e * (1.0 + std::max(0.0, x - maxExponent)) - 1.0),
                         scale * e / thermalVoltage};
    };
    const auto [forward, gf] = junction(nodes[base], saturationCurrent);
    const auto [reverse, gr] = junction(nodes[base] - nodes[collector], saturationCurrent * alphaForward / alphaReverse);
    current[base] += (1.0 - alphaForward) * forward + (1.0 - alphaReverse) * reverse;
    current[collector] += alphaForward * forward - reverse;
    slopes[base][base] += (1.0 - alphaForward) * gf + (1.0 - alphaReverse) * gr;
    slopes[base][collector] -= (1.0 - alphaReverse) * gr;
    slopes[collector][base] += alphaForward * gf - gr;
    slopes[collector][collector] += gr;
}

constexpr circuit::Matrix kDcNetwork{{
    {kConductance, -kConductance, 0.0, 0.0},
    {-kConductance, 2.0 * kConductance, 0.0, 0.0},
    {0.0, 0.0, kConductance, -kConductance},
    {0.0, 0.0, -kConductance, 2.0 * kConductance},
}};

float controlValue(const Parameter& parameter)
{
    const float value = parameter.value();
    return std::isfinite(value) ? value : parameter.defaultValue();
}
}

BakersfieldFuzz::BakersfieldFuzz()
{
    m_parameters.emplace_back("depth", "Depth", 0.0f, 1.0f, 7.0f / 29.0f);
    m_parameters.emplace_back("volume", "Volume", 0.0f, 1.0f, kDefaultVolume);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 2.0f, 0.0f);  // ausente em presets antigos: o volume de antes
    prepare(48000.0, 0);
}

const char* BakersfieldFuzz::name() const
{
    return "BakersfieldFuzz";
}

void BakersfieldFuzz::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    const double internalRate = rate * m_oversampler.factor();
    m_internalRate = internalRate;
    m_interstageConductance = internalRate * 50e-9;
    const double inputCapResistance = 1.0 / m_interstageConductance;
    m_inputConductance = 1.0 / (kSourceResistance + inputCapResistance);
    m_inputStep = inputCapResistance * m_inputConductance;
    m_mixCapResistance = 1.0 / (internalRate * 2e-9);
    m_depth.prepare(rate, kDefaultRampSeconds, m_parameters[0].defaultValue());
    m_volume.prepare(rate, kDefaultRampSeconds, m_parameters[1].defaultValue());
    reset();
}

void BakersfieldFuzz::reset()
{
    m_depth.snapTo(controlValue(m_parameters[0]));
    m_volume.snapTo(controlValue(m_parameters[1]));
    updateDepth(m_depth.current());
    m_nodes = {0.55, 0.65, 0.55, 0.65};
    constexpr double rail = kSupply * kConductance;
    solve(m_nodes, kDcNetwork, {0.0, rail, 0.0, rail}, 64);
    m_inputCap = -m_nodes[kBase1];
    m_interstageCap = m_nodes[kCollector1] - m_nodes[kBase2];
    m_firstOutputCap = m_nodes[kCollector1];
    m_secondOutputCap = m_nodes[kCollector2];
    m_lastOutput = 0.0f;
    for (auto* pole : {&m_starvedBlock, &m_starvedInput, &m_starvedOutput, &m_starvedTreble}) pole->state = 0.0;
    m_oversampler.reset();
}

void BakersfieldFuzz::updateDepth(float position)
{
    m_starved = starved();
    if (m_starved)
    {
        const double at = std::clamp(static_cast<double>(position), 0.0, 1.0) * (kStarved.size() - 1);
        const auto index = std::min(static_cast<std::size_t>(at), kStarved.size() - 2);
        const auto& from = kStarved[index];
        const auto& to = kStarved[index + 1];
        const auto between = [&](double StarvedPoint::* field) { return std::lerp(from.*field, to.*field, at - index); };
        const auto pole = [&](double hertz) { return -std::expm1(-2.0 * std::numbers::pi * hertz / m_internalRate); };
        m_starvedBlock.coefficient = pole(kStarvedBlockHz);
        m_starvedInput.coefficient = pole(between(&StarvedPoint::inputHz));
        m_starvedOutput.coefficient = pole(between(&StarvedPoint::outputHz));
        m_starvedTreble.coefficient = pole(between(&StarvedPoint::trebleHz));
        m_starvedGain = between(&StarvedPoint::gain);
        m_starvedSwing = between(&StarvedPoint::swing);
        return;
    }
    m_mixConductance1 = 1.0 / (m_mixCapResistance + kDepthPot * position);
    m_mixConductance2 = 1.0 / (m_mixCapResistance + kDepthPot * (1.0 - position));
    // Elimine o cursor de Depth. Os dois braços carregam os coletores,
    // e a resistência de 33 kΩ fecha a rede de mistura para terra.
    constexpr double volumeLoad = 1.0 / kVolumePot;
    const double sum = m_mixConductance1 + m_mixConductance2 + volumeLoad;
    m_mixWeight1 = m_mixConductance1 / sum;
    m_mixWeight2 = m_mixConductance2 / sum;
    m_mixSelf1 = m_mixWeight1 * (m_mixConductance2 + volumeLoad);
    m_mixSelf2 = m_mixWeight2 * (m_mixConductance1 + volumeLoad);
    m_mixCross = -m_mixWeight1 * m_mixConductance2;

    m_linear = kDcNetwork;
    m_linear[kBase1][kBase1] += m_inputConductance;
    m_linear[kCollector1][kCollector1] += m_interstageConductance + m_mixSelf1;
    m_linear[kBase2][kBase2] += m_interstageConductance;
    m_linear[kCollector1][kBase2] = m_linear[kBase2][kCollector1] = -m_interstageConductance;
    m_linear[kCollector2][kCollector2] += m_mixSelf2;
    m_linear[kCollector1][kCollector2] = m_linear[kCollector2][kCollector1] = m_mixCross;
}

bool BakersfieldFuzz::solve(circuit::Voltages& nodes, const circuit::Matrix& linear,
                           const circuit::Voltages& source, int maxIterations)
{
    for (int iteration = 0; iteration < maxIterations; ++iteration)
    {
        auto slopes = linear;
        circuit::Voltages current{};
        for (std::size_t row = 0; row < nodes.size(); ++row)
        {
            current[row] = -source[row];
            for (std::size_t column = 0; column < nodes.size(); ++column)
                current[row] += linear[row][column] * nodes[column];
        }
        addTransistor(nodes, current, slopes, kBase1, kCollector1);
        addTransistor(nodes, current, slopes, kBase2, kCollector2);
        if (std::all_of(current.begin(), current.end(), [](double i) { return std::abs(i) < 1e-10; }))
            return true;
        if (!circuit::solveLinear(slopes, current)) return false;

        double step = 1.0;
        const auto limit = [&](double voltage, double increase) {
            const double allowed = std::max(0.55 - voltage, 0.0) + 0.065;
            if (increase > allowed) step = std::min(step, allowed / increase);
        };
        for (std::size_t base : {kBase1, kBase2})
        {
            limit(nodes[base], -current[base]);
            limit(nodes[base] - nodes[base + 1], current[base + 1] - current[base]);
        }
        for (std::size_t i = 0; i < nodes.size(); ++i) nodes[i] -= step * current[i];
    }
    return false;
}

float BakersfieldFuzz::processSample(float input)
{
    constexpr double rail = kSupply * kConductance;
    const double source = std::clamp(input, -9.0f, 9.0f) - m_inputCap;
    const double interstage = m_interstageConductance * m_interstageCap;
    const circuit::Voltages drive{
        m_inputConductance * source,
        rail + interstage + m_mixSelf1 * m_firstOutputCap + m_mixCross * m_secondOutputCap,
        -interstage,
        rail + m_mixCross * m_firstOutputCap + m_mixSelf2 * m_secondOutputCap,
    };
    auto next = m_nodes;
    if (!solve(next, m_linear, drive, 24)) return m_lastOutput;
    m_nodes = next;
    m_inputCap += m_inputStep * (source - m_nodes[kBase1]);
    m_interstageCap = m_nodes[kCollector1] - m_nodes[kBase2];
    const double left = m_nodes[kCollector1] - m_firstOutputCap;
    const double right = m_nodes[kCollector2] - m_secondOutputCap;
    const double mix = m_mixWeight1 * left + m_mixWeight2 * right;
    m_firstOutputCap += m_mixCapResistance * m_mixConductance1 * (left - mix);
    m_secondOutputCap += m_mixCapResistance * m_mixConductance2 * (right - mix);
    m_lastOutput = static_cast<float>(mix / kOutputVoltsPerUnit);
    return m_lastOutput;
}

float BakersfieldFuzz::processStarved(float input)
{
    // Corrente exponencial da base, zero no corte e com joelho macio até a excursão do coletor.
    const double base = m_starvedInput.high(m_starvedBlock.high(input));
    double current = m_starvedGain * std::expm1(std::min(base / kStarvedVolts, 30.0));
    if (current > 0.0)
        current /= std::pow(1.0 + std::pow(current / m_starvedSwing, kStarvedKnee), 1.0 / kStarvedKnee);
    return static_cast<float>(m_starvedTreble.low(m_starvedOutput.high(current)));
}

void BakersfieldFuzz::process(std::vector<float>& buffer)
{
    m_depth.setTarget(controlValue(m_parameters[0]));
    m_volume.setTarget(controlValue(m_parameters[1]));
    if (starved() != m_starved) updateDepth(m_depth.current());
    const float scale = m_starved ? kStarvedLevel : m_parameters[2].value() >= 0.5f ? kVoicedLevel : 1.0f;
    for (float& sample : buffer)
    {
        if (m_depth.isSmoothing()) updateDepth(m_depth.nextValue());
        const float input = std::isfinite(sample) ? std::clamp(sample, -9.0f, 9.0f) : 0.0f;
        sample = scale * m_volume.nextValue() * m_oversampler.process(input,
            [this](float oversampled) { return m_starved ? processStarved(oversampled) : processSample(oversampled); });
    }
}
