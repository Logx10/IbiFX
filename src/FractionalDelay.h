#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// FractionalDelay — atraso variável, em amostras fracionárias, com
// interpolação linear.
//
// O Cabinet usa um por microfone para afastar um do outro em até 1 ms. A
// interpolação linear não precisa de amostras futuras, então atraso zero
// não acrescenta latência. O custo é uma leve perda de agudos no meio do
// caminho entre duas amostras: −0,5 dB em 5 kHz e −1,2 dB em 8 kHz a
// 48 kHz, com meia amostra. Nessa região a IR de um gabinete já caiu muito.
//
// prepare() aloca (domínio de controle). process() não aloca.
class FractionalDelay
{
public:
    void prepare(std::size_t maxDelay)
    {
        std::size_t size = 1;
        while (size < maxDelay + 2) size <<= 1;
        m_ring.assign(size, 0.0f);
        m_mask = size - 1;
        m_position = 0;
        m_maxDelay = static_cast<float>(maxDelay);
    }

    void reset()
    {
        std::fill(m_ring.begin(), m_ring.end(), 0.0f);
        m_position = 0;
    }

    // Grava input e devolve o sinal de delay amostras atrás.
    float process(float input, float delay)
    {
        if (m_ring.empty()) return input;
        m_ring[m_position] = input;
        delay = std::fmin(std::fmax(delay, 0.0f), m_maxDelay);
        const auto whole = static_cast<std::size_t>(delay);
        const float fraction = delay - static_cast<float>(whole);
        const float newer = m_ring[(m_position - whole) & m_mask];
        const float older = m_ring[(m_position - whole - 1) & m_mask];
        m_position = (m_position + 1) & m_mask;
        return newer + fraction * (older - newer);
    }

private:
    std::vector<float> m_ring;
    std::size_t m_mask = 0;
    std::size_t m_position = 0;
    float m_maxDelay = 0.0f;
};
