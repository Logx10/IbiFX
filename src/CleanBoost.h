#pragma once

#include "AudioModule.h"
#include "Oversampler.h"
#include "SmoothedValue.h"

// Estágio não inversor do Micro Amp, com o limite de excursão do op amp.
class CleanBoost : public AudioModule
{
public:
    CleanBoost();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Converte ganho de tensão em banda média para posição do potenciômetro.
    static float positionForGain(float gain);

private:
    struct Rc
    {
        void configure(double rate, double timeConstant);
        double lowPass(double input);
        double highPass(double input) { return input - lowPass(input); }
        double coefficient = 0.0;
        double state = 0.0;
    };

    void updateGain(float position);
    float processSample(float input);

    Oversampler m_oversampler;
    SmoothedValue m_gain;
    double m_internalRate = 192000.0;
    double m_feedbackGain = 0.0;
    Rc m_input, m_gainLeg, m_feedback, m_opAmp, m_output;
};
