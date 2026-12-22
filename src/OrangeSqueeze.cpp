#include "OrangeSqueeze.h"

#include <algorithm>
#include <cmath>

namespace
{
// Valores do Dyna Comp com CA3080, na numeração da análise da ElectroSmash.
constexpr double kSupply = 9.0;
constexpr double kInputTimeConstant = 10e-9 * 500000.0; // C1 com R2 ‖ entrada do seguidor
constexpr double kBufferTimeConstant = 1e-6 * 1e6;      // C2 com R4
constexpr double kTrimmer = 2000.0;
constexpr double kPlusBias = 1e6;     // R6
constexpr double kPlusFilterR = 15000.0; // R7
constexpr double kPlusFilterC = 10e-9;   // C4
constexpr double kPlusBlocking = 1e-6;   // C3
constexpr double kThermalVoltage = 0.02585;
constexpr double kOtaLoad = 150000.0;  // R8
constexpr double kOtaLoadCap = 1e-9;   // C5
constexpr double kRectifierCap = 10e-9; // C6 e C7
constexpr double kRectifierBias = 1e6;  // R11 e R12
constexpr double kCollectorSource = 10000.0; // R9
// Saída do emissor do seguidor: R8/(β+1) mais re em cerca de 0,19 mA.
constexpr double kEmitterSource = 640.0;
constexpr double kEnvelopeResistor = 150000.0; // R13
constexpr double kEnvelopeCap = 10e-6;         // C8
constexpr double kBiasResistor = 27000.0;      // R17
constexpr double kSensitivityPot = 500000.0;   // RV1
constexpr double kOutputSeries = 10000.0;      // R14
constexpr double kOutputPot = 50000.0;         // RV2
constexpr double kOutputCoupling = 50e-9;      // C9
constexpr double kBeta = 300.0;
constexpr double kTransistorIs = 6.734e-15;
constexpr double kDiodeIs = 2.52e-9;
constexpr double kDiodeN = 1.752;
constexpr double kBiasJunctionIs = 1e-14;
// O seguidor do divisor de fase corta a 0 V no emissor (base em 0,6 V) e
// satura com 0,2 V entre coletor e emissor. Valores relativos ao repouso.
constexpr double kEmitterRest = 2.54 - 0.6;
constexpr double kSwingDown = kEmitterRest;
constexpr double kSwingUp = (kSupply - 0.2) / 2.0 - kEmitterRest;
constexpr double kKnee = 0.15;
constexpr double kNodeLow = -2.3;
constexpr double kNodeHigh = 2.6;
constexpr double kSaturationKnee = 0.1;

double limitSide(double magnitude, double limit)
{
    const double onset = limit - kKnee;
    if (magnitude <= onset) return magnitude;
    const double over = std::min(magnitude - onset, 2.0 * kKnee);
    return onset + over * (1.0 - over / (4.0 * kKnee));
}

double limitSwing(double input)
{
    return input >= 0.0 ? limitSide(input, kSwingUp) : -limitSide(-input, kSwingDown);
}

double clampedExp(double exponent)
{
    return std::exp(std::min(exponent, 60.0));
}
}

OrangeSqueeze::OrangeSqueeze()
{
    m_parameters.emplace_back("sensitivity", "Sensitivity", 0.0f, 1.0f, kDefaultSensitivity);
    m_parameters.emplace_back("output", "Output", 0.0f, 1.0f, kDefaultOutput);
    prepare(48000.0, 0);
}

const char* OrangeSqueeze::name() const
{
    return "OrangeSqueeze";
}

double OrangeSqueeze::outputFraction(float position)
{
    // Potenciômetro de 50 kΩ log, aproximado com 10% da resistência no meio.
    const double p = std::clamp(std::isfinite(position) ? static_cast<double>(position) : 0.0, 0.0, 1.0);
    const double taper = std::expm1(std::log(81.0) * p) / 80.0;
    return taper * kOutputPot / (kOutputSeries + kOutputPot);
}

float OrangeSqueeze::outputPositionForRatio(double ratio)
{
    const double base = std::expm1(std::log(81.0) * kDefaultOutput) / 80.0;
    const double taper = std::clamp(std::isfinite(ratio) ? ratio * base : base, 0.0, 1.0);
    return static_cast<float>(std::log1p(80.0 * taper) / std::log(81.0));
}

void OrangeSqueeze::Rc::configure(double rate, double timeConstant)
{
    coefficient = 1.0 / (1.0 + 2.0 * rate * timeConstant);
}

double OrangeSqueeze::Rc::lowPass(double input)
{
    const double change = coefficient * (input - state);
    const double output = state + change;
    state = output + change;
    return output;
}

double OrangeSqueeze::Biquad::process(double input)
{
    const double output = b0 * input + z1;
    z1 = b1 * input - a1 * output + z2;
    z2 = b2 * input - a2 * output;
    return output;
}

