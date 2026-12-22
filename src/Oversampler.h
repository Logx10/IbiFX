#pragma once

#include <array>
#include <cstddef>

// Oversampler — roda uma curva de distorção a 2, 4 ou 8 vezes a taxa do
// motor, para ela não gerar aliasing.
//
// O PROBLEMA: DISTORÇÃO CRIA FREQUÊNCIAS QUE NÃO CABEM
// tanh(), um clipper ou qualquer curva não linear acrescenta harmônicos ao
// sinal — é isso que "distorcer" é. Um mi agudo de 1,3 kHz saturado com
// força ganha harmônicos em 3,9 kHz, 6,5 kHz... e bem acima de 24 kHz, o
// limite do que um sinal a 48 kHz consegue representar (Nyquist). Esses
// não somem: voltam ESPELHADOS para dentro da faixa audível, em frequências
// sem relação harmônica nenhuma com a nota. É o "fizz" áspero, abelhudo,
// de simulador digital barato — e com três saturações em série (pedal,
// pré, potência) ele se acumula.
//
// A SOLUÇÃO: DISTORCER ONDE HÁ ESPAÇO
// 1. Sobe a taxa F vezes (192 kHz em 4×): intercala zeros e filtra — agora
//    há espaço até F × 24 kHz para os harmônicos novos.
// 2. Aplica a curva em cada uma das F sub-amostras.
// 3. Filtra tudo acima de ~20 kHz e devolve uma amostra a cada F. O que
//    teria virado aliasing é removido ANTES de voltar para 48 kHz.
// A curva continua a mesma; só o lixo some.
//
// OS MODOS
// 1× desliga: a curva roda na taxa do motor, sem filtro e sem atraso.
// 2×, 4× e 8× usam o mesmo filtro em hertz, com 32 × F coeficientes. Um
// harmônico f acima da metade da taxa interna se espelha em F × 48 kHz − f
// e só escapa do filtro se cair abaixo de ~26 kHz. Isso pede f acima de
// ~70 kHz em 2×, ~166 kHz em 4× e ~358 kHz em 8×, num motor a 48 kHz. 4× é
// o padrão de todos os módulos.
//
// O FILTRO
// Um FIR passa-baixa (sinc com janela de Blackman), o mesmo nos dois
// sentidos, com corte em 0,458 da taxa do motor (22 kHz a 48 kHz): passa
// até ~19 kHz, e a partir de ~27 kHz atenua mais de 70 dB. Subindo, só 1 de
// cada F amostras não é zero, então cada sub-amostra soma só 32 taps
// (forma "polifásica"); descendo, só a amostra que fica é calculada. Em 4×,
// os coeficientes são exatamente os da versão de fator fixo.
//
// ATRASO
// Os dois filtros são de fase linear. Com 32 × F taps, o par atrasa
// (32F − 1) sub-amostras e a decimação retém a fase F − 1: o pico sai em
// 31 amostras do motor em qualquer modo ligado (0,65 ms a 48 kHz). Trocar
// 2×, 4× e 8× não muda a latência da cadeia; desligar a zera.
//
// CUSTO
// ~64 × F multiplicações e F avaliações da curva por amostra: o custo
// dobra a cada passo, e a curva costuma pesar mais que o filtro.
//
// TEMPO REAL
// Tudo de tamanho fixo (std::array, no tamanho do maior modo); nada aloca.
// Os coeficientes de todos os modos são calculados uma vez só, no primeiro
// Oversampler construído — no domínio de controle, ao montar a cadeia.
// setFactor() também é do domínio de controle: o módulo dono precisa ser
// preparado de novo, porque os filtros que rodam dentro da curva dependem
// da taxa interna.
class Oversampler
{
public:
    static constexpr int kDefaultFactor = 4;
    static constexpr int kMaxFactor = 8;

    static constexpr bool validFactor(int factor)
    {
        return factor == 1 || factor == 2 || factor == 4 || factor == 8;
    }

