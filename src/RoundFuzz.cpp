#include "RoundFuzz.h"

#include <algorithm>
#include <cmath>

namespace
{
// Convenção refletida para resolver os PNP com correntes no sentido NPN.
// Nós: base de Q1, coletor de Q1/base de Q2, emissor de Q2, coletor de Q2.
constexpr std::size_t kBase = 0;
constexpr std::size_t kInterstage = 1;
constexpr std::size_t kEmitter = 2;
constexpr std::size_t kCollector = 3;
constexpr std::size_t kGround = 4;
constexpr double kSupply = 9.0;
constexpr double kInputResistance = 5000.0;
constexpr double kFeedbackConductance = 1.0 / 100000.0;
constexpr double kFirstCollectorConductance = 1.0 / 33000.0;
constexpr double kTapConductance = 1.0 / 470.0;
constexpr double kOutputResistance = 500000.0;
constexpr double kFuzzPot = 1000.0;
constexpr double kTolerance = 1e-9; // corrente residual por nó, em A

struct Junction
{
    double current;
    double conductance;
};

Junction junction(double voltage, double thermalVoltage)
{
    constexpr double saturationCurrent = 5e-6;
    constexpr double leakage = 1.0 / 100000.0;
    constexpr double maxExponent = 18.0;
    const double exponent = voltage / thermalVoltage;
    const double e = std::exp(std::min(exponent, maxExponent));
    const double slope = saturationCurrent * e / thermalVoltage;
    // Extensão linear apenas fora da faixa útil evita overflow em Newton.
    return {saturationCurrent * (e - 1.0 + e * std::max(0.0, exponent - maxExponent))
                + leakage * voltage, slope + leakage};
}
}

RoundFuzz::RoundFuzz()
{
    m_parameters.emplace_back("fuzz", "Fuzz", 0.0f, 1.0f, 5.0f / 7.0f);
    m_parameters.emplace_back("bias", "Bias", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("level", "Level", 0.0f, 1.0f, 1.0f);
    prepare(48000.0, 0);
}

const char* RoundFuzz::name() const
{
    return "RoundFuzz";
}

void RoundFuzz::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    const double internalRate = rate * Oversampler::kFactor;
    // Equivalentes de Euler implícito para os três capacitores do circuito.
    m_inputCapResistance = 1.0 / (internalRate * 2.2e-6);
    m_bypassCapConductance = internalRate * 20e-6;
    m_outputCapResistance = 1.0 / (internalRate * 10e-9);
    m_inputConductance = 1.0 / (kInputResistance + m_inputCapResistance);
    m_outputConductance = 1.0 / (kOutputResistance + m_outputCapResistance);
    m_fuzz.prepare(rate, kDefaultRampSeconds, m_parameters[0].defaultValue());
    m_bias.prepare(rate, kDefaultRampSeconds, m_parameters[1].defaultValue());
    m_level.prepare(rate, kDefaultRampSeconds, m_parameters[2].defaultValue());
    reset();
}

void RoundFuzz::reset()
{
    const auto value = [this](std::size_t index) {
        const auto& parameter = m_parameters[index];
        const float current = parameter.value();
        return std::isfinite(current) ? current : parameter.defaultValue();
    };
    m_fuzz.snapTo(value(0));
    m_bias.snapTo(value(1));
    m_level.snapTo(value(2));
    updateFuzz(m_fuzz.current());
    updateBias(m_bias.current());
    // Encontre o repouso com os capacitores abertos para ligar sem pulsos.
    Network dc;
    dc.emitterConductance = 1.0 / (kFuzzPot + 2.0);
    dc.tapDenominator = kTapConductance + m_collectorConductance;
    dc.tapSource = kSupply * kTapConductance;
    m_nodes = {0.16, 0.65, 0.46, 4.5};
    solve(m_nodes, dc, 64);
    m_inputCap = -m_nodes[kBase];
    m_bypassCap = m_nodes[kEmitter] * m_emitterBottom / (kFuzzPot + 2.0);
    m_outputCap = tapVoltage(dc, m_nodes[kCollector]);
    m_previousOutput = 0.0f;
    m_oversampler.reset();
}