void OrangeSqueeze::Rectifier::solve(double source, double step, double capacitance)
{
    // Euler implícito no capacitor: a fonte vê um resistor equivalente.
    const double resistance = sourceResistance + step / capacitance;
    const double drive = source - capVoltage;
    const auto finish = [&](double v, double transistor) {
        base = v;
        baseCurrent = std::max(0.0, transistor);
        branchCurrent = (drive - v) / resistance;
        capVoltage += step * branchCurrent / capacitance;
    };

    // Entre -0,15 V e 0,45 V as duas junções conduzem menos de 20 nA e o
    // nó segue o divisor linear com erro abaixo de 0,3 mV.
    const double linear = drive * kRectifierBias / (resistance + kRectifierBias);
    if (linear > -0.15 && linear < 0.45)
    {
        finish(linear, 0.0);
        return;
    }

    constexpr double diodeVt = kDiodeN * kThermalVoltage;
    double low = std::min(0.0, drive);
    double high = std::max(0.0, drive);
    double v = std::clamp(base, low, high);
    double transistor = 0.0;
    for (int iteration = 0; iteration < 30; ++iteration)
    {
        // Só uma das junções importa em cada lado de 0 V.
        double f = (drive - v) / resistance - v / kRectifierBias;
        double slope = -1.0 / resistance - 1.0 / kRectifierBias;
        transistor = 0.0;
        if (v > 0.2)
        {
            const double eb = clampedExp(v / kThermalVoltage);
            transistor = kTransistorIs / kBeta * (eb - 1.0);
            f -= transistor + kDiodeIs;
            slope -= kTransistorIs / kBeta * eb / kThermalVoltage;
        }
        else
        {
            const double ed = clampedExp(-v / diodeVt);
            f += kDiodeIs * (ed - 1.0);
            slope -= kDiodeIs * ed / diodeVt;
        }
        if (f > 0.0) low = v; else high = v;
        double next = v - f / slope;
        if (!(next > low && next < high)) next = 0.5 * (low + high);
        const bool done = std::abs(next - v) < 1e-7;
        v = next;
        if (done) break;
    }
    finish(v, v > 0.2 ? kTransistorIs / kBeta * (clampedExp(v / kThermalVoltage) - 1.0) : 0.0);
}

void OrangeSqueeze::prepare(double sampleRate, int /*blockSize*/)
{
    const double rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 48000.0;
    const double internalRate = rate * m_oversampler.factor();
    m_step = 1.0 / internalRate;
    m_inputCoupling.configure(internalRate, kInputTimeConstant);
    m_bufferCoupling.configure(internalRate, kBufferTimeConstant);
    m_otaLoad.configure(internalRate, kOtaLoad * kOtaLoadCap);
    m_outputCoupling.configure(internalRate, (kOutputSeries + kOutputPot) * kOutputCoupling);

    // A entrada − recebe o sinal; a + recebe o mesmo sinal pelo trimmer e
    // pela rede R6, R7‖C4 e C3. O OTA vê a diferença:
    //   Vd/Vin = Rt (R6 Da + Na) / (Rt (R6 Da + Na) + R6 Na)
    // com Na = 1 + s R7 (C3 + C4) e Da = s C3 (1 + s R7 C4).
    const double cSum = kPlusBlocking + kPlusFilterC;
    const double n2 = kTrimmer * kPlusBias * kPlusBlocking * kPlusFilterR * kPlusFilterC;
    const double n1 = kTrimmer * (kPlusBias * kPlusBlocking + kPlusFilterR * cSum);
    const double n0 = kTrimmer;
    const double d2 = n2;
    const double d1 = n1 + kPlusBias * kPlusFilterR * cSum;
    const double d0 = kTrimmer + kPlusBias;
    const double k = 2.0 * internalRate;
    const double norm = d2 * k * k + d1 * k + d0;
    m_otaInput.b0 = (n2 * k * k + n1 * k + n0) / norm;
    m_otaInput.b1 = (2.0 * n0 - 2.0 * n2 * k * k) / norm;
    m_otaInput.b2 = (n2 * k * k - n1 * k + n0) / norm;
    m_otaInput.a1 = (2.0 * d0 - 2.0 * d2 * k * k) / norm;
    m_otaInput.a2 = (d2 * k * k - d1 * k + d0) / norm;

    m_collectorSide.sourceResistance = kCollectorSource;
    m_emitterSide.sourceResistance = kEmitterSource;
    m_sensitivity.prepare(rate, kDefaultRampSeconds, m_parameters[0].defaultValue());
    m_output.prepare(rate, kDefaultRampSeconds, m_parameters[1].defaultValue());
    reset();
}

