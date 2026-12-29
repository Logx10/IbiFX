// Testes do Flanger.
//
// Com Range em 0, o atraso fica parado no mínimo (0,8 ms) e o efeito vira
// um filtro pente fixo — dá para prever cada vale e cada pico:
// vales em 1/(2τ) = 625 Hz, 1875 Hz...; picos em 1/τ = 1250 Hz, 2500 Hz...
//
// A infra de verificação (check, checkClose, reportResults) vive em
// test_helpers.h, compartilhada com os outros testes.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>

#include "Flanger.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

double fixedCombGainDb(double frequency, float color)
{
    Flanger flanger;
    flanger.setRange(0.0f);
    flanger.setColor(color);
    flanger.prepare(kSampleRate, 512);

    std::vector<float> signal(24000);
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal[i] = 0.1f * static_cast<float>(std::sin(kTwoPi * frequency * static_cast<double>(i) / kSampleRate));
    flanger.process(signal);

    double sum = 0.0;
    for (std::size_t i = signal.size() / 2; i < signal.size(); ++i)
        sum += static_cast<double>(signal[i]) * static_cast<double>(signal[i]);
    const double rms = std::sqrt(sum / static_cast<double>(signal.size() / 2));
    return 20.0 * std::log10(rms / (0.1 / std::sqrt(2.0)));
}

// Processa em blocos e devolve o ganho da fundamental, em dB, entre from e to segundos.
template <typename Effect>
double toneGainDb(Effect& effect, double rate, double hz, double level, double from, double to)
{
    std::vector<float> signal(static_cast<std::size_t>(rate * to));
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal[i] = static_cast<float>(level * std::sin(kTwoPi * hz * static_cast<double>(i) / rate));
    effect.process(signal);
    double re = 0.0, im = 0.0;
    const auto start = static_cast<std::size_t>(rate * from);
    for (std::size_t i = start; i < signal.size(); ++i)
    {
        const double angle = kTwoPi * hz * static_cast<double>(i) / rate;
        re += signal[i] * std::sin(angle);
        im += signal[i] * std::cos(angle);
    }
    return 20.0 * std::log10(2.0 * std::hypot(re, im) / (static_cast<double>(signal.size() - start) * level));
}

std::vector<float> whiteNoise(std::size_t count)
{
    std::vector<float> noise(count);
    unsigned seed = 1;
    for (float& sample : noise) sample = static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f;
    return noise;
}

template <typename Effect>
std::vector<float> inBlocks(Effect& effect, std::vector<float> buffer, std::size_t block)
{
    for (std::size_t start = 0; start < buffer.size(); start += block)
    {
        const auto first = buffer.begin() + static_cast<std::ptrdiff_t>(start);
        std::vector<float> part(first, buffer.begin() + static_cast<std::ptrdiff_t>(std::min(buffer.size(), start + block)));
        effect.process(part);
        std::copy(part.begin(), part.end(), first);
    }
    return buffer;
}

template <typename Effect>
void checkBlocksAndReset(Effect& effect)
{
    const auto noise = whiteNoise(48000);
    const auto whole = inBlocks(effect, noise, 128);
    effect.reset();
    check(whole == inBlocks(effect, noise, 37), "voz 1: o som independe do bloco e o reset limpa tudo");
    check(std::all_of(whole.begin(), whole.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 10.0f; }),
          "voz 1: ruído forte nos ajustes extremos dá saída finita");
}
}

// Sem Color: o vale em 625 Hz some, o pico em 1250 Hz sai inteiro.
void testCombNotchAndPeak()
{
    std::cout << "pente de 0,8 ms: vale em 625 Hz, pico em 1250 Hz\n";

    check(fixedCombGainDb(625.0, 0.0f) < -25.0, "625 Hz cancelado (abaixo de -25 dB)");
    check(std::fabs(fixedCombGainDb(1250.0, 0.0f)) < 0.3, "1250 Hz a 0 dB (+-0,3)");
}

// Com Color c, o atrasado é x·z^-D / (1 - c·z^-D): no pico (z^-D = 1) ele
// vale 1/(1-c). Saída = 0,5·(1 + 1/(1-c)); com c = 0,5, 1,5 = +3,5 dB.
void testColorRaisesThePeakByTheFormula()
{
    std::cout << "Color 0,5 sobe o pico para +3,5 dB\n";

    const double expectedDb = 20.0 * std::log10(0.5 * (1.0 + 1.0 / (1.0 - 0.5)));
    check(std::fabs(fixedCombGainDb(1250.0, 0.5f) - expectedDb) < 0.3, "+3,5 dB em 1250 Hz (+-0,3)");
}

