#include <algorithm>
#include <cmath>
#include <iostream>
#include <iterator>
#include <vector>

#include "PickupSimulator.h"

namespace
{
int failures = 0;
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

void check(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "FALHOU: " << message << '\n';
        ++failures;
    }
}

double gain(PickupSimulator::Mode mode, double frequency, double tone = 0.0, double level = 0.0)
{
    PickupSimulator simulator;
    simulator.setMode(mode);
    simulator.setTrim(tone, level);
    simulator.prepare(kSampleRate);

    std::vector<float> signal(48000);
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal[i] = static_cast<float>(0.1 * std::sin(kTwoPi * frequency * i / kSampleRate));

    simulator.process(signal);
    double energy = 0.0;
    for (std::size_t i = signal.size() / 2; i < signal.size(); ++i)
        energy += static_cast<double>(signal[i]) * signal[i];
    return std::sqrt(energy / (signal.size() / 2)) / (0.1 / std::sqrt(2.0));
}
}

int main()
{
    PickupSimulator simulator;
    simulator.prepare(kSampleRate);
    std::vector<float> original = {0.125f, -0.5f, 0.0f, 0.75f};
    auto processed = original;
    simulator.process(processed);
    check(processed == original, "Original deve passar sem alterar amostras");

    const double humLow = gain(PickupSimulator::Mode::SingleToHumbucker, 100.0);
    const double humHigh = gain(PickupSimulator::Mode::SingleToHumbucker, 7000.0);
    const double singleLow = gain(PickupSimulator::Mode::HumbuckerToSingle, 100.0);
    const double singleHigh = gain(PickupSimulator::Mode::HumbuckerToSingle, 7000.0);
    check(humLow > 1.7 && humLow < 1.85, "Single para humbucker eleva o nivel em cerca de 5 dB");
    check(humHigh / humLow < 0.75, "Single para humbucker reduz agudos relativos");
    check(singleLow > 0.53 && singleLow < 0.60, "Humbucker para single reduz o nivel em cerca de 5 dB");
    check(singleHigh / singleLow > 1.35, "Humbucker para single aumenta agudos relativos");
    check(std::fabs(humLow * singleLow - 1.0) < 0.02, "Conversoes opostas sao reciprocas");

    simulator.setMode(PickupSimulator::Mode::SingleToHumbucker);
    std::vector<float> steady(960, 0.1f);
    simulator.process(steady);
    check(std::isfinite(steady.back()), "Troca de modo produz sinal finito");
    check(steady.front() < steady.back(), "Modo muda gradualmente");
    check(steady.back() > 0.17f && steady.back() < 0.19f, "Transicao termina no ganho alvo");

    // Posicao e bobinas: a diferenca para o modo simples segue a curva de
    // tools/fit_pickup_position.py (coluna "medio").
    using Mode = PickupSimulator::Mode;
    const auto extra = [](Mode mode, double hz)
    { return 20.0 * std::log10(gain(mode, hz) / gain(Mode::SingleToHumbucker, hz)); };
    struct Point { double hz, bridge, neck; };
    // A curva ondula perto de 1 dB, porque os zeros de cada corda caem em
    // lugares diferentes: vale o erro medio, com um teto por ponto.
    double bridgeError = 0.0, neckError = 0.0;
    constexpr Point points[] = {{101, 0.0, -0.3}, {403, 0.1, 0.0}, {1016, -0.6, -0.5}, {2032, -2.2, -1.5},
                                {2560, -3.5, -1.9}, {3225, -4.7, -2.9}, {4064, -5.2, -3.1}, {5120, -4.3, -3.2}};
    for (const Point& point : points)
    {
        const double bridge = extra(Mode::BridgeHumbucker, point.hz) - point.bridge;
        const double neck = extra(Mode::NeckHumbucker, point.hz) - point.neck;
        check(std::fabs(bridge) < 1.5 && std::fabs(neck) < 1.5, "Humbucker de posicao longe da curva num ponto");
        bridgeError += bridge * bridge;
        neckError += neck * neck;
    }
    check(std::sqrt(bridgeError / std::size(points)) < 0.8, "Humbucker da ponte segue a curva");
    check(std::sqrt(neckError / std::size(points)) < 0.8, "Humbucker do braco segue a curva");

    const auto trim = [](double hz, double tone, double level)
    { return 20.0 * std::log10(gain(Mode::BridgeHumbucker, hz, tone, level) / gain(Mode::BridgeHumbucker, hz)); };
    check(std::fabs(trim(100, 0, -6) + 6.0) < 0.05 && std::fabs(trim(5000, 0, 6) - 6.0) < 0.05, "Volume muda tudo igual");
    check(std::fabs(trim(100, 6, 0)) < 0.2 && trim(8000, 6, 0) > 5.0 && trim(8000, -6, 0) < -4.5, "Brilho muda so os agudos");

    // Em Original os ajustes nao tocam no sinal.
    PickupSimulator untouched;
    untouched.setTrim(6.0, 6.0);
    untouched.prepare(kSampleRate);
    processed = original;
    untouched.process(processed);
    check(processed == original, "Original ignora brilho e volume");

    // Mexer nos ajustes e no modo tocando nao estala: o maior salto entre
    // amostras fica perto do de um seno no maior volume.
    PickupSimulator live;
    live.setMode(Mode::BridgeHumbucker);
    live.prepare(kSampleRate);
    double previous = 0.0, jump = 0.0, peak = 0.0;
    for (int block = 0; block < 400; ++block)
    {
        std::vector<float> chunk(128);
        for (int i = 0; i < 128; ++i)
            chunk[static_cast<std::size_t>(i)] = static_cast<float>(0.1 * std::sin(kTwoPi * 220.0 * (block * 128 + i) / kSampleRate));
        if (block % 20 == 10) live.setTrim(block % 40 == 10 ? 6.0 : -6.0, block % 40 == 10 ? 6.0 : -6.0);
        if (block % 50 == 25) live.setMode(static_cast<Mode>((block / 50) % PickupSimulator::kModes));
        live.process(chunk);
        for (const float sample : chunk)
        {
            if (block > 4) jump = std::max(jump, std::fabs(sample - previous));
            previous = sample;
            peak = std::max(peak, std::fabs(previous));
        }
    }
    check(jump < 1.3 * peak * kTwoPi * 220.0 / kSampleRate, "Ajustes tocando nao estalam");

    std::cout << (failures == 0 ? "pickup simulator: OK\n" : "pickup simulator: falhou\n");
    return failures == 0 ? 0 : 1;
}