void RoundFuzz::updateFuzz(float position)
{
    // No máximo o cursor se aproxima do emissor e C2 desvia a
    // realimentação AC. Um ohm por ponta representa a resistência residual.
    const double top = 1.0 + (1.0 - position) * kFuzzPot;
    m_emitterBottom = 1.0 + position * kFuzzPot;
    m_wiperImpedance = 1.0 / (1.0 / m_emitterBottom + m_bypassCapConductance);
    m_emitterDivider = m_bypassCapConductance * m_wiperImpedance;
    m_emitterConductance = 1.0 / (top + m_wiperImpedance);
}

void RoundFuzz::updateBias(float position)
{
    // Bias no meio usa os 8,2 kΩ do esquema. As pontas alteram o
    // resistor de coletor de Q2, como um trimpot em série.
    m_collectorConductance = 1.0 / (5600.0 + position * 5200.0);
}

double RoundFuzz::tapVoltage(const Network& network, double collector) const
{
    return (network.tapSource + m_collectorConductance * collector) / network.tapDenominator;
}

void RoundFuzz::addTransistor(const Voltages& nodes, Voltages& residual, Matrix& matrix,
                              std::size_t base, std::size_t collector, std::size_t emitter)
{
    constexpr double alphaForward = 0.989;
    constexpr double alphaReverse = 0.8333;
    const double vbe = nodes[base] - (emitter == kGround ? 0.0 : nodes[emitter]);
    const double vbc = nodes[base] - nodes[collector];
    const auto f = junction(vbe, 1.5 * 0.02585);
    const auto r = junction(vbc, 2.0 * 0.02585);

    // As fugas nas junções não entram nas fontes de corrente controladas.
    const double leakForward = vbe / 100000.0;
    const double leakReverse = vbc / 100000.0;
    constexpr double leakSlope = 1.0 / 100000.0;
    const double forward = alphaForward * (f.current - leakForward);
    const double reverse = alphaReverse * (r.current - leakReverse);
    const double forwardSlope = alphaForward * (f.conductance - leakSlope);
    const double reverseSlope = alphaReverse * (r.conductance - leakSlope);

    const auto add = [&](std::size_t row, double current, double dBe, double dBc) {
        residual[row] += current;
        matrix[row][base] += dBe + dBc;
        matrix[row][collector] -= dBc;
        if (emitter != kGround) matrix[row][emitter] -= dBe;
    };
    add(base, f.current - forward + r.current - reverse,
        f.conductance - forwardSlope, r.conductance - reverseSlope);
    add(collector, forward - r.current, forwardSlope, -r.conductance);
    if (emitter != kGround) add(emitter, reverse - f.current, -f.conductance, reverseSlope);
}

bool RoundFuzz::solveLinear(Matrix& matrix, Voltages& residual)
{
    for (std::size_t column = 0; column < residual.size(); ++column)
    {
        std::size_t pivot = column;
        for (std::size_t row = column + 1; row < residual.size(); ++row)
            if (std::abs(matrix[row][column]) > std::abs(matrix[pivot][column])) pivot = row;
        if (std::abs(matrix[pivot][column]) < 1e-14) return false;
        std::swap(matrix[column], matrix[pivot]);
        std::swap(residual[column], residual[pivot]);

        for (std::size_t row = column + 1; row < residual.size(); ++row)
        {
            const double scale = matrix[row][column] / matrix[column][column];
            for (std::size_t j = column + 1; j < residual.size(); ++j)
                matrix[row][j] -= scale * matrix[column][j];
            residual[row] -= scale * residual[column];
        }
    }
    for (std::size_t row = residual.size(); row-- > 0;)
    {
        for (std::size_t column = row + 1; column < residual.size(); ++column)
            residual[row] -= matrix[row][column] * residual[column];
        residual[row] /= matrix[row][row];
    }
    return true;
}

