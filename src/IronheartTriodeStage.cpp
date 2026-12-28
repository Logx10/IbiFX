#include "IronheartTriodeStage.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace
{
// Modelo genérico 12AX7 de Koren; não ajustado a uma válvula Laney medida.
constexpr double kMu = 100.0, kExponent = 1.4, kKg = 1060.0;
constexpr double kKp = 600.0, kKvb = 300.0;
constexpr double kLastStepResidual = 1e-9;

// exp, log1p e pow tomavam a maior parte do tempo do pré. As tabelas usam
// Hermite cúbico: valor e derivada exatos nos nós, sem degrau entre eles.
struct Node { double value, slope; };

Node interpolate(const Node* node, double t) noexcept
{
    // slope guardado já multiplicado pelo passo da tabela.
    const double delta = node[1].value - node[0].value;
    const double c = 3.0 * delta - 2.0 * node[0].slope - node[1].slope;
    const double d = node[0].slope + node[1].slope - 2.0 * delta;
    return {node[0].value + t * (node[0].slope + t * (c + t * d)),
            node[0].slope + t * (2.0 * c + 3.0 * t * d)};
}

struct TubeTables
{
    static constexpr int kSoftSteps = 64, kSoftEnd = 40, kPowerSteps = 128;
    static constexpr int kMinExponent = -120, kMaxExponent = 20;
    std::array<Node, kSoftSteps * kSoftEnd + 1> soft{};   // log1p(exp(-x)), x em [0, 40]
    std::array<Node, kPowerSteps + 1> power{};            // m^1,4, m em [1, 2]
    std::array<Node, kMaxExponent - kMinExponent + 1> scale{};  // 2^(1,4 e) e 2^(0,4 e)
    TubeTables()
    {
        for (std::size_t n = 0; n < soft.size(); ++n)
        {
            const double e = std::exp(-static_cast<double>(n) / kSoftSteps);
            soft[n] = {std::log1p(e), -e / (1.0 + e) / kSoftSteps};
        }
        for (std::size_t n = 0; n < power.size(); ++n)
        {
            const double m = 1.0 + static_cast<double>(n) / kPowerSteps;
            power[n] = {std::pow(m, kExponent), kExponent * std::pow(m, kExponent - 1.0) / kPowerSteps};
        }
        for (std::size_t n = 0; n < scale.size(); ++n)
        {
            const int e = static_cast<int>(n) + kMinExponent;
            scale[n] = {std::exp2(kExponent * e), std::exp2((kExponent - 1.0) * e)};
        }
    }
};

// Montada no primeiro prepare(), fora do áudio; depois é só leitura.
const TubeTables& tubeTables() noexcept
{
    static const TubeTables tables;
    return tables;
}
}

IronheartTriodeStage::Current IronheartTriodeStage::evaluate(double plateCathode,
                                                           double gridCathode) noexcept
{
    if (plateCathode <= 0.0) return {};
    const double denominator = std::sqrt(kKvb + plateCathode * plateCathode);
    const double argument = kKp * (1.0 / kMu + gridCathode / denominator);
    // softplus estável: não calcula exp(argument) quando argument é grande.
    const double exponential = std::exp(-std::fabs(argument));
    const double logarithm = std::max(argument, 0.0) + std::log1p(exponential);
    const double sigmoid = argument >= 0.0 ? 1.0 / (1.0 + exponential)
                                          : exponential / (1.0 + exponential);
    const double effective = plateCathode / kKp * logarithm;
    if (effective <= 0.0) return {};
    const double amps = 2.0 / kKg * std::pow(effective, kExponent);
    const double slope = kExponent * amps / effective;
    const double gridSlope = plateCathode * sigmoid / denominator;
    const double plateSlope = logarithm / kKp
        - sigmoid * gridCathode * plateCathode * plateCathode
          / (denominator * denominator * denominator);
    return {amps, slope * plateSlope, slope * gridSlope};
}

