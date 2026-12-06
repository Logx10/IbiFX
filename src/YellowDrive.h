#pragma once

#include <array>

#include "AudioModule.h"
#include "Oversampler.h"
#include "SmoothedValue.h"

// Estágios de clipagem e Tone do SD-1 com amplificadores operacionais ideais.
class YellowDrive : public AudioModule
{
public:
    YellowDrive();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    void updateTone(float position);
    float processDrive(float sample, double feedbackConductance);
    double processTone(double sample);

    double m_rate = 48000.0;
    double m_inputCoefficient = 0.0;
    double m_couplingCoefficient = 0.0;
    double m_outputCoefficient = 0.0;
    double m_legConductance = 0.0;
    double m_legCapResistance = 0.0;
    double m_inputLow = 0.0;
    double m_couplingLow = 0.0;
    double m_outputLow = 0.0;
    double m_legState = 0.0;

    Oversampler m_oversampler;
    SmoothedValue m_drive, m_tone;
    std::array<double, 4> m_b{};
    std::array<double, 3> m_a{}, m_x{}, m_y{};
};
