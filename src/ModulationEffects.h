#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Ring Modulator: modulação em anel, modulação de frequência e ressonadores
// de pente, com a frequência movida por LFO, envelope ou sample & hold.
//
// ORIGEM
// Portado do SoundCraft (soundcraft-guitar/crates/dsp/src/plugins/
// modulation.rs, RingMod; licença MIT, ver
// third_party/SOUNDCRAFT_DSP_LICENSE-MIT). O original processa cada canal com
// a mesma portadora; aqui o módulo é mono e a cadeia clona por canal.
//
// OS QUATRO MODOS (parâmetro mode)
//   0 Ring           multiplica a entrada por uma senoide na frequência:
//                    um seno de f0 vira f0 − f e f0 + f, sem a original.
//   1 Frequency Mod  lê a entrada por um atraso que a portadora balança em
//                    ±1 ms: vibrato em taxa de áudio.
//   2 Resonator +    pente com realimentação positiva após um período da
//   3 Resonator −    frequência (ou negativa: sobe uma oitava e soa oco).
//                    A saída é escalada por 1 − resonance, então o pico do
//                    pente fica em ganho unitário.
//
// A MODULAÇÃO (source, rate, depth)
// Em depth 1 a frequência anda até duas oitavas para cada lado. O LFO é uma
// senoide; o envelope (ataque 5 ms, release 100 ms) só empurra para cima;
// o sample & hold sorteia um valor novo a cada período de rate, com a mesma
// sequência depois de cada reset().
//
// Trocar de modo limpa a linha de atraso, que guardava o estado do modo
// anterior. Frequência, resonance, depth e mix andam em rampa de 20 ms.
class RingModulator : public AudioModule
{
public:
    RingModulator();

    const char* name() const override;
    double tailSilenceSeconds() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    int choice(std::size_t index, int count) const;
    void push(float x);
    float readCubic(float delay) const;
    float nextNoise();

    double m_sampleRate = 48000.0;
    // Linha de atraso em anel com tamanho potência de dois.
    std::vector<float> m_line;
    std::size_t m_mask = 0, m_write = 0;
    double m_lfoPhase = 0.0, m_carrierPhase = 0.0;
    std::uint32_t m_noise = 0;
    float m_envelope = 0.0f, m_envAttack = 0.0f, m_envRelease = 0.0f;
    float m_held = 0.0f;
    std::size_t m_holdLeft = 0;
    int m_lastMode = 0;
    SmoothedValue m_frequency, m_resonance, m_depth, m_mix;
};
