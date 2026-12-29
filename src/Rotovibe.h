#pragma once

#include <array>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"
#include "VoiceFilter.h"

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
//
// O parâmetro interno voice escolhe o modelo. Zero, o padrão, é o descrito
// acima. Um segue uma referência medida: os quatro estágios só giram a fase, a
// lâmpada é o seno do LFO passado por uma curva que satura, sem atraso, e a cor
// vem de um filtro fixo por modo, com realce entre 1 e 2 kHz. A prancha anda por
// igual, de 0,3 a 8 Hz.
class Rotovibe : public AudioModule
{
public:
    Rotovibe();

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Velocidade do LFO, em Hz, na posição da prancha (0,3 a 7,6 Hz).
    static double rateForPosition(float position, int voice = 0);

private:
    struct Stage
    {
        float previousInput = 0.0f;
        float previousOutput = 0.0f;
        // Coeficientes normalizados e o passo por amostra até o próximo alvo.
        float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f;
        float stepB0 = 0.0f, stepB1 = 0.0f, stepA1 = 0.0f;
    };

    // Estágio só de fase da voz 1: y = c·(x − y₁) + x₁.
    struct PhaseStage
    {
        float input = 0.0f, output = 0.0f;
        float coefficient = 0.0f, step = 0.0f;
    };

    // Cor fixa de um modo: sino e prateleira de primeira ordem.
    struct Tone
    {
        VoiceFilter bell;
        double b0 = 1.0, b1 = 0.0, a1 = 0.0, state = 0.0;

        void prepare(double level, double bellHz, double bellDb, double q, double shelfHz, double shelfDb,
                     double sampleRate);
        void reset();
        float process(float input);
    };

    int voice() const;
    std::array<float, 4> phaseCoefficients(double lfo) const;
    void processMeasured(std::vector<float>& buffer);

    void targetCoefficients(double light, std::array<std::array<float, 3>, 4>& out) const;

    double m_sampleRate = 44100.0;
    double m_phase = 0.0;
    double m_light = 0.0;
    std::array<Stage, 4> m_stages{};
    std::array<PhaseStage, 4> m_phaseStages{};
    Tone m_chorusTone, m_vibratoTone;
    double m_stageWarp = 0.0;
    int m_samplesUntilUpdate = 0;
    SmoothedValue m_rate;
    SmoothedValue m_intensity;
    SmoothedValue m_wetMix;
};
