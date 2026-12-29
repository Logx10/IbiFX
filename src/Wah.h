#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Wah — um reforço de banda cujo centro anda com o pedal, no desenho do
// Ibanez WH-10.
//
// O QUE O PEDAL FAZ
// Por dentro, um wah é um filtro que realça uma faixa de frequências. O
// pedal (position) move essa faixa: calcanhar embaixo = centro grave
// ("uuu"), ponta embaixo = centro agudo ("iii").
//
// O DESENHO DO WH-10: SINAL SECO MAIS PASSA-BANDA
// O Cry Baby passa o sinal por um filtro com indutor e corta o que fica
// longe do pico. O WH-10 soma ao sinal seco a saída de um passa-banda com
// amplificador operacional: o resto do espectro passa em 0 dB e só a
// região do pedal sobe. O manual descreve o DEPTH como o ganho do efeito,
// de +6 a +12 dB, e sugere usar o pedal parado como equalizador de reforço.
// No esquema, um transistor leva o sinal seco até a saída do filtro, com o
// potenciômetro de Depth no caminho do filtro.
//
//     saída = x + G·bp(x)        G = 10^(Depth/20) - 1
//
// bp tem pico exatamente em 0 dB, então no centro a saída sobe Depth dB.
//
// A FAIXA: GUITARRA OU BAIXO
// Guitarra varre de 350 Hz a 2,2 kHz; baixo, uma oitava abaixo (175 Hz a
// 1,1 kHz), como a chave do pedal.
//
// A VARREDURA É EXPONENCIAL
// O ouvido percebe frequência em oitavas. Com f = base · (2200/350)^position,
// cada pedaço do curso anda o mesmo número de oitavas.
//
// O FILTRO: SVF NA FORMA "TPT" (ZAVALISHIN)
// A forma TPT discretiza os integradores pela transformada bilinear e
// continua estável quando a frequência muda a cada amostra.
//
//     g = tan(π·fc/fs)          k = 1/Q
//     v3 = x - ic2
//     v1 = (ic1 + g·v3) / (1 + g·(g + k))      -> k·v1 é o passa-banda
//     v2 = ic2 + g·v1
//     ic1 = 2·v1 - ic1         ic2 = 2·v2 - ic2
//
// Q fica fixo em 3, um pico largo de amplificador operacional.
//
// A VOZ 1: A REFERÊNCIA MEDIDA
// A voz 0 segue o manual; a voz 1 segue a resposta medida de uma simulação de
// referência do mesmo pedal, com os mesmos três controles. O desenho continua
// sendo seco mais passa-banda, com quatro diferenças:
//
//     saída = PB2(10,8 kHz) · PA(30 Hz) · faixa · (seco·x - bp(x atrasado))
//
//   1. Depth é uma mistura: ao subir, a faixa cresce e o seco some. No máximo
//      só resta o filtro. O pico vai de +7 a +16 dB.
//   2. O pico é fino no calcanhar (Q 5,9) e largo na ponta (Q 2).
//   3. O curso não é exponencial. O potenciômetro tem dois trechos lineares em
//      1/f²: 305 a 805 Hz até a metade, 805 Hz a 2,4 kHz depois dela.
//   4. A faixa sai invertida e 42 µs depois do seco, o que muda como os dois
//      se somam acima do pico.
class Wah : public AudioModule
{
public:
    static constexpr float kDefaultDepthDb = 9.0f;

    Wah();

    // Posição do pedal: 0 = calcanhar, 1 = ponta.
    void setPosition(float position);
    float position() const;

    // Reforço no centro, em dB: 6 a 12.
    void setDepth(float depthDb);
    float depth() const;

    // 0 = guitarra (350 Hz a 2,2 kHz), 1 = baixo (uma oitava abaixo).
    void setRange(float range);

    // Frequência central para uma posição do pedal, em Hz.
    static float centerFrequency(float position, float range = 0.0f, int voice = 0);

    const char* name() const override;

    void prepare(double sampleRate, int blockSize) override;
    void reset() override;

    void process(std::vector<float>& buffer) override;

private:
    void processMeasured(std::vector<float>& buffer);
    void updateMeasuredFilters();
    void updateMeasuredMix(float depthDb);

    double m_sampleRate = 44100.0;

    // Posição, faixa e Depth são suavizados: um pedal de expressão via MIDI
    // chega em degraus de 1/127, e cada degrau seria um estalo.
    SmoothedValue m_smoothedPosition, m_smoothedRange, m_smoothedDepth;

    // Estado dos dois integradores do SVF.
    float m_ic1 = 0.0f;
    float m_ic2 = 0.0f;
    float m_boost = 0.0f;

    // Voz 1.
    int m_voice = 0;
    float m_dry = 0.0f, m_band = 1.0f;
    float m_highPassG = 0.0f, m_lowPassG = 0.0f;
    float m_highPass = 0.0f, m_lowPassA = 0.0f, m_lowPassB = 0.0f;
    float m_delaySamples = 0.0f;
    std::array<float, 64> m_delay{};
    std::size_t m_delayIndex = 0;
};