    // Atraso do modo, em amostras do motor.
    static constexpr std::size_t latencyFor(int factor)
    {
        return factor > 1 ? kTapsPerPhase - 1 : 0;
    }

    explicit Oversampler(int factor = kDefaultFactor);

    // Troca o modo e zera o histórico. Recusa fatores fora de 1, 2, 4 e 8.
    bool setFactor(int factor);
    int factor() const { return m_factor; }
    std::size_t latencySamples() const { return latencyFor(m_factor); }

    // Zera o histórico dos dois filtros — o equivalente a silêncio desde
    // sempre.
    void reset();

    // Processa UMA amostra na taxa do motor: sobe para F sub-amostras,
    // passa cada uma por shape(x) e devolve a amostra filtrada de volta na
    // taxa do motor. shape é qualquer chamável float(float).
    template <typename Shape>
    float process(float input, Shape&& shape);

private:
    static constexpr std::size_t kTapsPerPhase = 32;
    static constexpr std::size_t kMaxTaps = kTapsPerPhase * kMaxFactor;

    struct Tables
    {
        std::array<float, kTapsPerPhase * 2> x2{};
        std::array<float, kTapsPerPhase * 4> x4{};
        std::array<float, kTapsPerPhase * 8> x8{};
    };
    static const Tables& tables();

    template <int Factor>
    static const std::array<float, kTapsPerPhase * Factor>& coefficients()
    {
        if constexpr (Factor == 2) return tables().x2;
        else if constexpr (Factor == 4) return tables().x4;
        else return tables().x8;
    }

    template <int Factor, typename Shape>
    float run(float input, Shape& shape);

    int m_factor = kDefaultFactor;

    // Buffers circulares; os tamanhos são potências de 2, então "& (N-1)"
    // faz o papel do módulo. O de descida usa as 32 × F primeiras posições.
    std::array<float, kTapsPerPhase> m_upHistory{};
    std::size_t m_upPosition = 0;

    std::array<float, kMaxTaps> m_downHistory{};
    std::size_t m_downPosition = 0;
};

template <typename Shape>
float Oversampler::process(float input, Shape&& shape)
{
    // O fator vira constante de compilação em cada ramo: os laços ficam com
    // limites fixos, como na versão de fator único.
    switch (m_factor)
    {
    case 2: return run<2>(input, shape);
    case 8: return run<8>(input, shape);
    case 1: return shape(input);
    default: return run<4>(input, shape);
    }
}

template <int Factor, typename Shape>
float Oversampler::run(float input, Shape& shape)
{
    constexpr std::size_t taps = kTapsPerPhase * Factor;
    const std::array<float, taps>& h = coefficients<Factor>();

    m_upHistory[m_upPosition] = input;

    for (std::size_t phase = 0; phase < static_cast<std::size_t>(Factor); ++phase)
    {
        // Sub-amostra `phase` do sinal com zeros intercalados, filtrado:
        // só os taps h[phase + F·j] caem sobre amostras que não são zero.
        float upsampled = 0.0f;
        for (std::size_t j = 0; j < kTapsPerPhase; ++j)
            upsampled += h[phase + Factor * j] * m_upHistory[(m_upPosition - j) & (kTapsPerPhase - 1)];

        // ×F: intercalar zeros dividiu a energia por F, e o ganho volta aqui.
        const float shaped = shape(upsampled * static_cast<float>(Factor));

        m_downPosition = (m_downPosition + 1) & (taps - 1);
        m_downHistory[m_downPosition] = shaped;
    }

    m_upPosition = (m_upPosition + 1) & (kTapsPerPhase - 1);

    // Descendo: só a amostra que fica é calculada, as outras nem existem.
    float output = 0.0f;
    for (std::size_t k = 0; k < taps; ++k)
        output += h[k] * m_downHistory[(m_downPosition - k) & (taps - 1)];

    return output;
}
