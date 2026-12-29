#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "SmoothedValue.h"

// SpaceReverb — sala e salão estéreo do Room, do Hall e do Stereo Hall.
//
// POR QUE EXISTE
// O Reverb original (Reverb.h) soma quatro combs. Quatro ressonâncias por
// faixa são poucas: a cauda soa metálica e deixa ouvir ecos separados. Este
// motor tem dezesseis linhas cruzadas, então as ressonâncias se misturam e a
// cauda soa como sala.
//
// COMO FUNCIONA
//   entrada -> reflexões iniciais (12 por lado) --------------------> soma
//           -> pré-atraso -> 4 allpass por lado -> rede de 16 linhas -> soma
//   soma -> prateleira de graves -> passa-baixas -> molhado
//   seco · cos(Mix · 90°) + molhado · sen(Mix · 90°)
//
// As reflexões iniciais dão o tamanho do lugar e chegam desde o começo. Os
// sinais são alternados para não colorir o som. A rede é uma FDN: a cada
// volta cada linha perde o ganho que dá o RT60 pedido no seu comprimento
// (Jot, 1991), escurece num filtro de um polo e se mistura com as outras por
// uma Hadamard, que é ortogonal e não cria nem perde energia. Quatro linhas
// variam o tempo devagar, para as ressonâncias que sobram não pararem numa
// nota.
//
// L e R saem de reflexões e de linhas diferentes: as caudas não têm relação
// entre si, então abrem o som e não se cancelam na soma mono.
//
// O QUE FOI MEDIDO
// Duração por faixa, volume por faixa e a distribuição da energia no tempo
// seguem uma sala e um salão de referência. Os tempos das linhas e das
// reflexões são próprios.
//
// O Mix é de potência igual, como na referência: girar o botão não derruba o
// volume no meio do curso. Width interpola entre as duas caudas e a média.
class SpaceReverb
{
public:
    enum class Space { Room, Hall };
    static constexpr std::size_t kLines = 16;
    static constexpr std::size_t kTaps = 12;
    static constexpr std::size_t kDiffusers = 4;

    // Todos de 0 a 1. Durante o som, cada um chega ao valor por uma rampa.
    struct Controls
    {
        float decay = 0.5f, damping = 0.35f, mix = 0.25f, width = 1.0f;
    };

    void prepare(Space space, double sampleRate, const Controls& controls);
    void reset(const Controls& controls);
    void processStereo(const Controls& controls, std::vector<float>& left, std::vector<float>& right);
    // Entrada e saída mono: a média dos dois lados.
    void process(const Controls& controls, std::vector<float>& buffer);

    // Duração da cauda nos médios, em segundos: 0,4 a 4 s na sala e 1 a 8 s
    // no salão.
    static double rt60(Space space, float decay);
    // Janela muda mais longa dentro de uma cauda viva.
    static constexpr double kSilenceSeconds = 0.25;

private:
    struct Ring
    {
        std::vector<float> buffer;
        std::size_t mask = 0, position = 0;
        void allocate(std::size_t longest);
        void clear();
        void push(float x) { buffer[position] = x; position = (position + 1) & mask; }
        // delay = 1 é a última amostra escrita.
        float at(std::size_t delay) const { return buffer[(position - delay) & mask]; }
    };
    struct Allpass
    {
        std::vector<float> buffer;
        std::size_t position = 0;
        float process(float x);
    };
    struct Tone
    {
        float low = 0.0f, high = 0.0f;
    };

    void setTargets(const Controls& controls);
    void updateMix();
    void updateCoefficients();
    void tick(float inLeft, float inRight, float& outLeft, float& outRight);
    float shape(Tone& tone, float x) const;

    Space m_space = Space::Room;
    double m_sampleRate = 48000.0;
    std::array<Ring, 2> m_inputs;
    std::array<std::array<std::size_t, kTaps>, 2> m_tapDelays{};
    std::array<std::array<float, kTaps>, 2> m_tapGains{};
    std::size_t m_predelay = 1;
    std::array<std::array<Allpass, kDiffusers>, 2> m_diffusers;
    std::array<Ring, kLines> m_lines;
    std::array<std::size_t, kLines> m_lengths{};
    std::array<float, kLines> m_gains{}, m_poles{}, m_states{};
    double m_phase = 0.0, m_phaseStep = 0.0;
    float m_swing = 0.0f;
    float m_lowPole = 0.0f, m_lowGain = 1.0f, m_highPole = 0.0f;
    std::array<Tone, 2> m_tones;
    int m_countdown = 0;
    float m_appliedDecay = -1.0f, m_appliedDamping = -1.0f;
    float m_dryGain = 1.0f, m_wetGain = 0.0f, m_appliedMix = -1.0f;
    SmoothedValue m_decay, m_damping, m_mix, m_width;
};
