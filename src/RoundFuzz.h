#pragma once

#include <array>

#include "AudioModule.h"
#include "Oversampler.h"
#include "SmoothedValue.h"

// Fuzz Face de germânio com os dois transistores acoplados por realimentação.
class RoundFuzz : public AudioModule
{
public:
    RoundFuzz();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    using Voltages = std::array<double, 4>;
    using Matrix = std::array<Voltages, 4>;

    struct Network
    {
        double sourceConductance = 0.0;
        double sourceVoltage = 0.0;
        double emitterConductance = 0.0;
        double emitterVoltage = 0.0;
        double tapDenominator = 0.0;
        double tapSource = 0.0;
    };

    void updateFuzz(float position);
    void updateBias(float position);
    float processSample(float input);
    double tapVoltage(const Network& network, double collector) const;
    bool solve(Voltages& nodes, const Network& network, int maxIterations) const;
    static bool solveLinear(Matrix& matrix, Voltages& residual);
    static void addTransistor(const Voltages& nodes, Voltages& residual, Matrix& matrix,
                              std::size_t base, std::size_t collector, std::size_t emitter);

    Oversampler m_oversampler;
    SmoothedValue m_fuzz, m_bias, m_level;
    Voltages m_nodes{};
    double m_inputCapResistance = 0.0;
    double m_bypassCapConductance = 0.0;
    double m_outputCapResistance = 0.0;
    double m_inputConductance = 0.0;
    double m_outputConductance = 0.0;
    double m_emitterConductance = 0.0;
    double m_emitterDivider = 0.0;
    double m_wiperImpedance = 0.0;
    double m_emitterBottom = 0.0;
    double m_collectorConductance = 0.0;
    double m_inputCap = 0.0, m_bypassCap = 0.0, m_outputCap = 0.0;
    float m_previousOutput = 0.0f;
};
