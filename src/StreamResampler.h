#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

// Conversão de taxa em fluxo, com razão racional exata.
//
// Para que serve: um modelo NAM é treinado numa taxa (quase sempre 48 kHz) e
// só soa como deveria nela. Quando o motor roda em outra taxa, o sinal
// é convertido para a taxa do modelo e depois de volta. O plugin oficial do
// NAM faz o mesmo.
//
// Como funciona: cada amostra de saída é uma soma ponderada das amostras de
// entrada vizinhas. O peso vem de um sinc janelado por Kaiser, centrado no
// instante exato da saída. As duas taxas são inteiras, então a razão
// saída/entrada é L/M, e o instante da saída só cai em L posições
// fracionárias diferentes. A tabela guarda um conjunto de pesos para cada
// posição, e o avanço do tempo é feito em inteiros, sem acumular erro.
//
// A frequência de corte fica abaixo da menor das duas frequências de Nyquist,
// com folga para a faixa de transição. Assim, ao descer de taxa, o conteúdo
// acima da nova Nyquist é filtrado antes de dobrar sobre a faixa audível.
//
// prepare() aloca e pertence ao controle. process() e reset() não alocam.
class StreamResampler
{
public:
    // As taxas precisam ser inteiras e positivas. maxInputFrames limita o
    // tamanho de cada chamada de process().
    void prepare(double inputRate, double outputRate, int maxInputFrames);
    void reset();

    // Consome todas as amostras de entrada e escreve as saídas que já podem ser
    // calculadas. Devolve quantas foram escritas; output precisa ter espaço
    // para maxOutput(frames).
    int process(const float* input, int frames, float* output);

    int maxOutput(int inputFrames) const;
    // Amostras de entrada que ficam retidas antes de cada saída: metade do
    // núcleo. Não é atraso do sinal, o núcleo é centrado.
    int halfLength() const { return m_half; }

private:
    std::vector<float> m_table; // m_phases linhas de m_taps pesos
    std::vector<float> m_history;
    int m_taps = 0;
    int m_half = 0;
    int m_phases = 1; // L
    int m_advance = 1; // M
    int m_maxInput = 0;
    int m_filled = 0;
    int m_index = 0; // primeira amostra do núcleo, no histórico
    int m_phase = 0; // posição fracionária, em L-ésimos
};

// Roda um processador na taxa do modelo dentro de um motor em outra taxa:
// entrada → taxa do modelo → processador → taxa do motor.
//
// As duas conversões geram uma quantidade de amostras que varia de bloco para
// bloco. Uma fila começa com latencySamples() zeros e absorve essa variação,
// de modo que cada bloco devolve exatamente o que recebeu. O atraso é fixo e
// conhecido: um impulso sai latencySamples() amostras depois.
class RateAdapter
{
public:
    void prepare(double engineRate, double modelRate, int maxBlock);
    void reset();

    // Maior bloco que o processador pode receber, na taxa do modelo.
    int maxModelBlock() const { return m_maxModelBlock; }
    int latencySamples() const { return m_latency; }
    // Blocos em que a fila não tinha amostras suficientes. Deve ficar em zero;
    // o teste confere isso com blocos de tamanho variável.
    std::uint64_t underruns() const { return m_underruns.load(std::memory_order_relaxed); }

    // Processa buffer no lugar. model(data, count) recebe as amostras na taxa
    // do modelo e as substitui pela saída.
    template <typename Model>
    void process(float* buffer, int frames, Model&& model)
    {
        while (frames > 0)
        {
            const int chunk = frames < m_maxBlock ? frames : m_maxBlock;
            const int produced = m_up.process(buffer, chunk, m_modelBuffer.data());
            if (produced > 0)
                model(m_modelBuffer.data(), produced);
            const int back = m_down.process(m_modelBuffer.data(), produced, m_downBuffer.data());
            push(m_downBuffer.data(), back);
            pop(buffer, chunk);
            buffer += chunk;
            frames -= chunk;
        }
    }

private:
    void push(const float* samples, int count);
    void pop(float* samples, int count);

    StreamResampler m_up;
    StreamResampler m_down;
    std::vector<float> m_modelBuffer;
    std::vector<float> m_downBuffer;
    std::vector<float> m_fifo;
    std::size_t m_read = 0;
    std::size_t m_size = 0;
    int m_latency = 0;
    int m_maxBlock = 1;
    int m_maxModelBlock = 0;
    std::atomic<std::uint64_t> m_underruns{0};
};
