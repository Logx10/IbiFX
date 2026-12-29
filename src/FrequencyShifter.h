#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Frequency Shifter: soma o mesmo número de hertz a toda frequência do sinal.
//
// ORIGEM
// Portado do SoundCraft (soundcraft-guitar/crates/dsp/src/plugins/
// freq_shifter.rs, FreqShifter; licença MIT, ver
// third_party/SOUNDCRAFT_DSP_LICENSE-MIT).
//
// COMO FUNCIONA
// Um pitch shifter multiplica as frequências; este SOMA uma constante, então
// um som harmônico vira inarmônico (sinos, metais tortos). O sinal passa por
// duas cadeias de 10 allpass cuja diferença de fase é 90° de 20 Hz até
// 20 Hz abaixo de Nyquist: são as partes em fase (I) e em quadratura (Q) do
// sinal analítico. Multiplicando I por cos e Q por sen na frequência do
// deslocamento e somando ou subtraindo, sobra uma banda lateral só (SSB):
//
//     saída = I·cos − s·Q·sen      s = +1 sobe, −1 desce, 0 as duas
//
// Os coeficientes vêm de um filtro meia-banda elíptico (Valenzuela e
// Constantinides, 1983) deslocado de sr/4, calculado no prepare() em double.
// A imagem indesejada fica mais de 100 dB abaixo; abaixo de 20 Hz as duas
// bandas passam. Sem latência.
//
// MODOS (parâmetro mode)
//   0 Up         soma a frequência.
//   1 Down       subtrai (o que passa de 0 Hz volta espelhado).
//   2 Up & Down  as duas bandas a meio nível: um ring mod limpo.
//   3 Stereo     esquerda desce, direita sobe. Por isso o módulo é estéreo.
//                Na saída mono (process) toca as duas bandas, como o original
//                faz fora de um par L/R; a soma (L+R)/2 é a mesma coisa.
//
// Feedback devolve a saída deslocada à entrada: cada volta soma mais um
// deslocamento, feedback vezes mais baixa. Limitado a 0,7 (< 1/√2), o laço é
// estável para qualquer entrada. Frequência, feedback, mix e a troca de modo
// andam em rampa de 20 ms; a portadora segue girando, sem clique.
//
// O parâmetro interno voice separa o Mix: 0, o do original e dos presets salvos,
// é linear e baixa o som em 3 dB no meio do curso, porque o sinal deslocado não
// soma em fase com o seco; 1 é de potência igual, como nos ecos (ver Delay.h). A
// troca vale no próximo prepare().
class FrequencyShifter : public AudioModule
{
public:
    static constexpr std::size_t kSections = 10;

    FrequencyShifter();

    const char* name() const override;
    bool isStereo() const override { return true; }
    double tailSilenceSeconds() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

    // Coeficientes da rede de 90° para um sample rate: os de índice par vão
    // à cadeia em fase, os ímpares à de quadratura. Falso se a taxa não serve.
    static bool designQuadrature(double sampleRate, std::array<double, 2 * kSections>& coefficients);

private:
    struct Section
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        double tick(double a, double x);
    };
    struct Channel
    {
        std::array<Section, kSections> inPhase{}, quadrature{};
        double delayed = 0; // atraso de uma amostra da cadeia de quadratura
        double last = 0;    // saída anterior, para o feedback
    };

    void design();
    void run(float* left, float* right, std::size_t frames);

    double m_sampleRate = 48000.0;
    std::array<double, kSections> m_inPhaseCoefs{}, m_quadratureCoefs{};
    std::array<Channel, 2> m_channels{};
    double m_phase = 0.0;
    SmoothedValue m_frequency, m_feedback, m_mix;
    bool m_equalPower = false;
    float m_appliedMix = -1.0f, m_dryGain = 0.0f, m_wetGain = 1.0f;
    std::array<SmoothedValue, 2> m_side;
};