// Os filtros do BBD (Flanger::kBbdFilterHz) ficam dentro da realimentação:
// o pico de 1250 Hz ainda segue a fórmula com Color 0,9, mas o pico do
// pente em 17,5 kHz não ressoa.
void testBbdFiltersKeepColorOutOfTheTop()
{
    std::cout << "Color 0,9 ressoa nos medios e nao no topo do espectro\n";

    const double mid = fixedCombGainDb(1250.0, 0.9f);
    const double top = fixedCombGainDb(17500.0, 0.9f);
    check(std::fabs(mid - 20.0 * std::log10(0.5 * (1.0 + 1.0 / (1.0 - 0.9)))) < 0.5, "+14,8 dB em 1250 Hz (+-0,5)");
    check(top < mid - 15.0, "pico de 17,5 kHz pelo menos 15 dB abaixo");
}

// Color no máximo, Range no máximo, ruído: a realimentação abaixo de 1
// sempre morre — a saída fica finita.
void testMaxColorStaysStable()
{
    std::cout << "Color maximo continua estavel\n";

    Flanger flanger;
    flanger.setRate(10.0f);
    flanger.setRange(1.0f);
    flanger.setColor(0.9f);
    flanger.prepare(kSampleRate, 256);

    float peak = 0.0f;
    unsigned seed = 3u;
    for (int block = 0; block < 400; ++block)
    {
        std::vector<float> buffer(256);
        for (float& sample : buffer)
        {
            seed = seed * 1664525u + 1013904223u;
            sample = static_cast<float>(seed >> 8) / static_cast<float>(1u << 23) - 1.0f;
        }
        flanger.process(buffer);
        for (float sample : buffer)
            peak = std::max(peak, std::isfinite(sample) ? std::fabs(sample) : 1e9f);
    }
    check(peak < 20.0f, "saida finita e limitada");
}

// Voz 1: ganhos medidos na referência com o atraso parado no mínimo. Não são
// saídas deste código.
void testMeasuredVoice()
{
    std::cout << "voz 1: segue a referencia medida\n";
    struct Point { double hz, gain; };
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto gain = [&](double hz, float color, double level) {
            Flanger flanger;
            flanger.setRange(0.0f);
            flanger.setColor(color);
            flanger.findParameter("voice")->setValue(1.0f);
            flanger.prepare(rate, 512);
            return toneGainDb(flanger, rate, hz, level, 0.2, 0.4);
        };
        // A volta do Color leva uma amostra a mais, medida a 48 kHz: a 96 kHz ela
        // dura metade, e os picos agudos sobem um pouco.
        const double tolerance = rate > 50000.0 ? 1.6 : 0.5;
        bool right = true;
        for (const Point& p : {Point{40.0, -2.8}, Point{100.0, 2.1}, Point{300.0, 4.0}, Point{800.0, -12.4},
                               Point{1250.0, -8.9}, Point{2000.0, 5.5}, Point{3150.0, -3.6}})
            right &= std::fabs(gain(p.hz, 0.9f, 0.01) - p.gain) < tolerance;
        check(right, "Color no máximo: ganhos de 40 Hz a 3 kHz seguem a referência");
        check(std::fabs(gain(200.0, 0.0f, 0.01) + 0.2) < 0.4 && std::fabs(gain(1000.0, 0.0f, 0.01) + 24.0) < 2.0,
              "Color no mínimo: grave inteiro e vale de 24 dB em 1 kHz");
        check(std::fabs(gain(1000.0, 0.0f, 1.0) + 11.4) < 0.8, "nota forte satura a cópia e enche o vale");
    }

    Flanger flanger;
    flanger.setRate(10.0f);
    flanger.setRange(1.0f);
    flanger.setColor(0.9f);
    flanger.findParameter("voice")->setValue(1.0f);
    flanger.prepare(kSampleRate, 128);
    checkBlocksAndReset(flanger);
}

int main()
{
    std::cout << "\n=== testes do Flanger ===\n\n";

    testCombNotchAndPeak();
    testColorRaisesThePeakByTheFormula();
    testBbdFiltersKeepColorOutOfTheTop();
    testMaxColorStaysStable();
    testMeasuredVoice();

    return reportResults();
}
