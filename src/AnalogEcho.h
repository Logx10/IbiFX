#pragma once

#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Eco de BBD no espírito do Boss DM-2. Num delay de BBD o atraso é o número
// de estágios dividido pelo dobro do clock: no DM-2, 4096 estágios dão 20 ms
// com 102 kHz e 300 ms com 6,8 kHz. Como o chip amostra devagar nos atrasos
// longos, filtros fixos perto de 3 kHz ficam antes e depois dele, e cada
// repetição passa pelos dois: o eco escurece a cada volta. Girar Time muda
// o clock, então o atraso desliza e a cauda muda de afinação em vez de
// estalar. O compander e o próprio BBD saturam suavemente a realimentação.
class AnalogEcho : public AudioModule
{
public:
    AnalogEcho();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;
        double process(double input);
    };

    double m_sampleRate = 48000.0;
    std::vector<float> m_line;
    std::size_t m_writePosition = 0;
    double m_delaySamples = 0.0;
    double m_glide = 0.0;
    Biquad m_antiAlias, m_reconstruction;
    SmoothedValue m_feedback, m_mix;
};
