#pragma once

#include <array>

#include "AudioModule.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"

// Estágio de ganho com realimentação do RAT2 LM308, seguido pelos diodos.
//
// VOZ (parâmetro voice, fora do painel)
// 0 é a rede do esquema. 1 é a voz ajustada por medição: o Distortion sobe em dB por
// igual do começo ao fim, o ganho é o mesmo em toda a faixa e o grave entra mais
// cheio conforme o Distortion abre. Ausente, vale 0: o som de antes.
class RodentDrive : public OversampledModule
{
public:
    RodentDrive();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    bool voiced() const { return m_parameters[1].value() >= 0.5f; }
    void prepareNetwork();
    void updateFeedback(float position);
    float processOversampled(float input);

    SmoothedValue m_distortion;
    bool m_voiced = false;
    double m_internalRate = 0.0;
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
