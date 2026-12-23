#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "AudioModule.h"

// StudioEQ — o equalizador de canal de uma mesa de mixagem, para usar no
// fim da cadeia como pós-produção.
//
// DE ONDE VEM
// O desenho segue o "EQ 7-Band" do SoundCraft (DAW em Rust, licença MIT;
// ver third_party/SOUNDCRAFT_DSP_LICENSE-MIT): corte de grave, prateleira de
// grave, três médios com frequência e largura próprias, prateleira de agudo
// e corte de agudo, em série. Os filtros são os biquads do "Audio EQ
// Cookbook" de Robert Bristow-Johnson, os mesmos do GraphicEQ.
//
// POR QUE OUTRO EQ
// O Seven Band EQ é um pedal: bandas fixas, uma oitava cada. Aqui cada
// banda escolhe a frequência e a largura, como num canal de mesa. Dá para
// tirar 300 Hz de lama com um corte estreito, abrir 3 kHz com um sino largo
// e fechar o chiado acima de 9 kHz, que é o trabalho de pós-produção numa
// guitarra gravada.
//
// FAIXAS
//   Low Cut   20 Hz a 400 Hz, 12 dB/oitava. Em 20 Hz fica desligado.
//   Low       prateleira, 40 Hz a 400 Hz, ±15 dB.
//   Low Mid   sino, 100 Hz a 1 kHz, ±15 dB, Q 0,3 a 4.
//   Mid       sino, 400 Hz a 4 kHz, ±15 dB, Q 0,3 a 4.
//   High Mid  sino, 1 kHz a 10 kHz, ±15 dB, Q 0,3 a 4.
//   High      prateleira, 2 kHz a 16 kHz, ±15 dB.
//   High Cut  2 kHz a 20 kHz, 12 dB/oitava. Em 20 kHz fica desligado.
//   Level     volume de saída, ±15 dB.
// Com tudo em 0 dB e os cortes nas pontas, o sinal passa intacto.
//
// SUAVIZAÇÃO
// Como no SoundCraft, os valores andam até o alvo em ~20 ms e os
// coeficientes são refeitos a cada 32 amostras enquanto andam. Girar um
// knob ou trocar de cena não estala.
class StudioEQ : public AudioModule
{
public:
    static constexpr std::size_t kSectionCount = 7;

    StudioEQ();

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Resposta em dB dos valores atuais dos parâmetros, com o Level.
    double responseDb(double frequency) const;

private:
    struct Section
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;
    };
    using Values = std::vector<float>;

    static std::array<Section, kSectionCount> design(const Values& values, double sampleRate);
    void redesign();

    double m_sampleRate = 48000.0;
    double m_step = 1.0;
    Values m_current;
    std::array<Section, kSectionCount> m_sections{};
    double m_level = 1.0;
    bool m_settled = false;
};
