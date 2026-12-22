#pragma once

#include <array>
#include <vector>

#include "AudioModule.h"

// Hall do Chapel Reverb: rede de atrasos com realimentação (FDN) de oito
// linhas e matriz de Householder, depois de um pré-atraso e de quatro
// all-pass difusores com os tempos de Dattorro (1997). Cada linha tem um
// filtro de um polo que dá o RT60 em DC pelo Decay e um RT60 menor nos
// agudos pelo Damping, como no desenho de Jot. Duas linhas variam o tempo
// devagar para desfazer o timbre metálico.
//
// Decay 0..1 leva o RT60 de 0,4 a 4 s (0,4 × 10^Decay). Damping 0..1 leva
// o RT60 em 4 kHz de 100% a 15% do RT60 em DC.
class HallReverb : public AudioModule
{
public:
    HallReverb();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // RT60 em DC, em segundos, para a posição de Decay.
    static double rt60ForDecay(float decay);

private:
    static constexpr std::size_t kLines = 8;

    struct Line
    {
        std::vector<float> buffer;
        std::size_t write = 0;
        double length = 0.0;
        float gain = 0.0f;
        float pole = 0.0f;
        float state = 0.0f;
    };
    struct Diffuser
    {
        std::vector<float> buffer;
        std::size_t position = 0;
        float coefficient = 0.0f;
    };

    void updateCoefficients();

    double m_sampleRate = 48000.0;
    std::vector<float> m_predelay;
    std::size_t m_predelayPosition = 0;
    std::array<Diffuser, 4> m_diffusers;
    std::array<Line, kLines> m_lines;
    double m_modulationPhase = 0.0;
    float m_lastDecay = -1.0f;
    float m_lastDamping = -1.0f;
};
