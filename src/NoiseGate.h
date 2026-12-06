#pragma once

#include "AudioModule.h"
#include "SmoothedValue.h"

// Supressor em série inspirado na malha de detecção e VCA do Boss NS-2.
class NoiseGate : public AudioModule
{
public:
    NoiseGate();

    // Nível de referência do detector, em amplitude digital.
    void setThreshold(float newThreshold);
    float threshold() const;

    // Ajuste nominal de Decay em segundos, na faixa já usada pelos presets.
    void setRelease(float seconds);
    float release() const;

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    double m_sampleRate = 44100.0;
    float m_detectorLow = 0.0f;
    float m_controlVoltage = 0.0f;
    float m_detectorPole = 1.0f;
    float m_chargeCoeff = 1.0f;
    SmoothedValue m_threshold;
};