IronheartTriodeStage::Current IronheartTriodeStage::evaluateTable(double plateCathode,
                                                                double gridCathode) noexcept
{
    if (!(plateCathode > 0.0)) return {};
    const TubeTables& tables = tubeTables();
    const double inverse = 1.0 / std::sqrt(kKvb + plateCathode * plateCathode);
    const double argument = kKp * (1.0 / kMu + gridCathode * inverse);
    const double magnitude = std::fabs(argument);
    double tail = 0.0, tailSlope = 0.0;
    if (magnitude < TubeTables::kSoftEnd)
    {
        const double position = magnitude * TubeTables::kSoftSteps;
        const int index = static_cast<int>(position);
        const auto soft = interpolate(&tables.soft[static_cast<std::size_t>(index)], position - index);
        tail = soft.value;
        tailSlope = soft.slope * TubeTables::kSoftSteps;
    }
    const double logarithm = std::max(argument, 0.0) + tail;
    const double sigmoid = argument >= 0.0 ? 1.0 + tailSlope : -tailSlope;
    const double effective = plateCathode / kKp * logarithm;

    // effective = m * 2^e: a potência sai de uma tabela curta em m.
    const auto bits = std::bit_cast<std::uint64_t>(effective);
    const int exponent = static_cast<int>(bits >> 52) - 1023;
    if (exponent < TubeTables::kMinExponent) return {};
    if (exponent > TubeTables::kMaxExponent) return evaluate(plateCathode, gridCathode);
    const double mantissa = std::bit_cast<double>((bits & 0xFFFFFFFFFFFFFull) | 0x3FF0000000000000ull);
    const double position = (mantissa - 1.0) * TubeTables::kPowerSteps;
    const int index = static_cast<int>(position);
    const Node power = interpolate(&tables.power[static_cast<std::size_t>(index)], position - index);
    const Node& scale = tables.scale[static_cast<std::size_t>(exponent - TubeTables::kMinExponent)];
    const double amps = 2.0 / kKg * power.value * scale.value;
    const double slope = 2.0 / kKg * power.slope * TubeTables::kPowerSteps * scale.slope;
    const double normalized = plateCathode * inverse;
    return {amps, slope * (logarithm / kKp - sigmoid * gridCathode * normalized * normalized * inverse),
            slope * sigmoid * normalized};
}

IronheartTriodeStage::OperatingPoint IronheartTriodeStage::solve(
    double grid, double cathodeOhms, double history, double initialCurrent,
    double plateSource, double plateResistance) noexcept
{
    // KCL com equivalente de Thévenin da alimentação + carga de placa:
    // Va=plateSource-plateResistance*I; Vk=(I+history)*cathodeOhms.
    // F(I)=I-Ip(Va-Vk,Vg-Vk). A raiz está em [0,source/resistance]
    // para source positiva; cargas capacitivas podem devolver energia.
    double low = 0.0, high = std::max(0.0, plateSource / plateResistance);
    double current = std::clamp(initialCurrent, low, high);
    bool converged = false;
    // No máximo 16 passos de Newton protegidos e 40 de bisseção. Não há
    // loop ilimitado: a bisseção reduz o intervalo mesmo em sobrecarga.
    for (int iteration = 0; iteration < 56; ++iteration)
    {
        const double plate = plateSource - plateResistance * current;
        const double cathode = (current + history) * cathodeOhms;
        const auto tube = evaluateTable(plate - cathode, grid - cathode);
        const double residual = current - tube.amps;
        if (std::fabs(residual) < 1e-14 || high - low < 1e-13)
        {
            converged = true;
            break;
        }
        if (residual > 0.0) high = current;
        else low = current;
        const double derivative = 1.0 + tube.plateDerivative * plateResistance
            + (tube.plateDerivative + tube.gridDerivative) * cathodeOhms;
        const double candidate = current - residual / derivative;
        // Os limites valem: com a válvula cortada, a raiz é exatamente zero.
        const bool newton = iteration < 16 && candidate >= low && candidate <= high;
        current = newton ? candidate : 0.5 * (low + high);
        // Newton converge ao quadrado: partindo de um resíduo destes, o
        // passo já cai abaixo de 1e-14 A e dispensa outra leitura da curva.
        if (newton && std::fabs(residual) < kLastStepResidual)
        {
            converged = true;
            break;
        }
    }
    // Mesmo no limite de iterações, a corrente permanece no intervalo.
    // converged permite verificar falhas numericamente sem log no callback.
    return {plateSource - plateResistance * current, (current + history) * cathodeOhms,
            current, converged};
}

