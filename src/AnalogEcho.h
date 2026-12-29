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
//
// A voz 1 segue a resposta medida de dois ecos analógicos de referência, que
// usam os mesmos filtros. No lugar do corte seco em 3 kHz, dois polos suaves
// (1,84 e 4,83 kHz) deixam passar um resto de brilho na primeira repetição. A
// volta tem mais um polo em 4,04 kHz e um passa-alta em 28 Hz, então cada
// repetição perde agudo e um pouco de grave. O ganho do laço passa de 1 com
// Feedback acima de 0,85, e o eco cresce sozinho até a saturação, como num
// pedal de BBD com o Repeat no máximo.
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

    struct OnePole
    {
        double g = 0.0, state = 0.0;
        void setFrequency(double hz, double sampleRate);
        double lowPass(double input);
    };
    int m_voice = 0;
    OnePole m_echoLow, m_echoHigh, m_loopHigh, m_loopHighPass;
    SmoothedValue m_feedback, m_mix;
};
