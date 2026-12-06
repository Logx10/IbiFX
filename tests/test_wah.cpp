// Testes do Wah.
//
// Mede o ganho como o ouvido mede: um seno puro passando pelo filtro, RMS
// da saída contra o da entrada, depois de o filtro assentar.
//
// A infra de verificação (check, checkClose, reportResults) vive em
// test_helpers.h, compartilhada com os outros testes.

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

#include "Serialization.h"
#include "Wah.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

double gainAtDb(float position, float depth, double frequency, float range = 0.0f, double rate = kSampleRate)
{
    Wah wah;
    wah.setPosition(position);
    wah.setDepth(depth);
    wah.setRange(range);
    wah.prepare(rate, 512);

    std::vector<float> signal(static_cast<std::size_t>(rate / 2));
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal[i] = 0.1f * static_cast<float>(std::sin(kTwoPi * frequency * static_cast<double>(i) / rate));
    wah.process(signal);

    double sum = 0.0;
    for (std::size_t i = signal.size() / 2; i < signal.size(); ++i)
        sum += static_cast<double>(signal[i]) * static_cast<double>(signal[i]);
    const double rms = std::sqrt(sum / static_cast<double>(signal.size() - signal.size() / 2));
    return 20.0 * std::log10(rms / (0.1 / std::sqrt(2.0)));
}
}

// A faixa do WH-10, com o meio do curso no meio em OITAVAS (a média
// geométrica), não em Hz. A chave de baixo fica uma oitava abaixo.
void testSweepRangeIsExponential()
{
    std::cout << "varredura de 350 Hz a 2,2 kHz, exponencial, e uma oitava abaixo no baixo\n";

    checkClose(Wah::centerFrequency(0.0f), 350.0f, "calcanhar em 350 Hz");
    check(std::fabs(Wah::centerFrequency(1.0f) - 2200.0f) < 0.1f, "ponta em 2200 Hz");
    check(std::fabs(Wah::centerFrequency(0.5f) - std::sqrt(350.0f * 2200.0f)) < 0.5f,
          "meio do curso na media geometrica (~877 Hz)");
    checkClose(Wah::centerFrequency(0.0f, 1.0f), 175.0f, "baixo: calcanhar em 175 Hz");
    check(std::fabs(Wah::centerFrequency(1.0f, 1.0f) - 1100.0f) < 0.1f, "baixo: ponta em 1,1 kHz");
}

// O pico anda com o pé: calcanhar realça o grave, ponta realça o agudo.
void testPeakFollowsThePedal()
{
    std::cout << "o pico anda com o pedal\n";

    const double heelLow = gainAtDb(0.0f, 9.0f, 350.0);
    const double heelHigh = gainAtDb(0.0f, 9.0f, 2200.0);
    const double toeLow = gainAtDb(1.0f, 9.0f, 350.0);
    const double toeHigh = gainAtDb(1.0f, 9.0f, 2200.0);

    check(heelLow - heelHigh > 7.0, "calcanhar: 350 Hz pelo menos 7 dB acima de 2,2 kHz");
    check(toeHigh - toeLow > 7.0, "ponta: 2,2 kHz pelo menos 7 dB acima de 350 Hz");
}

// No centro a saída é x + G·x com G = 10^(Depth/20) - 1: sobe Depth dB, em
// qualquer posição, faixa e taxa de amostragem.
void testDepthIsTheBoostAtTheCenter()
{
    std::cout << "Depth e o reforco no centro, de +6 a +12 dB\n";

    for (double rate : {44100.0, 48000.0, 96000.0})
        for (float depth : {6.0f, 9.0f, 12.0f})
            for (float range : {0.0f, 1.0f})
                for (float position : {0.0f, 0.5f, 1.0f})
                {
                    const double gain = gainAtDb(position, depth, Wah::centerFrequency(position, range), range, rate);
                    check(std::fabs(gain - depth) < 0.2, "reforco no centro igual ao Depth");
                }
}

// Longe do pico o sinal seco passa inteiro: o WH-10 reforça uma faixa em vez
// de cortar o resto como um wah de indutor.
void testFarFromThePeakTheSignalPasses()
{
    std::cout << "longe do pico o sinal passa em 0 dB\n";

    check(std::fabs(gainAtDb(0.0f, 12.0f, 10000.0)) < 0.5, "calcanhar: 10 kHz a 0,5 dB da entrada");
    check(std::fabs(gainAtDb(1.0f, 12.0f, 60.0)) < 0.5, "ponta: 60 Hz a 0,5 dB da entrada");
}

// Presets com o Q antigo migram para o Depth: o padrão 3 vira 9 dB.
void testLegacyResonanceMigratesToDepth()
{
    std::cout << "presets com resonance viram Depth\n";

    const auto migrated = preset::deserialize(
        "preset antigo\nmodule Wah 1\nparam position 0.3\nparam resonance 3\n"
        "module Wah 0\nparam position 1\nparam resonance 10\nmodule Wah 0\nparam resonance 1.5\n");
    const auto value = [&](std::size_t index, const char* id) {
        for (const auto& [name, v] : migrated.modules[index].parameters)
            if (name == id) return v;
        return -1.0f;
    };
    check(migrated.modules[0].bypassed && value(0, "position") == 0.3f && value(0, "depth") == 9.0f
          && value(0, "range") == 0.0f, "Q padrao vira o Depth padrao e o bypass fica");
    check(value(1, "depth") == 12.0f && value(2, "depth") == 6.0f, "extremos do Q viram extremos do Depth");
}

// Pisar no pedal de um extremo ao outro com o sinal no talo não pode fazer
// o filtro disparar — é o caso que a forma TPT existe para aguentar.
void testFastSweepStaysStable()
{
    std::cout << "varrer o pedal rapido nao dispara o filtro\n";

    Wah wah;
    wah.setDepth(12.0f);
    wah.prepare(kSampleRate, 64);

    float peak = 0.0f;
    for (int block = 0; block < 400; ++block)
    {
        wah.setPosition((block / 10) % 2 == 0 ? 0.0f : 1.0f);
        wah.setRange((block / 37) % 2 == 0 ? 0.0f : 1.0f);

        std::vector<float> buffer(64);
        for (std::size_t i = 0; i < buffer.size(); ++i)
            buffer[i] = (i % 2 == 0) ? 1.0f : -1.0f;
        wah.process(buffer);

        for (float sample : buffer)
            peak = std::max(peak, std::isfinite(sample) ? std::fabs(sample) : 1e9f);
    }
    check(peak < 20.0f, "saida finita e limitada");
}

int main()
{
    std::cout << "\n=== testes do Wah ===\n\n";

    testSweepRangeIsExponential();
    testPeakFollowsThePedal();
    testDepthIsTheBoostAtTheCenter();
    testFarFromThePeakTheSignalPasses();
    testLegacyResonanceMigratesToDepth();
    testFastSweepStaysStable();

    return reportResults();
}
