#pragma once

#include "AudioModule.h"
#include "CircuitMath.h"
#include "Oversampler.h"
#include "SmoothedValue.h"

class BakersfieldFuzz : public AudioModule
{
public:
    static constexpr float kDefaultVolume = 0.75f;
    BakersfieldFuzz();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    static bool solve(circuit::Voltages& nodes, const circuit::Matrix& linear,
                      const circuit::Voltages& source, int maxIterations);
    void updateDepth(float position);
    float processSample(float input);

    Oversampler m_oversampler;
    SmoothedValue m_depth, m_volume;
    circuit::Matrix m_linear{};
    circuit::Voltages m_nodes{};
    double m_inputConductance = 0.0, m_inputStep = 0.0;
    double m_interstageConductance = 0.0, m_mixCapResistance = 0.0;
    double m_mixConductance1 = 0.0, m_mixConductance2 = 0.0;
    double m_mixWeight1 = 0.0, m_mixWeight2 = 0.0;
    double m_mixSelf1 = 0.0, m_mixSelf2 = 0.0, m_mixCross = 0.0;
    double m_inputCap = 0.0, m_interstageCap = 0.0;
    double m_firstOutputCap = 0.0, m_secondOutputCap = 0.0;
    float m_lastOutput = 0.0f;
};
