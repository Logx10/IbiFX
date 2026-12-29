// Testes do Phaser.
//
// O LFO começa no meio (seno em 0 -> 0,5), então nos primeiros
// milissegundos fc está na média geométrica da faixa: √(141 · 1600) ≈ 475
// Hz. Com o Speed no mínimo (0,1 Hz), ele mal se move em 50 ms, e os vales
// ficam onde a conta do header manda: 0,414 · fc ≈ 197 Hz e 2,414 · fc ≈
// 1147 Hz.
//
// A infra de verificação (check, checkClose, reportResults) vive em
// test_helpers.h, compartilhada com os outros testes.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>

#include "Phaser.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

// Ganho entre 10 e 50 ms — depois de os all-pass assentarem, antes de o
// LFO andar.
double earlyGainDb(double frequency, float feedback)
{
    Phaser phaser;
    phaser.setRate(0.1f);
    phaser.setFeedback(feedback);
    phaser.prepare(kSampleRate, 512);

    std::vector<float> signal(2400);
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal[i] = 0.1f * static_cast<float>(std::sin(kTwoPi * frequency * static_cast<double>(i) / kSampleRate));
    phaser.process(signal);

    double sum = 0.0;
    for (std::size_t i = 480; i < signal.size(); ++i)
        sum += static_cast<double>(signal[i]) * static_cast<double>(signal[i]);
    const double rms = std::sqrt(sum / static_cast<double>(signal.size() - 480));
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

// Os dois vales caem onde a conta dos quatro all-pass prevê; entre eles
// (600 Hz) o sinal passa quase inteiro.
void testNotchesWhereTheMathSays()
{
    std::cout << "vales em 0,414*fc e 2,414*fc\n";

    // O LFO começa no meio do triângulo, que anda linear em Hz.
    const double fc = 0.5 * (141.0 + 1600.0);

    check(earlyGainDb(0.414 * fc, 0.0f) < -15.0, "primeiro vale (~360 Hz) abaixo de -15 dB");
    check(earlyGainDb(2.414 * fc, 0.0f) < -15.0, "segundo vale (~2,1 kHz) abaixo de -15 dB");
    check(earlyGainDb(fc, 0.0f) > -1.0, "no corte, entre os vales, passa a menos de 1 dB");
}

// Com o R28 do block logo (0,417), no corte os estágios 3 e 4 invertem a
// saída e a realimentação negativa vira positiva: o meio sobe
// 0,5·(1 + 1/(1 - 0,417)), cerca de +2,6 dB.
void testR28FeedbackRaisesTheMiddle()
{
    std::cout << "o R28 levanta o meio entre os vales\n";

    const double fc = 0.5 * (141.0 + 1600.0);
    const double expected = 20.0 * std::log10(0.5 * (1.0 + 1.0 / (1.0 - 0.417)));
    check(std::fabs(earlyGainDb(fc, 0.417f) - expected) < 0.3, "+2,6 dB no corte com feedback 0,417");
}

// Sem realimentação, metade seco + metade all-pass nunca passa do volume
// da entrada: |0,5·(1 + e^jφ)| <= 1 para qualquer fase.
void testNoFeedbackNeverBoosts()
{
    std::cout << "sem feedback nao aumenta nenhuma frequencia\n";

    for (double frequency : {100.0, 600.0, 3000.0})
        check(earlyGainDb(frequency, 0.0f) < 0.1, "nada acima de 0 dB");
}

// Feedback no máximo, ruído no talo, LFO rápido: a saída continua finita.
void testMaxFeedbackStaysStable()
{
    std::cout << "feedback maximo continua estavel\n";

    Phaser phaser;
    phaser.setRate(8.0f);
    phaser.setFeedback(0.7f);
    phaser.prepare(kSampleRate, 256);

    float peak = 0.0f;
    unsigned seed = 1u;
    for (int block = 0; block < 400; ++block)
    {
        std::vector<float> buffer(256);
        for (float& sample : buffer)
        {
            seed = seed * 1664525u + 1013904223u;
            sample = static_cast<float>(seed >> 8) / static_cast<float>(1u << 23) - 1.0f;
        }
        phaser.process(buffer);
        for (float sample : buffer)
            peak = std::max(peak, std::isfinite(sample) ? std::fabs(sample) : 1e9f);
    }
    check(peak < 10.0f, "saida finita e limitada");
}

// Voz 1: ganhos medidos na referência com o corte perto de 1.438 Hz, onde o
// LFO desta voz começa. Não são saídas deste código.
void testMeasuredVoice()
{
    std::cout << "voz 1: segue a referencia medida\n";
    struct Point { double hz, gain; };
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto gain = [&](double hz, float feedback) {
            Phaser phaser;
            phaser.setRate(0.1f);
            phaser.setFeedback(feedback);
            phaser.findParameter("voice")->setValue(1.0f);
            phaser.prepare(rate, 512);
            return toneGainDb(phaser, rate, hz, 0.1, 0.01, 0.06);
        };
        bool right = true;
        for (const Point& p : {Point{100.0, 7.2}, Point{200.0, 4.6}, Point{640.0, -7.9}, Point{1000.0, 2.0},
                               Point{1600.0, 6.3}, Point{2500.0, 2.5}, Point{5000.0, 1.7}, Point{10000.0, 4.3}})
            right &= std::fabs(gain(p.hz, 0.368f) - p.gain) < 0.5;
        check(right, "ganhos de 100 Hz a 10 kHz seguem a referência");
        check(gain(500.0, 0.368f) < -11.0 && gain(3200.0, 0.368f) < -7.5, "os dois vales ficam em 500 Hz e 3,2 kHz");
        // Sem Feedback vale a conta do cabeçalho: vale em 0,414·fc e soma cheia em fc.
        check(gain(593.0, 0.0f) < -25.0 && std::fabs(gain(1430.0, 0.0f) - 6.02) < 0.1,
              "sem Feedback, o vale zera e o meio soma em fase");
    }

    Phaser phaser;
    phaser.setRate(8.0f);
    phaser.setFeedback(0.7f);
    phaser.findParameter("voice")->setValue(1.0f);
    phaser.prepare(kSampleRate, 128);
    checkBlocksAndReset(phaser);
}

int main()
{
    std::cout << "\n=== testes do Phaser ===\n\n";

    testNotchesWhereTheMathSays();
    testR28FeedbackRaisesTheMiddle();
    testNoFeedbackNeverBoosts();
    testMaxFeedbackStaysStable();
    testMeasuredVoice();

    return reportResults();
}