void OrangeSqueeze::reset()
{
    const auto value = [this](std::size_t index) {
        const auto& parameter = m_parameters[index];
        const float current = parameter.value();
        return std::isfinite(current) ? current : parameter.defaultValue();
    };
    m_sensitivity.snapTo(value(0));
    m_output.snapTo(value(1));
    m_outputFraction = outputFraction(m_output.current());
    updateSensitivity(m_sensitivity.current());
    m_inputCoupling.state = m_bufferCoupling.state = m_otaLoad.state = m_outputCoupling.state = 0.0;
    m_otaInput.z1 = m_otaInput.z2 = 0.0;
    for (Rectifier* side : {&m_collectorSide, &m_emitterSide})
        side->capVoltage = side->base = side->baseCurrent = side->branchCurrent = 0.0;

    // Repouso sem sinal: C8 carregado por R13, descontada a base de Q5.
    m_envelope = kSupply;
    m_bias = 0.0;
    for (int i = 0; i < 8; ++i)
    {
        updateBias(8);
        m_envelope = kSupply - kEnvelopeResistor * m_bias / kBeta;
    }
    m_oversampler.reset();
}

void OrangeSqueeze::updateSensitivity(float position)
{
    // RV1 linear em reostato: no máximo resta só R17.
    const double p = std::clamp(static_cast<double>(position), 0.0, 1.0);
    m_biasResistance = kBiasResistor + kSensitivityPot * (1.0 - p);
}

void OrangeSqueeze::updateBias(int iterations)
{
    // Emissor de Q5 e entrada de polarização do CA3080: duas junções em
    // série com RV1 e R17. Resolve Ve = 2 Vt ln(1 + I/Is) + I R.
    if (m_envelope <= 0.0)
    {
        m_bias = 0.0;
        return;
    }
    double current = std::max(m_bias, 1e-12);
    for (int iteration = 0; iteration < iterations; ++iteration)
    {
        const double drop = 2.0 * kThermalVoltage * std::log1p(current / kBiasJunctionIs);
        const double f = m_envelope - drop - current * m_biasResistance;
        const double slope = -2.0 * kThermalVoltage / (current + kBiasJunctionIs) - m_biasResistance;
        const double next = current - f / slope;
        current = next > 0.1 * current ? next : 0.1 * current;
    }
    m_bias = current;
}

float OrangeSqueeze::processSample(float input)
{
    const double buffered = m_bufferCoupling.highPass(m_inputCoupling.highPass(input));
    const double difference = m_otaInput.process(buffered);
    const double current = m_bias * std::tanh(difference / (2.0 * kThermalVoltage));

    double node = m_otaLoad.lowPass(kOtaLoad * current);
    if (node > kNodeHigh || node < kNodeLow)
    {
        node = std::clamp(node, kNodeLow, kNodeHigh);
        m_otaLoad.state = std::clamp(m_otaLoad.state, kNodeLow, kNodeHigh);
    }

    const double emitter = limitSwing(node);
    m_collectorSide.solve(-emitter, m_step, kRectifierCap);
    m_emitterSide.solve(emitter, m_step, kRectifierCap);

    // C8 carrega por R13 e descarrega pelos coletores de Q3 e Q4. A
    // saturação dos dois perto de 0 V é aproximada por Ve/(Ve + 0,1 V).
    const double gain = m_step / kEnvelopeCap;
    const double pull = kBeta * (m_collectorSide.baseCurrent + m_emitterSide.baseCurrent);
    const double a = m_envelope + gain * (kSupply / kEnvelopeResistor - m_bias / kBeta);
    const double b = 1.0 + gain / kEnvelopeResistor;
    if (a <= 0.0)
        m_envelope = 0.0;
    else
    {
        // Raiz positiva de b Ve² + linear Ve − a Vk = 0, na forma estável.
        const double linear = b * kSaturationKnee - a + gain * pull;
        const double root = std::sqrt(linear * linear + 4.0 * b * a * kSaturationKnee);
        m_envelope = linear <= 0.0 ? (root - linear) / (2.0 * b)
                                   : 2.0 * a * kSaturationKnee / (linear + root);
    }
    // C8 varia pouco entre sub-amostras: uma iteração de Newton acompanha.
    updateBias(1);

    const double out = emitter - kEmitterSource * m_emitterSide.branchCurrent;
    return static_cast<float>(m_outputCoupling.highPass(out));
}

void OrangeSqueeze::process(std::vector<float>& buffer)
{
    const auto value = [this](std::size_t index) {
        const auto& parameter = m_parameters[index];
        const float current = parameter.value();
        return std::isfinite(current) ? current : parameter.defaultValue();
    };
    m_sensitivity.setTarget(value(0));
    m_output.setTarget(value(1));
    for (float& sample : buffer)
    {
        if (m_sensitivity.isSmoothing()) updateSensitivity(m_sensitivity.nextValue());
        if (m_output.isSmoothing()) m_outputFraction = outputFraction(m_output.nextValue());
        const float shaped = m_oversampler.process(std::isfinite(sample) ? sample : 0.0f,
                                                   [this](float in) { return processSample(in); });
        sample = static_cast<float>(m_outputFraction * shaped);
    }
}
