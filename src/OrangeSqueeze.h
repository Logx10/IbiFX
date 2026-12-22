#pragma once

#include "AudioModule.h"
#include "Oversampler.h"
#include "SmoothedValue.h"

// MXR Dyna Comp com CA3080: buffer de entrada, OTA com pré-ênfase na
// entrada e de-ênfase na carga, divisor de fase e detector de onda completa
// que descarrega o capacitor de envelope e reduz a corrente Iabc do OTA.
class OrangeSqueeze : public AudioModule
{
public:
    static constexpr float kDefaultSensitivity = 0.5f;
    static constexpr float kDefaultOutput = 0.85f;

    OrangeSqueeze();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    // O oversampling fixo de 4× atrasa o sinal; a cadeia compensa nos
    // caminhos paralelos (docs/latency-compensation.md).
    std::size_t latencySamples() const override { return m_oversampler.latencySamples(); }

    // Fração do sinal do emissor do divisor de fase entregue no jack.
    static double outputFraction(float position);
    // Posição de Output que entrega `ratio` vezes o nível do padrão.
    static float outputPositionForRatio(double ratio);

private:
    struct Rc
    {
        void configure(double rate, double timeConstant);
        double lowPass(double input);
        double highPass(double input) { return input - lowPass(input); }
        double coefficient = 0.0;
        double state = 0.0;
    };

    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;
        double process(double input);
    };

    // Base de um transistor retificador: capacitor de acoplamento, 1 MΩ,
    // diodo de proteção e junção base-emissor.
    struct Rectifier
    {
        double sourceResistance = 0.0;
        double capVoltage = 0.0;
        double base = 0.0;
        double baseCurrent = 0.0;
        double branchCurrent = 0.0;
        void solve(double source, double step, double capacitance);
    };

    void updateSensitivity(float position);
    void updateBias(int iterations);
    float processSample(float input);

    Oversampler m_oversampler;
    SmoothedValue m_sensitivity, m_output;
    double m_step = 1.0 / 192000.0;
    Rc m_inputCoupling, m_bufferCoupling, m_otaLoad, m_outputCoupling;
    Biquad m_otaInput;
    Rectifier m_collectorSide, m_emitterSide;
    double m_envelope = 9.0;
    double m_bias = 0.0;
    double m_biasResistance = 0.0;
    double m_outputFraction = 0.0;
};
