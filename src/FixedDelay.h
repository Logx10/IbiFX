#pragma once

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

// FixedDelay — atraso inteiro e fixo, em amostras, para alinhar sinais.
//
// A ModuleChain usa um por caminho paralelo, para igualar o caminho mais
// longo do trecho no Merge, e um por canal em cada módulo com latência
// declarada, para que o sinal seco do bypass saia no mesmo tempo do sinal
// processado.
//
// prepare() é do domínio de controle: aloca um anel com potência de 2 maior
// que o atraso. process() e push() não alocam. Atraso zero não aloca nem
// copia: o sinal passa como está.
class FixedDelay
{
public:
    void prepare(std::size_t delay)
    {
        m_delay = delay;
        std::size_t size = 1;
        while (size <= delay) size <<= 1;
        m_ring.assign(delay > 0 ? size : 0, 0.0f);
        m_mask = size - 1;
        m_position = 0;
    }

    std::size_t delay() const { return m_delay; }

    void reset()
    {
        std::fill(m_ring.begin(), m_ring.end(), 0.0f);
        m_position = 0;
    }

    float process(float input)
    {
        if (m_delay == 0) return input;
        m_ring[m_position] = input;
        const float output = m_ring[(m_position - m_delay) & m_mask];
        m_position = (m_position + 1) & m_mask;
        return output;
    }

    void process(std::span<float> block)
    {
        if (m_delay == 0) return;
        for (float& sample : block) sample = process(sample);
    }

    // Só registra a entrada, para o atraso estar em dia quando for lido.
    void push(std::span<const float> block)
    {
        if (m_delay == 0) return;
        for (float sample : block)
        {
            m_ring[m_position] = sample;
            m_position = (m_position + 1) & m_mask;
        }
    }

private:
    std::vector<float> m_ring;
    std::size_t m_delay = 0;
    std::size_t m_mask = 0;
    std::size_t m_position = 0;
};
