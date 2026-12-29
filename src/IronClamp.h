#pragma once

#include "AudioModule.h"
#include "SmoothedValue.h"

// Compressor de metal do IbiFX. O detector usa o pico das duas últimas
// janelas de 20 ms, o que cobre um ciclo inteiro até 50 Hz, e a redução é
// suavizada em dB: ataque de 1 ms e release de 30 ms. Sensitivity move o
// limiar e a compensação mantém uma palhetada de -12 dBFS no mesmo nível.
// Blend mistura esse sinal com o seco em ganho unitário, e Output vem depois.
//
// O curso de Sensitivity tem duas versões (parâmetro interno taper). Na 0, a dos
// presets salvos, o limiar vai de -28 a -44 dBFS: o botão só muda as notas bem
// fracas, porque a palhetada já está acima dele em qualquer posição. Na 1 vai de
// -8 a -44: em 0 o pedal quase não comprime, e ele fecha aos poucos. O ajuste de
// fábrica é o mesmo limiar nas duas.
class IronClamp : public AudioModule
{
public:
    static constexpr float kDefaultSensitivity = 0.5f;
    static constexpr float kWideSensitivity = 0.778350f;  // o mesmo limiar no taper 1
    // Blend e Output padrão são a migração dos ajustes de fábrica antigos.
    static constexpr float kDefaultBlend = 0.416345673f;
    static constexpr float kDefaultOutput = 0.673330856f;

    IronClamp();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Limiar em dBFS de pico na entrada para a posição de Sensitivity.
    static float thresholdDb(float sensitivity, bool wide = false);
    static float sensitivityForThreshold(float thresholdDb);
    // Ganho de Output em dB para a posição do controle.
    static float outputDb(float position);
    static float outputForDb(float gainDb);

    // Converte a receita anterior (Gain -> Compressor -> Gain) preservando,
    // numa palhetada de -12 dBFS, o nível total e a proporção entre seco e
    // comprimido.
    struct Positions
    {
        float sensitivity, blend, output;
    };
    static Positions fromLegacy(float inputGain, float mix, float outputGain);

private:
    void updateThreshold(float position);

    SmoothedValue m_sensitivity, m_blend, m_output;
    double m_holdSamples = 960.0;
    double m_attack = 0.0, m_release = 0.0;
    double m_threshold = -36.0, m_makeup = 0.0;
    double m_windowMax = 0.0, m_previousMax = 0.0, m_windowLeft = 0.0;
    double m_reduction = 0.0;
    double m_outputGain = 1.0;
    bool m_wide = false;
};
