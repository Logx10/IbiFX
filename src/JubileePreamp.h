#pragma once

#include <array>
#include <vector>

#include "BritPreamp.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"
#include "VoiceFilter.h"

// JubileePreamp — o pré do Brit Silver, com os canais do painel.
//
// Os três canais seguem o esquema do 2555 (docs/canais-jubilee.md):
//
//   V1A -> 22 nF -> Gain de 1M com bright de 1 nF -> 100k -> V1B
//   placa de V1B -> 22 nF -> 220k -> S -> 220k -> grade de V1B
//   S -> 110k -> V2A, com 1M de realimentação -> 1/11 do loop -> V2B -> EQ
//   placa de V1B -> 22 nF -> 47k -> LEDs -> Lead Master -> 47k -> grade de V2A
//
// O QUE ISSO MUDA NO SOM
// - No Lead, o relé aterra o ponto S: V1B amplifica ~50 vezes e bate nos LEDs,
//   que cortam um lado da onda antes do outro. No Rhythm, ele aterra os LEDs e
//   solta S: a mesma válvula passa a ter realimentação e só amplifica ~4 vezes.
//   É por isso que limpa.
// - O Rhythm Clip liga S a dois diodos comuns, que seguram o sinal em ~0,6 V.
//
// CUSTO
// A realimentação amarra V1B, V2A e os diodos num sistema só. A parte linear
// é resolvida fora do laço (setCircuit); por amostra sobram até dez capacitores
// e Newton em até seis correntes. Só o canal escolhido é calculado.
class JubileePreamp : public OversampledModule
{
public:
    // A ordem é gravada nos presets.
    enum Channel { Lead = 0, Rhythm, RhythmClip };

    JubileePreamp();

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Posição dos botões e do relé. clip: quanto da chave Rhythm Clip está
    // fechada, de 0 a 1. master só age no Lead.
    struct Panel
    {
        bool lead = true;
        double wiper = 0.1, clip = 0.0, master = 0.5;
    };

    // V1B, V2A, os diodos, os LEDs e a rede entre eles. Tensões e correntes em
    // desvio do repouso, para o silêncio continuar em zero.
    class Core
    {
    public:
        void prepare(double step, const Panel& panel);
        void reset();
        void setCircuit(const Panel& panel);
        double process(double volts);  // placa de V1A -> saída de V2A
        int iterations() const { return m_iterations; }  // da última amostra

        // Os LEDs são o último capacitor e o último ramo: no Rhythm, estão
        // aterrados e ficam fora da conta.
        static constexpr std::size_t kCaps = 10, kPorts = 6;

    private:
        using Ports = std::array<double, kPorts>;
        static void currents(const Ports& volts, Ports& amps, std::array<Ports, kPorts>& slope, bool lead);
        template <std::size_t caps, std::size_t ports>
        double solveSample(double volts);

        double m_step = 1.0;
        bool m_lead = true;
        Ports m_restVolts{}, m_restAmps{}, m_volts{};
        std::array<double, kCaps> m_caps{};
        // u = U x + ui*v - K i;  x' = X x + xi*v - N i;  y = Y x + yi*v - M i
        std::array<std::array<double, kCaps>, kPorts> m_portCaps{};
        Ports m_portInput{};
        std::array<Ports, kPorts> m_portAmps{};
        std::array<std::array<double, kCaps>, kCaps> m_capCaps{};
        std::array<double, kCaps> m_capInput{};
        std::array<Ports, kCaps> m_capAmps{};
        std::array<double, kCaps> m_outCaps{};
        double m_outInput = 0.0;
        Ports m_outAmps{};
        int m_iterations = 0;
    };

private:
    // O circuito inteiro numa posição do relé: Lead ou os dois Rhythm.
    struct Path
    {
        BritPreamp::Stage first;
        Core core;
        double inputStep = 1.0, input = 0.0;
        double couplingStep = 0.0, couplingVolts = 0.0;
        double topStep = 1.0, top = 0.0, rumbleStep = 0.0;
        std::array<double, 2> rumble{};
        VoiceFilter body;

        void prepare(const Panel& panel, double step);
        void reset(const Panel& panel);
        double process(double input, const Panel& panel);
    };

    Channel channelParameter() const;
    Path& pathOf(Channel channel) { return m_paths[channel == Lead ? 0 : 1]; }
    Panel panelFor(Channel channel) const;
    bool updatePanel();

    std::array<Path, 2> m_paths;
    SmoothedValue m_wiper, m_clip, m_master;
    float m_currentWiper = -1.0f, m_currentClip = 0.0f, m_currentMaster = 0.5f;
    int m_untilUpdate = 0;

    Channel m_channel = Lead, m_previousChannel = Lead;
    int m_fadeLeft = 0, m_fadeLength = 1;
    double m_sampleRate = 48000.0;
};
