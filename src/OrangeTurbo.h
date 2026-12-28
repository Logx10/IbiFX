#pragma once

#include "AudioModule.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"

class OrangeTurbo : public OversampledModule
{
public:
    OrangeTurbo();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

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
        void configure(double rate, double n0, double n1, double n2, double d1, double d2);
        double process(double input);
        double b0 = 0.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    };

    struct FirstOrder
    {
        void configure(double rate, double n0, double n1, double d1);
        double process(double input);
        double b0 = 0.0, b1 = 0.0, a1 = 0.0;
        double x1 = 0.0, y1 = 0.0;
    };

    bool gradual() const { return m_parameters[4].value() >= 0.5f; }
    void updateDistortion(float value);
    void updateTone(float value);
    float processDrive(float input, double mode);

    double m_rate = 48000.0;
    bool m_gradual = false;
    double m_feedbackGain = 0.0;
    SmoothedValue m_distortion, m_tone, m_mode, m_level;
    Rc m_input, m_booster, m_modeOneInput, m_modeTwoBright, m_modeTwoCoupling;
    Rc m_feedbackBass, m_feedbackDiodes, m_feedbackCap, m_coupling, m_outputTreble;
    Biquad m_modeTwoPeak, m_modeOneNotch;
    FirstOrder m_toneStage, m_outputShelf;
};
