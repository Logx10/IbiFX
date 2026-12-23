#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

#include "Fft.h"

// OutputAnalyzer — mede o que sai do motor: loudness, true peak e espectro.
//
// ORIGEM
// O medidor de loudness é o do SoundCraft (soundcraft-dsp/src/meter.rs,
// licença MIT, ver third_party/SOUNDCRAFT_DSP_LICENSE-MIT), que segue a
// ITU-R BS.1770 / EBU R128:
//   - filtro K (prateleira de +4 dB em ~1,7 kHz e passa-altas em 38 Hz),
//     que imita como o ouvido pesa as frequências;
//   - blocos de 100 ms; Momentary é a média dos últimos 400 ms e Short-term
//     dos últimos 3 s;
//   - Integrated usa os blocos de 400 ms acima de -70 LUFS e depois acima
//     de (média - 10 LU). Um histograma de 0,05 LU guarda os blocos, então
//     a memória não cresce com o tempo;
//   - True peak: o pico entre amostras, achado com uma interpolação 4x
//     (sinc com janela Blackman, 48 coeficientes em quatro fases).
//
// THREADS
// process() roda na thread de áudio, não aloca e não trava. Os valores de
// loudness saem por atômicos e podem ser lidos de qualquer thread. O
// espectro sai de um anel de 4096 amostras atômicas; spectrum() faz a FFT
// na thread de quem pede (o worklet no navegador, a thread de pedidos no
// app), com uma trava só entre leitores.
class OutputAnalyzer
{
public:
    static constexpr std::size_t kSpectrumSize = 4096;
    // 1/6 de oitava, de 20 Hz até ~18 kHz.
    static constexpr std::size_t kBands = 60;
    static constexpr float kFloorDb = -144.0f;

    struct Loudness
    {
        float momentary = kFloorDb;
        float shortTerm = kFloorDb;
        float integrated = kFloorDb;
        float truePeakDb = kFloorDb;
    };

    OutputAnalyzer();

    // Domínio de controle: aloca e zera tudo.
    void prepare(double sampleRate);

    // Thread de áudio. left e right andam de stride em stride (2 para um
    // buffer intercalado). Com right nulo, mede um canal só.
    void process(const float* left, const float* right, std::size_t frames, std::size_t stride = 1);

    Loudness loudness() const;

    // Zera o Integrated e o true peak. A thread de áudio faz o trabalho no
    // próximo bloco.
    void requestReset();

    // Nível em dB de cada banda de 1/6 de oitava; um seno em escala cheia
    // lê ~0 dB. Devolve false antes de prepare().
    bool spectrum(std::array<float, kBands>& bands) const;

    static double bandCenter(std::size_t band);

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double process(double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    static constexpr std::size_t kSubBlocks = 30;
    static constexpr std::size_t kTaps = 12;
    static constexpr std::size_t kPhases = 4;
    static constexpr float kHistogramMin = -70.0f;
    static constexpr float kHistogramStep = 0.05f;
    static constexpr std::size_t kHistogramBins = 1800;

    void clear();
    void finishSubBlock();
    double recentEnergy(std::size_t count) const;
    float integrated() const;
    float truePeak(std::size_t channel, float x);

    double m_sampleRate = 0;
    std::array<std::array<Biquad, 2>, 2> m_filters{};
    std::size_t m_blockLength = 4800, m_blockAt = 0;
    std::array<double, 2> m_blockEnergy{};
    std::array<double, kSubBlocks> m_sub{};
    std::size_t m_subAt = 0, m_subFilled = 0;
    std::vector<std::uint32_t> m_histogramCount;
    std::vector<double> m_histogramEnergy;
    std::array<std::array<float, kPhases>, kTaps> m_tpCoefficients{};
    std::array<std::array<float, 2 * kTaps>, 2> m_tpHistory{};
    std::array<std::size_t, 2> m_tpAt{};
    float m_truePeak = 0;

    std::atomic<bool> m_resetRequested{false};
    std::atomic<float> m_momentary{kFloorDb}, m_shortTerm{kFloorDb}, m_integrated{kFloorDb}, m_truePeakDb{kFloorDb};

    std::array<std::atomic<float>, kSpectrumSize> m_ring{};
    std::atomic<std::uint32_t> m_ringAt{0};
    std::atomic<double> m_ringRate{0};

    mutable std::mutex m_readLock;
    Fft m_fft;
    mutable std::vector<Fft::Complex> m_scratch;
    std::vector<float> m_window;
};
