#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "AudioModule.h"
#include "StudioDynamics.h"

// ChannelStrip — o canal de uma mesa de mixagem, no fim da cadeia.
//
// ORIGEM
// Portado do "Channel Strip" do SoundCraft (soundcraft-dsp/src/plugins/
// strip.rs, licença MIT, ver third_party/SOUNDCRAFT_DSP_LICENSE-MIT). O
// original compõe o Expander/Gate e o Compressor de dynamics.rs com o EQ
// 7-Band de eq.rs; aqui as três peças vêm na versão que o canal usa, com as
// mesmas faixas. O StudioCompressor e o StudioEQ do IbiFX têm faixas
// menores (razão até 20, ganho ±15 dB) e um corte de grave sem chave, então
// o canal não os reaproveita inteiros: só a curva de redução
// (StudioCompressor::staticReductionDb), que é a mesma conta.
//
// FLUXO
//   Input (trim) → Gate → Compressor → EQ → Output
//   Gate        expansor para baixo, razão 100:1, ataque 0,5 ms, hold
//               50 ms. Abaixo do threshold baixa até Range dB.
//   Compressor  feed-forward em dB, joelho de 6 dB, makeup.
//   EQ          passa-altas de 12 dB/oitava com chave, prateleira de
//               grave, sino de médio com Q e prateleira de agudo.
// Gate e compressor detectam L e R juntos (o lado mais alto manda num
// ganho só), então a imagem estéreo não anda. Num caminho mono, process()
// faz o mesmo com um canal.
//
// CHAVES SEM ESTALO
// No original, ligar uma seção é instantâneo. Aqui cada chave caminha em
// ~20 ms: gate e compressor escalam a redução (e o makeup), o EQ e o
// passa-altas fazem crossfade com o sinal que entra neles. Seção desligada
// e parada não processa, como no original.
//
// MEDIDOR
// Como no original, a redução publicada é a soma das seções ligadas (gate
// mais compressor), o maior valor do bloco.
class ChannelStrip : public AudioModule, public GainReductionMeter
{
public:
    ChannelStrip();

    const char* name() const override;
    bool isStereo() const override { return true; }
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

private:
    // Suavizador de um polo, como o Smoother do SoundCraft. Sem prepare o
    // coeficiente é zero e o valor salta direto ao alvo.
    struct Smoother
    {
        float current = 0.0f, target = 0.0f, coef = 0.0f;
        void set(float value) { target = value; }
        void snap() { current = target; }
        bool settling() const { return current != target; }
        float next();
        float advance(std::size_t samples);
    };

    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;
        double process(double x);
    };

    // Passa-altas, prateleira de grave, sino de médio, prateleira de agudo.
    static constexpr std::size_t kEqSections = 4;
    static constexpr std::size_t kEqValues = 8;
    using EqChannel = std::array<Biquad, kEqSections>;

    void readTargets();
    void redesignEq();
    float gateTick(float level);
    float compTick(float level);
    void run(float* left, float* right, std::size_t frames);

    double m_sampleRate = 48000.0;

    // Gate (ExpanderGate do original).
    float m_gateEnv = 0.0f, m_gateEnvRelease = 0.0f;
    float m_gateReduction = 0.0f, m_gateAttack = 0.0f, m_gateRelease = 0.0f;
    std::size_t m_gateHold = 0, m_gateHoldLeft = 0;

    // Compressor.
    float m_compReduction = 0.0f, m_compAttack = 0.0f, m_compRelease = 0.0f;

    // EQ: valores suavizados e refeitos a cada 32 amostras.
    std::array<Smoother, kEqValues> m_eqValues{};
    std::array<EqChannel, 2> m_eq{};

    Smoother m_input, m_output, m_makeup;
    Smoother m_gateAmount, m_compAmount, m_eqAmount, m_hpfAmount;
    // Filtros que voltam a rodar começam sem memória do sinal antigo.
    bool m_eqActive = false, m_hpfActive = false;
};
