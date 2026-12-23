#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "AudioModule.h"

// Dinâmica de pós-produção: Studio Compressor e Maximizer.
//
// ORIGEM
// Portados do SoundCraft (soundcraft-dsp/src/plugins/dynamics.rs, licença
// MIT, ver third_party/SOUNDCRAFT_DSP_LICENSE-MIT). Os dois detectam o par
// L/R junto (o canal mais alto manda num ganho só), então a imagem estéreo
// não anda quando um lado bate mais forte. Por isso os dois se declaram
// estéreo: a cadeia entrega L e R juntos e não clona o módulo por canal.
// Num caminho mono, process() faz o mesmo com um canal.
//
// STUDIO COMPRESSOR
// Compressor feed-forward no domínio de dB, joelho suave, ataque e
// release independentes. O detector passa por um passa-altas (Detector HP)
// para o grave da palhetada não bombear o resto. Mix faz compressão
// paralela: mistura o sinal seco com o comprimido.
//
// MAXIMIZER
// Limitador brickwall com 1,5 ms de antecipação. O sinal é empurrado em
// -Threshold dB e nunca passa do Ceiling. O ganho é o mínimo pedido dentro
// da janela de antecipação seguido de uma média móvel do mesmo tamanho:
// ele começa a baixar antes de o pico chegar à saída, sem estalo.

// Redução de ganho para a tela: o último bloco e o maior valor desde a
// última leitura. Um só escritor (áudio) e um só leitor (a tela).
class GainReductionMeter
{
public:
    float gainReductionDb() const { return m_last.load(std::memory_order_relaxed); }
    // Maior redução desde a leitura anterior; zera a janela.
    float takeGainReductionDb() { return m_peak.exchange(0.0f, std::memory_order_relaxed); }

protected:
    void publish(float reductionDb)
    {
        m_last.store(reductionDb, std::memory_order_relaxed);
        if (reductionDb > m_peak.load(std::memory_order_relaxed))
            m_peak.store(reductionDb, std::memory_order_relaxed);
    }
    void clearMeter()
    {
        m_last.store(0.0f, std::memory_order_relaxed);
        m_peak.store(0.0f, std::memory_order_relaxed);
    }

private:
    std::atomic<float> m_last{0.0f}, m_peak{0.0f};
};

// Redução de ganho de um módulo de dinâmica de estúdio; -1 se não for um.
float takeGainReductionDb(AudioModule& module);

class StudioCompressor : public AudioModule, public GainReductionMeter
{
public:
    StudioCompressor();

    const char* name() const override;
    bool isStereo() const override { return true; }
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

    // Redução estática em dB para um nível de entrada, sem balística.
    static float staticReductionDb(float levelDb, float threshold, float ratio, float knee);

private:
    struct HighPass
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process(float x);
    };
    void update();
    void run(float* left, float* right, std::size_t frames);

    double m_sampleRate = 48000.0;
    float m_attack = 0, m_release = 0, m_smooth = 0;
    float m_reduction = 0;
    float m_makeup = 1, m_mix = 1;
    float m_detectorHz = -1;
    HighPass m_hpLeft, m_hpRight;
};

class Maximizer : public AudioModule, public GainReductionMeter
{
public:
    Maximizer();

    const char* name() const override;
    bool isStereo() const override { return true; }
    std::size_t latencySamples() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

private:
    float windowMin(float request);
    void run(float* left, float* right, std::size_t frames);

    double m_sampleRate = 48000.0;
    std::size_t m_lookahead = 1;
    // Linhas de atraso de L e R, anéis de m_lookahead + 1 amostras.
    std::vector<float> m_delayLeft, m_delayRight;
    std::size_t m_delayAt = 0;
    // Mínimo da janela: fila monotônica de (instante, pedido).
    std::vector<std::uint64_t> m_windowTime;
    std::vector<float> m_windowValue;
    std::size_t m_windowHead = 0, m_windowLength = 0;
    std::uint64_t m_clock = 0;
    // Média móvel do ganho.
    std::vector<float> m_smooth;
    std::size_t m_smoothAt = 0;
    double m_sum = 1;
    float m_held = 1, m_release = 0;
    float m_drive = 1, m_driveStep = 0;
};
