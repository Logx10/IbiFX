#pragma once

#include <cstddef>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// PitchShifter — transposição em tempo real, para afinar a guitarra meio tom
// ou um tom abaixo sem mexer nas tarraxas, ou somar uma oitava.
//
// A IDEIA: LER MAIS DEVAGAR (OU MAIS DEPRESSA) DO QUE SE ESCREVE
// Um atraso que cresce uma amostra a cada amostra faz a leitura andar na
// metade da velocidade da escrita: tudo sai uma oitava abaixo. Em geral, se o
// atraso muda s amostras por amostra, a altura sai multiplicada por
// r = 1 − s. Para descer meio tom, r = 2^(−1/12) ≈ 0,944 e o atraso cresce
// 0,056 amostra por amostra. Como isso não distingue notas, vale para
// acordes também (ao contrário de métodos que detectam a nota tocada).
//
// O PROBLEMA: O ATRASO NÃO PODE CRESCER PARA SEMPRE
// O atraso varre uma janela (kWindowSeconds) e volta ao começo. O salto
// seria um estalo, então há duas cabeças de leitura, defasadas de meia
// janela, com pesos sen² e cos² (somam 1): cada cabeça salta exatamente
// quando o peso dela é zero, e a outra está inteira no ar.
//
// O DETALHE QUE MAIS MUDA O SOM: ONDE A CABEÇA RECOMEÇA
// Durante a troca as duas cabeças tocam juntas. Se estiverem em fases
// diferentes da mesma onda, elas se cancelam em parte e o som "pulsa". Por
// isso, no salto, a cabeça procura, a até kSearchSeconds do ponto nominal, a
// posição em que o trecho recente mais se parece com o da outra cabeça
// (correlação normalizada, como no WSOLA). As duas andam na mesma velocidade
// depois, e continuam alinhadas durante toda a troca.
//
// ATRASO
// O atraso médio é o mínimo (a margem da busca) mais meia janela, ~14 ms a
// qualquer taxa. É o valor declarado em latencySamples(); o atraso real
// oscila em torno dele, dentro de [kSearch, kSearch·2 + janela]. Com 0
// semitons, o módulo vira um atraso fixo desse mesmo tamanho, sem cabeças:
// mudar de 0 para −1 não muda a latência do caminho.
//
// O QUE AINDA SE OUVE
// Para cima, uma cabeça que salta relê um trecho que a outra já tocou: um
// ataque forte pode voltar como um eco fraco ~10 ms depois. Para baixo, um
// trecho curto é pulado. Em notas graves (abaixo de ~120 Hz, período maior
// que a busca) o alinhamento é parcial e as trocas ficam mais audíveis.
//
// A VOZ 1: EMENDA CURTA
// Na voz 0 as duas cabeças tocam o tempo todo, e a busca de ±4 ms só alinha
// notas acima de ~125 Hz: em oitavas o som treme mesmo numa corda só. Na voz 1
// uma cabeça toca sozinha e só há mistura durante a emenda. A cabeça anda por
// 30 ms, que é mais que o ciclo inteiro do power chord mais grave (E5, 24 ms),
// e recomeça no ponto que melhor casa entre 20 ms de candidatos. A emenda gasta
// 8 ms de atraso, então dura de 8 ms (+12) a 120 ms (±1). O ganho dela segue a
// semelhança dos dois trechos, para o volume não afundar. A latência declarada
// sobe de 14 para 19 ms.
class PitchShifter : public AudioModule
{
public:
    PitchShifter();

    const char* name() const override;
    std::size_t latencySamples() const override;

    // Aloca o buffer circular. Domínio de controle.
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Semitons, de −12 a +12, arredondados para o inteiro mais próximo.
    void setSemitones(float semitones);
    float semitones() const;

    // 0 = só o original, 1 = só o transposto (afinação), 0,5 = harmonia.
    void setMix(float amount);
    float mix() const;

    std::size_t bufferSize() const;

private:
    struct Head
    {
        double phase = 0.0;   // 0 a 1 ao longo da janela
        double offset = 0.0;  // ajuste do alinhamento, em amostras
    };

    double readAt(double delay) const;
    double nominalDelay(double phase, double slope) const;
    // Escolhe o ajuste da cabeça que recomeça para casar com a outra.
    double alignedOffset(double nominal, double otherDelay) const;

    // Voz 1.
    void processSpliced(std::vector<float>& buffer, double slope);
    double bestSplice(double from, double to, double current, double& similarity) const;

    double m_sampleRate = 48000.0;
    std::vector<float> m_circular;
    std::size_t m_mask = 0;
    std::size_t m_write = 0;

    double m_window = 0.0;   // amostras
    double m_search = 0.0;   // amostras
    double m_minDelay = 0.0; // amostras
    std::size_t m_match = 0; // tamanho do trecho comparado
    std::size_t m_latency = 0;

    Head m_heads[2];
    double m_slope = 0.0;    // 1 − r da taxa em uso

    // Mistura entre as cabeças e o atraso fixo (0 semitons), em rampa.
    SmoothedValue m_fixed;
    SmoothedValue m_smoothedMix;

    int m_voice = 0;
    double m_delay = 0.0, m_oldDelay = 0.0;
    double m_fade = 1.0;        // 0 a 1 ao longo da emenda
    double m_similarity = 1.0;  // correlação dos dois trechos emendados
};
