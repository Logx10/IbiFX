#pragma once

#include <array>

#include "AudioModule.h"
#include "Oversampler.h"
#include "SmoothedValue.h"

// Estágio de ganho com realimentação do RAT2 LM308, seguido pelos diodos.
class RodentDrive : public AudioModule
{
public:
    RodentDrive();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    void updateFeedback(float position);
    float processOversampled(float input);

    Oversampler m_oversampler;
    SmoothedValue m_distortion;
    double m_inputCoefficient = 0.0;
    double m_inputLow = 0.0;
    double m_opAmpStep = 0.0;
    double m_slewStep = 0.0;
    double m_output = 0.0;
    std::array<double, 2> m_branchConductance{};
    std::array<double, 2> m_branchStep{};
    std::array<double, 2> m_branchVoltage{};
    double m_feedbackCapConductance = 0.0;
    double m_feedbackVoltage = 0.0;
    double m_feedbackConductance = 0.0;
    double m_nodeResistance = 0.0;
    double m_opAmpDenominator = 0.0;
};
