#pragma once

#include <array>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Uni-Vibe com prancha de velocidade, no modelo de Darabundit, Wedelich e
// Bischoff (DAFx 2019). Quatro estágios de fase com capacitores diferentes
// (15 nF, 220 nF, 470 pF e 4,7 nF) espalham os cortes por várias oitavas.
// Cada estágio é um divisor entre o lado invertido (ganho β) e o não
// invertido (ganho α, pelo capacitor de bloqueio): com α ≠ β e o bloqueio
// finito, a resposta vira uma prateleira de agudos em vez de um all-pass.
// Os LDRs dos quatro estágios recebem a luz de uma lâmpada só; a luz segue o
// LFO senoidal escalado por Intensity, acendendo mais rápido do que apaga.
// Chorus mistura sinal direto e filtrado meio a meio; Vibrato entrega só o
// filtrado. A prancha controla a velocidade do LFO.
class Rotovibe : public AudioModule
{
public:
    Rotovibe();

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Velocidade do LFO, em Hz, na posição da prancha (0,3 a 7,6 Hz).
    static double rateForPosition(float position);

private:
    struct Stage
    {
        float previousInput = 0.0f;
        float previousOutput = 0.0f;
        // Coeficientes normalizados e o passo por amostra até o próximo alvo.
        float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f;
        float stepB0 = 0.0f, stepB1 = 0.0f, stepA1 = 0.0f;
    };

    void targetCoefficients(double light, std::array<std::array<float, 3>, 4>& out) const;

    double m_sampleRate = 44100.0;
    double m_phase = 0.0;
    double m_light = 0.0;
    std::array<Stage, 4> m_stages{};
    int m_samplesUntilUpdate = 0;
    SmoothedValue m_rate;
    SmoothedValue m_intensity;
    SmoothedValue m_wetMix;
};
