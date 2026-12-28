#pragma once

#include "AudioModule.h"
#include "SmoothedValue.h"

// Rede passiva do Filter do RAT: potenciometro de 100 kOhm em serie com
// 1,5 kOhm e capacitor de 3,3 nF para terra. Posicao 0 = aberto;
// posicao 1 = agudos cortados. O taper de 10% no meio e uma estimativa.
// Com taper = 1 o curso e linear, ajustado por medicao; ausente, vale 0.
class RodentFilter : public AudioModule
{
public:
    RodentFilter();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    void updateCoefficients(float position);

    SmoothedValue m_position;
    double m_sampleRate = 48000.0;
    double m_b = 0.0;
    double m_a = 0.0;
    double m_previousInput = 0.0;
    double m_previousOutput = 0.0;
};
