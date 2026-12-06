#pragma once

#include "AudioModule.h"
#include "SmoothedValue.h"

// Rede de Tone do Tube Screamer depois da clipagem, com o op amp ideal.
class ScreamerTone : public AudioModule
{
public:
    ScreamerTone();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Ganho analógico da rede, em dB, na posição de Tone e frequência dadas.
    static double responseDb(double position, double hz);

    // Posição em que 4 kHz fica `db` abaixo de 220 Hz. Fora da faixa da
    // rede (de -16,6 a -1,7 dB), devolve o extremo mais próximo.
    static float positionForTrebleCut(double db);

private:
    void updateCoefficients(float position);

    SmoothedValue m_tone;
    double m_bilinearScale = 96000.0;
    double m_b0 = 1.0;
    double m_b1 = 0.0;
    double m_b2 = 0.0;
    double m_a1 = 0.0;
    double m_a2 = 0.0;
    double m_x1 = 0.0;
    double m_x2 = 0.0;
    double m_y1 = 0.0;
    double m_y2 = 0.0;
};
