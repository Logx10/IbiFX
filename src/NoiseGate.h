#pragma once

#include "AudioModule.h"
#include "SmoothedValue.h"

// Supressor em série inspirado na malha de detecção e VCA do Boss NS-2.
//
// VOZ (parâmetro voice, fora do painel)
// 0 é a malha RC de antes. Ela só fecha se o ruído ficar uns 8 dB abaixo do Threshold
// de pico, e o Threshold útil cabe no começo do botão. 1 é um gate de verdade: segura o
// pico da nota, tem limiar de abrir e de fechar, e fecha por completo no tempo do
// Release. Nela os dois botões são posições: Threshold vai de -70 a -15 dBFS e Release de
// 10 a 1000 ms, por igual no curso. Ausente, vale 0: o som de antes.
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
    bool gated() const { return m_parameters[2].value() >= 0.5f; }
    void processGated(std::vector<float>& buffer);

    double m_sampleRate = 44100.0;
    float m_detectorLow = 0.0f;
    float m_controlVoltage = 0.0f;
    float m_detectorPole = 1.0f;
    float m_chargeCoeff = 1.0f;
    SmoothedValue m_threshold;

    float m_treblePole = 1.0f, m_trebleLow = 0.0f;
    float m_envelopeFall = 1.0f, m_openCoeff = 1.0f;
    float m_envelope = 0.0f, m_gain = 0.0f;
    int m_holdSamples = 0, m_hold = 0;
    bool m_open = false;
};
