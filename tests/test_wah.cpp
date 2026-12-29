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
#include <utility>
#include <vector>

#include "Serialization.h"
#include "Wah.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

double gainAtDb(float position, float depth, double frequency, float range = 0.0f, double rate = kSampleRate,
                int voice = 0)
{
    Wah wah;
    wah.findParameter("voice")->setValue(static_cast<float>(voice));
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

// A voz 1 contra a resposta medida da referência, não contra a nossa conta.
// Os números são dB de ganho lidos nos cliques da medição a 48 kHz.
void testMeasuredVoiceFollowsTheReference()
{
    std::cout << "voz 1 segue a resposta medida da referencia\n";

    struct Curve { float position, depth, range; double gains[8]; };
    constexpr double hz[8] = {60.0, 100.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 6300.0};
    const Curve curves[] = {
        {0.0f, 9.0f, 0.0f, {-8.7, -7.6, 1.6, -3.5, -6.5, -7.2, -8.3, -9.8}},
        {0.5f, 9.0f, 0.0f, {-8.9, -8.0, -5.9, 0.0, 6.0, -2.3, -5.3, -7.7}},
        {1.0f, 9.0f, 0.0f, {-9.0, -8.3, -7.7, -6.4, -2.6, 7.6, 3.5, -1.6}},
        {0.0f, 12.0f, 0.0f, {-14.2, -8.6, 7.7, 0.1, -9.1, -16.0, -23.1, -28.7}},
        {0.5f, 12.0f, 0.0f, {-16.8, -11.7, -2.8, 6.2, 11.8, -0.1, -8.2, -13.9}},
        {1.0f, 12.0f, 0.0f, {-22.8, -17.8, -9.4, -3.1, 3.9, 14.2, 7.2, -0.2}},
        {0.5f, 6.0f, 0.0f, {-4.5, -3.9, -3.4, -1.3, 4.2, -0.9, -2.6, -4.5}},
        {0.5f, 9.0f, 1.0f, {-8.4, -6.9, 0.2, 5.8, -3.0, -5.4, -7.0, -9.0}},
        {1.0f, 12.0f, 1.0f, {-16.8, -11.7, -3.2, 4.0, 14.3, 8.2, -1.0, -6.9}},
    };
    double worst = 0.0;
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (const Curve& curve : curves)
            for (std::size_t i = 0; i < 8; ++i)
                worst = std::max(worst, std::fabs(gainAtDb(curve.position, curve.depth, hz[i], curve.range, rate, 1)
                                                  - curve.gains[i]));
    std::cout << "  pior diferenca " << worst << " dB\n";
    check(worst < 0.8, "ate 0,8 dB da referencia em 44,1, 48 e 96 kHz");

    // Pico medido no calcanhar, na metade e na ponta.
    for (const auto& [position, peak] : {std::pair{0.0f, 305.0f}, {0.25f, 405.0f}, {0.49f, 763.0f}, {0.51f, 813.0f}, {0.75f, 1123.0f}, {1.0f, 2393.0f}})
        check(std::fabs(Wah::centerFrequency(position, 0.0f, 1) / peak - 1.0f) < 0.015f, "centro a 1,5% do medido");
    check(std::fabs(Wah::centerFrequency(0.4f, 1.0f, 1) / Wah::centerFrequency(0.4f, 0.0f, 1) - 0.5f) < 1e-4f,
          "a chave de baixo desce uma oitava");
}

// O tamanho do bloco não muda o som, nem com o pedal andando; reset() devolve
// o módulo ao começo.
void testMeasuredVoiceBlocksAndReset()
{
    std::cout << "voz 1: blocos, reset e varredura rapida\n";

    std::vector<float> input(19200);
    for (std::size_t i = 0; i < input.size(); ++i)
        input[i] = 0.4f * static_cast<float>(std::sin(0.031 * static_cast<double>(i)) + std::sin(0.23 * static_cast<double>(i)));
    Wah wah;
    wah.findParameter("voice")->setValue(1.0f);
    wah.prepare(kSampleRate, 960);
    const auto render = [&](std::size_t block) {
        wah.setPosition(0.0f);
        wah.setDepth(9.0f);
        wah.reset();
        std::vector<float> out;
        for (std::size_t start = 0; start < input.size(); start += block)
        {
            // A posição muda a cada 960 amostras, em qualquer tamanho de bloco.
            wah.setPosition(static_cast<float>(start / 960) / 20.0f);
            std::vector<float> part(input.begin() + static_cast<std::ptrdiff_t>(start),
                                    input.begin() + static_cast<std::ptrdiff_t>(std::min(start + block, input.size())));
            wah.process(part);
            out.insert(out.end(), part.begin(), part.end());
        }
        return out;
    };
    const auto whole = render(960);
    double difference = 0.0;
    for (std::size_t block : {1u, 64u, 480u})
    {
        const auto other = render(block);
        for (std::size_t i = 0; i < whole.size(); ++i)
            difference = std::max(difference, static_cast<double>(std::fabs(whole[i] - other[i])));
    }
    check(difference < 1e-5, "mesma saida em blocos de 1, 64, 480 e 960");
    check(render(960) == whole, "reset devolve a mesma saida");

    float peak = 0.0f;
    for (int block = 0; block < 400; ++block)
    {
        wah.setPosition((block / 10) % 2 == 0 ? 0.0f : 1.0f);
        wah.setDepth((block / 23) % 2 == 0 ? 6.0f : 12.0f);
        wah.setRange((block / 37) % 2 == 0 ? 0.0f : 1.0f);
        std::vector<float> buffer(64);
        for (std::size_t i = 0; i < buffer.size(); ++i) buffer[i] = i % 2 == 0 ? 1.0f : -1.0f;
        wah.process(buffer);
        for (float sample : buffer) peak = std::max(peak, std::isfinite(sample) ? std::fabs(sample) : 1e9f);
    }
    check(peak < 20.0f, "varrer rapido nao dispara o filtro");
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
    testMeasuredVoiceFollowsTheReference();
    testMeasuredVoiceBlocksAndReset();

    return reportResults();
}
