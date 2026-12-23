#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// PlateReverb — reverb de placa estéreo, denso e brilhante.
//
// ORIGEM
// Portado do SoundCraft (soundcraft-dsp/src/plugins/reverb.rs, variante
// Plate, licença MIT, ver third_party/SOUNDCRAFT_DSP_LICENSE-MIT). Mesmos
// tempos de linha, difusores, modulação, faixas e padrões.
//
// COMO FUNCIONA
//   pré-atraso -> 4 allpass de difusão (por lado) -> FDN de 8 linhas -> low cut
//
// A rede de realimentação (FDN) tem 8 linhas curtas (13 a 40 ms, vezes o
// Size). A cada amostra, a saída de cada linha passa por um passa-baixas de
// um polo (Damping), recebe o ganho que dá o RT60 pedido para o comprimento
// dela (10^(-3·t/RT60)) e o vetor das 8 é misturado por uma Hadamard
// normalizada: matriz ortogonal, que espalha a energia sem criar nem perder.
// Linhas pares recebem a entrada esquerda, ímpares a direita. Metade das
// linhas tem o comprimento modulado por um LFO lento (0,4 ms, 1,1 Hz), o que
// desfaz o timbre metálico.
//
// ESTÉREO SEM CANCELAR
// L e R saem de linhas diferentes da rede (pares e ímpares), então são
// caudas descorrelacionadas, nunca um lado com a polaridade do outro
// invertida. O Width interpola entre (L, R) e a média deles: em 0 os dois
// lados ficam iguais; a soma mono (L+R)/2 é a mesma em qualquer Width.
// process() mono entrega essa média.
//
// SEM ESTALO
// Todo parâmetro passa por rampa. Os que mudam coeficientes (Decay, Size,
// Damping, Low Cut) recalculam a cada 32 amostras durante a rampa; Size e
// Pre-Delay movem a leitura das linhas amostra a amostra.
class PlateReverb : public AudioModule
{
public:
    PlateReverb();

    const char* name() const override;
    bool isStereo() const override { return true; }
    // Janela de silêncio para encerrar a cauda: cobre o pré-atraso e a volta
    // mais longa da rede, os únicos trechos mudos de uma cauda viva.
    double tailSilenceSeconds() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

    static constexpr std::size_t kLines = 8;
    static constexpr std::size_t kDiffusers = 4;

private:
    // Anel com tamanho potência de dois e leitura interpolada.
    struct DelayLine
    {
        std::vector<float> buffer;
        std::size_t mask = 0, pos = 0;
        void allocate(std::size_t maxDelay);
        void clear();
        void push(float x);
        float tap(std::size_t d) const;
        float read(float d) const;  // d = 1 é a última amostra escrita
    };
    // Allpass de Schroeder com atraso fixo.
    struct Allpass
    {
        std::vector<float> buffer;
        std::size_t pos = 0;
        float process(float x, float g);
    };
    // Passa-altas de 2ª ordem (RBJ), forma transposta II.
    struct HighPass
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process(float x);
    };

    void setTargets();
    void snapSmoothers();
    void updateCoefficients();
    void tick(float inLeft, float inRight, float& wetLeft, float& wetRight);

    double m_sampleRate = 48000.0;
    bool m_prepared = false;
    std::array<DelayLine, 2> m_pre;
    std::array<std::array<Allpass, kDiffusers>, 2> m_diffusers;
    std::array<DelayLine, kLines> m_lines;
    std::array<float, kLines> m_lineSamples{};  // comprimento base em Size 1
    std::array<float, kLines> m_lowpass{};
    std::array<float, kLines> m_gains{};
    float m_damp = 0.0f;
    float m_modDepth = 0.0f;
    double m_lfo = 0.0, m_lfoStep = 0.0;
    HighPass m_lowCutLeft, m_lowCutRight;
    int m_controlCountdown = 0;
    // Valores com que os coeficientes foram calculados por último.
    float m_appliedDecay = -1, m_appliedSize = -1, m_appliedDamping = -1, m_appliedLowCut = -1;

    SmoothedValue m_mix, m_predelay, m_decay, m_size, m_damping, m_diffusion, m_width, m_lowCut;
};
