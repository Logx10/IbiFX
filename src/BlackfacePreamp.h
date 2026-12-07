#pragma once

#include "AmpToneNetwork.h"
#include "AudioModule.h"
#include "IronheartTriodeStage.h"
#include "Oversampler.h"

// Canal Normal do Twin Reverb AB763, da entrada à mistura antes da inversora.
class BlackfacePreamp : public AudioModule
{
public:
    static constexpr float kDefaultVolume = 0.4f;

    BlackfacePreamp();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    float processSample(float input);

    AmpToneNetwork m_tone;
    IronheartTriodeStage m_first, m_second;
    Oversampler m_oversampler;
    double m_internalRate = 0.0;
    double m_gridStep = 0.0, m_gridVoltage = 0.0;
    double m_couplingResistance = 0.0, m_outputConductance = 0.0;
    double m_couplingHistory = 0.0;
};