void IronheartTriodeStage::prepare(double internalSampleRate)
{
    prepare(internalSampleRate, Circuit{});
}

void IronheartTriodeStage::prepare(double internalSampleRate, Circuit circuit)
{
    if (!std::isfinite(internalSampleRate) || internalSampleRate <= 0.0)
        throw std::invalid_argument("IronheartTriodeStage exige taxa interna positiva e finita");
    if (!std::isfinite(circuit.supplyVolts) || circuit.supplyVolts <= 0.0
        || !std::isfinite(circuit.plateResistance) || circuit.plateResistance <= 0.0
        || !std::isfinite(circuit.cathodeResistance) || circuit.cathodeResistance <= 0.0
        || !std::isfinite(circuit.cathodeCapFarads) || circuit.cathodeCapFarads < 0.0
        || !std::isfinite(circuit.plateDCConductance) || circuit.plateDCConductance < 0.0)
        throw std::invalid_argument("IronheartTriodeStage exige componentes passivos validos");
    m_circuit = circuit;
    m_restAmps = circuit.supplyVolts / circuit.plateResistance;
    m_capConductance = 2.0 * circuit.cathodeCapFarads * internalSampleRate;
    const double resistance = 1.0 / (1.0 / circuit.plateResistance + circuit.plateDCConductance);
    const double source = resistance * circuit.supplyVolts / circuit.plateResistance;
    m_cathodeOhms = 1.0 / (1.0 / circuit.cathodeResistance + m_capConductance);
    m_loadConductance = 0.0;
    m_plateOhms = resistance;
    m_bias = solve(0.0, circuit.cathodeResistance, 0.0,
                   circuit.supplyVolts / circuit.plateResistance / 2.0, source, resistance);
    if (!m_bias.converged)
        throw std::runtime_error("ECC83: ponto de repouso nao convergiu");
    const auto tube = evaluate(m_bias.plateVolts - m_bias.cathodeVolts, -m_bias.cathodeVolts);
    m_bypassedGain = resistance * tube.gridDerivative
                    / (1.0 + resistance * tube.plateDerivative);
    reset();
}

void IronheartTriodeStage::reset() noexcept
{
    m_point = m_bias;
    m_previousAmps = m_bias.plateCurrentAmps;
    // O bypass de cátodo começa carregado no repouso, quando presente.
    m_history = m_capConductance * m_bias.cathodeVolts;
    m_atRest = true;
}

double IronheartTriodeStage::processSample(double gridVolts) noexcept
{
    return processSample(gridVolts, {});
}

double IronheartTriodeStage::processSample(double gridVolts, PlateLoad load) noexcept
{
    // Guarda numérica, não modelo de condução da grade. A região acima de
    // 100 V de entrada está fora da escala de instrumento adotada.
    gridVolts = std::isfinite(gridVolts) ? std::clamp(gridVolts, -100.0, 100.0) : 0.0;
    if (m_atRest && gridVolts == 0.0 && load.historyAmps == 0.0) return 0.0;
    m_atRest = false;
    if (load.conductance != m_loadConductance)
    {
        // Só muda enquanto um botão gira.
        m_loadConductance = load.conductance;
        m_plateOhms = 1.0 / (1.0 / m_circuit.plateResistance
                             + m_circuit.plateDCConductance + load.conductance);
    }
    const double source = m_plateOhms * (m_restAmps
        + load.conductance * m_bias.plateVolts + load.historyAmps);
    // Palpite: a corrente segue na direção em que vinha. A solução não
    // depende dele, só o número de leituras da curva.
    const double guess = 2.0 * m_point.plateCurrentAmps - m_previousAmps;
    const auto next = solve(gridVolts, m_cathodeOhms, m_history, guess, source, m_plateOhms);
    if (!next.converged)
    {
        // Contenção explícita: conserva a última solução e o capacitor.
        // O próximo sample tenta novamente, sem propagar solução inválida.
        m_point.converged = false;
        return m_point.plateVolts - m_bias.plateVolts;
    }
    m_previousAmps = m_point.plateCurrentAmps;
    m_point = next;
    m_history = 2.0 * m_capConductance * m_point.cathodeVolts - m_history;
    return m_point.plateVolts - m_bias.plateVolts;
}
