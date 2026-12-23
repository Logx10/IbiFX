#pragma once

#include <cstdint>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Efeitos harmônicos de estúdio: Saturator e BitCrusher.
//
// ORIGEM
// Portados do SoundCraft (soundcraft-dsp/src/plugins/harmonic.rs, Saturator
// e LoFi, licença MIT, ver third_party/SOUNDCRAFT_DSP_LICENSE-MIT). Mesmas
// curvas, faixas e padrões; percentuais viraram 0..1. Os dois são mono: a
// cadeia usa uma cópia por canal depois de um efeito estéreo.
//
// SATURATOR
// Waveshaper de tanh normalizado: um pico de fundo de escala continua
// saindo perto do fundo de escala, então Drive aumenta harmônicos e
// densidade, não o volume. Asymmetry soma um viés antes da curva, o que
// entorta os dois semiciclos de forma diferente e cria harmônicos pares; o
// DC que isso gera sai num bloqueador de 10 Hz. Tone é um passa-baixas de um
// polo depois da curva (no máximo, desligado). Mix mistura com o seco e
// Output ajusta o nível final.
//
// BITCRUSHER
// Duas degradações digitais em série. Rate é um sample-and-hold: a cada
// 1/Rate segundo o sinal é capturado e segurado (decimação sem filtro, com o
// aliasing que dá o caráter). Bits arredonda a amostra capturada para um
// degrau de 2^(1−bits): 4 bits dão múltiplos de 1/8. Bits é contínuo, então
// dá para varrer entre resoluções. Noise soma chiado antes da quantização.
class Saturator : public AudioModule
{
public:
    Saturator();

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    void setTargets();
    void snapSmoothers();

    double m_sampleRate = 48000.0;
    // Bloqueador de DC (um polo, 10 Hz) e passa-baixas do Tone.
    float m_dcCoefficient = 0, m_dcX = 0, m_dcY = 0;
    float m_lowpass = 0, m_toneCoefficient = 0, m_appliedTone = -1;
    // Curva: valores derivados de drive e viés, recalculados quando mudam.
    float m_appliedDrive = -1, m_appliedBias = -1, m_biasTanh = 0, m_norm = 1;
    SmoothedValue m_drive, m_bias, m_tone, m_mix, m_output;
};

class BitCrusher : public AudioModule
{
public:
    BitCrusher();

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    void setTargets();
    void snapSmoothers();
    float noise();

    double m_sampleRate = 48000.0;
    float m_held = 0;
    double m_phase = 1.0;
    std::uint32_t m_random = 77;
    float m_step = 1, m_appliedBits = -1;
    SmoothedValue m_bits, m_rate, m_noise, m_mix;
};
