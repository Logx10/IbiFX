#pragma once

#include <array>
#include <vector>

#include "AudioModule.h"

// Mola do Spring Room, pelo modelo paramétrico de Välimäki, Parker e Abel
// ("Parametric Spring Reverberation Effect", JAES 2010). Cada uma das duas
// molas é uma realimentação com o tempo de trânsito, uma cascata de
// all-pass "esticados" (z^-1 trocado por z^-K) e um passa-baixa na
// frequência de transição. A cascata atrasa mais os agudos que os graves
// até essa frequência, e cada passagem pela mola chega como um chirp
// ascendente, o "drip" de um tanque de amplificador.
//
// Decay 0..1 leva o RT60 de 0,4 a 4 s (0,4 × 10^Decay). Damping 0..1 leva
// um passa-baixa de um polo dentro da realimentação de 8 kHz a 1,2 kHz.
class SpringReverb : public AudioModule
{
public:
    SpringReverb();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    static double rt60ForDecay(float decay);

private:
    static constexpr std::size_t kStages = 100;

    struct Stage
    {
        std::vector<float> buffer;
        std::size_t position = 0;
    };
    struct Spring
    {
        std::vector<float> delay;
        std::size_t position = 0;
        std::array<Stage, kStages> stages;
        // Biquad passa-baixa na transição e um polo do Damping.
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        float damped = 0.0f;
        float feedback = 0.0f;
        double loopSeconds = 0.0;
    };

    void updateCoefficients();

    double m_sampleRate = 48000.0;
    std::size_t m_stretch = 5;
    std::array<Spring, 2> m_springs;
    double m_b0 = 1.0, m_b1 = 0.0, m_b2 = 0.0, m_a1 = 0.0, m_a2 = 0.0;
    float m_dampingPole = 0.0f;
    float m_inputHighPass = 0.0f;
    float m_highPassState = 0.0f;
    float m_lastDecay = -1.0f;
    float m_lastDamping = -1.0f;
};
