#pragma once

#include "AmpToneNetwork.h"
#include "AudioModule.h"
#include "IronheartTriodeStage.h"
#include "OversampledModule.h"

// Canal Normal do Twin Reverb AB763, da entrada à mistura antes da inversora.
// A chave Bright liga 120 pF por cima do Volume.
class BlackfacePreamp : public OversampledModule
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
    double m_internalRate = 0.0;
    double m_gridStep = 0.0, m_gridVoltage = 0.0;
    double m_couplingResistance = 0.0, m_outputConductance = 0.0;
    double m_couplingHistory = 0.0;
};
