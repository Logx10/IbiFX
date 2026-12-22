#pragma once

#include <span>
#include <string>

// MicBlend — mede o que acontece ao somar as IRs de dois microfones.
//
// POR QUE MEDIR
// Dois microfones no mesmo alto-falante captam o mesmo som com tempos e
// fases diferentes. Somados, reforçam algumas frequências e cancelam
// outras, como um filtro pente. Um pouco disso é o timbre de um par de
// microfones. Muito deixa o som magro, sem grave ou sem corpo.
//
// O QUE A CONTA COMPARA
// A mistura real, (1 − blend)·A + blend·(±B atrasado), é comparada com a
// soma ideal das magnitudes, (1 − blend)·|A| + blend·|B|: o que se teria se
// os dois chegassem sempre em fase. A razão, em bandas de terço de oitava
// entre 80 Hz e 8 kHz, é a perda por cancelamento. Zero dB em todas as
// bandas significa nenhum cancelamento.
//
// A correlação vai de −1 a 1 nessa mesma faixa. Perto de 1, os dois
// microfones somam. Perto de −1, estão em polaridade oposta. Cada bin pesa
// 1/f, para que cada oitava conte o mesmo e o grave, onde o cancelamento
// mais se ouve, não perca para os agudos, que têm mais bins.
//
// A sugestão é o atraso e a polaridade de B, dentro de ±kMaxOffsetMs, que
// dão a maior correlação. É o que o botão "Alinhar" aplica.
//
// Chamada do domínio de controle: aloca e faz FFTs do tamanho das IRs.
namespace micblend
{
// Faixa do atraso de B, em milissegundos. 1 ms ≈ 34 cm de distância.
inline constexpr float kMaxOffsetMs = 1.0f;

struct Report
{
    // Na configuração atual.
    float correlation = 0.0f;
    float worstLossDb = 0.0f;   // ≤ 0
    float worstLossHz = 0.0f;   // centro da banda com a maior perda

    // Melhor alinhamento encontrado.
    float suggestedOffsetMs = 0.0f;
    bool suggestedInvert = false;
    float suggestedCorrelation = 0.0f;
};

// a e b na mesma taxa. offsetMs > 0 atrasa B; < 0 atrasa A. Só a diferença
// entre os dois importa para a soma.
Report analyze(std::span<const float> a, std::span<const float> b, double sampleRate,
               float blend, float offsetMs, bool invert);

// Lê as duas IRs como o Cabinet lê (nível normalizado, convertidas para
// sampleRate) e analisa. Lança std::runtime_error se um arquivo falhar.
// Não toca em nenhum módulo: pode rodar numa thread de fundo.
Report analyzeFiles(const std::string& pathA, const std::string& pathB, double sampleRate,
                    float blend, float offsetMs, bool invert);
}