bool RoundFuzz::solve(Voltages& nodes, const Network& network, int maxIterations) const
{
    for (int iteration = 0; iteration < maxIterations; ++iteration)
    {
        const double feedback = (nodes[kBase] - nodes[kEmitter]) * kFeedbackConductance;
        Voltages currents{
            feedback + network.sourceConductance * (nodes[kBase] - network.sourceVoltage),
            kFirstCollectorConductance * (nodes[kInterstage] - kSupply),
            -feedback + network.emitterConductance * (nodes[kEmitter] - network.emitterVoltage),
            m_collectorConductance * (nodes[kCollector] - tapVoltage(network, nodes[kCollector])),
        };
        Matrix jacobian{};
        jacobian[kBase][kBase] = network.sourceConductance + kFeedbackConductance;
        jacobian[kBase][kEmitter] = jacobian[kEmitter][kBase] = -kFeedbackConductance;
        jacobian[kInterstage][kInterstage] = kFirstCollectorConductance;
        jacobian[kEmitter][kEmitter] = network.emitterConductance + kFeedbackConductance;
        jacobian[kCollector][kCollector] = m_collectorConductance
                                        * (1.0 - m_collectorConductance / network.tapDenominator);
        addTransistor(nodes, currents, jacobian, kBase, kInterstage, kGround);
        addTransistor(nodes, currents, jacobian, kInterstage, kCollector, kEmitter);

        if (std::all_of(currents.begin(), currents.end(), [](double current) { return std::abs(current) < kTolerance; }))
            return true;
        if (!solveLinear(jacobian, currents)) return false;

        // Limite o avanço na região em que a corrente é exponencial.
        // Uma junção ainda reversamente polarizada pode mudar vários volts
        // sem exigir passos pequenos de Newton.
        double step = 1.0;
        const auto limitJunction = [&](double voltage, double increase) {
            const double allowed = std::max(0.20 - voltage, 0.0) + 0.09;
            if (increase > allowed) step = std::min(step, allowed / increase);
        };
        limitJunction(nodes[kBase], -currents[kBase]);
        limitJunction(nodes[kBase] - nodes[kInterstage], currents[kInterstage] - currents[kBase]);
        limitJunction(nodes[kInterstage] - nodes[kEmitter], currents[kEmitter] - currents[kInterstage]);
        limitJunction(nodes[kInterstage] - nodes[kCollector], currents[kCollector] - currents[kInterstage]);
        for (std::size_t i = 0; i < nodes.size(); ++i)
            nodes[i] -= step * currents[i];
    }
    return false;
}

float RoundFuzz::processSample(float input)
{
    const double signal = std::isfinite(input) ? -std::clamp(input, -9.0f, 9.0f) : 0.0;
    const Network network{
        m_inputConductance, signal - m_inputCap,
        m_emitterConductance, m_emitterDivider * m_bypassCap,
        kTapConductance + m_collectorConductance + m_outputConductance,
        kSupply * kTapConductance + m_outputConductance * m_outputCap,
    };
    Voltages next = m_nodes;
    if (!solve(next, network, 20)) return m_previousOutput;

    m_nodes = next;
    m_inputCap += m_inputCapResistance * m_inputConductance * (network.sourceVoltage - m_nodes[kBase]);
    m_bypassCap = network.emitterVoltage
                + m_wiperImpedance * m_emitterConductance * (m_nodes[kEmitter] - network.emitterVoltage);
    const double outputCurrent = m_outputConductance * (tapVoltage(network, m_nodes[kCollector]) - m_outputCap);
    m_outputCap += m_outputCapResistance * outputCurrent;
    m_previousOutput = static_cast<float>(-kOutputResistance * outputCurrent);
    return m_previousOutput;
}

void RoundFuzz::process(std::vector<float>& buffer)
{
    const auto value = [this](std::size_t index) {
        const auto& parameter = m_parameters[index];
        const float current = parameter.value();
        return std::isfinite(current) ? current : parameter.defaultValue();
    };
    m_fuzz.setTarget(value(0));
    m_bias.setTarget(value(1));
    m_level.setTarget(value(2));
    for (float& sample : buffer)
    {
        if (m_fuzz.isSmoothing()) updateFuzz(m_fuzz.nextValue());
        if (m_bias.isSmoothing()) updateBias(m_bias.nextValue());
        sample = m_level.nextValue() * m_oversampler.process(std::isfinite(sample) ? sample : 0.0f,
                                                            [this](float input) { return processSample(input); });
    }
}
