#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <vector>

#include "NoiseGate.h"
#include "test_helpers.h"

namespace
{
constexpr double kRate = 48000.0;
constexpr double kTwoPi = 2.0 * std::numbers::pi;

std::vector<float> tone(double rate, double frequency, float peak, double seconds)
{
    std::vector<float> samples(static_cast<std::size_t>(rate * seconds));
    for (std::size_t n = 0; n < samples.size(); ++n)
        samples[n] = peak * static_cast<float>(std::sin(kTwoPi * frequency * n / rate));
    return samples;
}

double gain(const std::vector<float>& input, const std::vector<float>& output, std::size_t start, std::size_t end)
{
    double dry = 0.0;
    double wet = 0.0;
    for (std::size_t n = start; n < end; ++n)
    {
        dry += static_cast<double>(input[n]) * input[n];
        wet += static_cast<double>(output[n]) * output[n];
    }
    return std::sqrt(wet / dry);
}

void testSilenceResetAndSettings()
{
    NoiseGate gate;
    checkClose(gate.threshold(), 0.005f, "Threshold padrao");
    checkClose(gate.release(), 0.15f, "Release padrao");
    gate.setThreshold(0.01f);
    gate.setRelease(0.3f);
    checkClose(gate.threshold(), 0.01f, "Threshold continua em amplitude");
    checkClose(gate.release(), 0.3f, "Release continua na escala salva");
    gate.prepare(kRate, 128);

    std::vector<float> empty;
    gate.process(empty);
    check(empty.empty(), "buffer vazio");
    std::vector<float> invalid{0.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()};
    gate.process(invalid);
    check(std::all_of(invalid.begin(), invalid.end(), [](float value) { return value == 0.0f; }),
          "silencio e amostras invalidas nao abrem nem contaminam o detector");

    auto note = tone(kRate, 220.0, 0.05f, 0.1);
    gate.process(note);
    gate.reset();
    auto hum = tone(kRate, 60.0, 0.004f, 0.2);
    gate.process(hum);
    check(std::all_of(hum.begin(), hum.end(), [](float value) { return value == 0.0f; }),
          "reset descarrega o detector e fecha o VCA");

    gate.setThreshold(0.0f);
    gate.reset();
    const auto dry = tone(kRate, 220.0, 0.0002f, 0.1);
    auto wet = dry;
    gate.process(wet);
    check(wet == dry, "Threshold no minimo deixa passar integralmente");
}

void testFastAttackAndWeakNotes()
{
    NoiseGate gate;
    gate.prepare(kRate, 128);
    std::vector<float> step(48, 0.25f);
    gate.process(step);
    check(step.front() < 0.25f && step[24] == 0.25f, "o capacitor carrega e o VCA abre em meio milissegundo");

    for (double frequency : {82.0, 220.0})
    {
        const auto input = tone(kRate, frequency, 0.01f, 0.2);
        auto output = input;
        gate.reset();
        gate.process(output);
        check(gain(input, output, input.size() / 2, input.size()) > 0.995,
              "corda grave e nota fraca passam sem modular os ciclos");
    }

    const auto weak = tone(kRate, 220.0, 0.0065f, 0.2);
    auto output = weak;
    gate.reset();
    gate.process(output);
    check(gain(weak, output, 240, 480) > 0.8, "palhetada fraca abre a partir do estado fechado");
    gate.setThreshold(0.015f);
    gate.reset();
    output = weak;
    gate.process(output);
    check(gain(weak, output, 240, 480) == 0.0, "Threshold alto ainda permite fechar sobre um sinal fraco");
}

void testDecayFollowsTheCapacitor()
{
    NoiseGate gate;
    gate.prepare(kRate, 128);
    auto attack = tone(kRate, 220.0, 0.10f, 0.2);
    gate.process(attack);

    // Após acomodar o passa-alta de detecção, o nível DC serve apenas
    // como sonda do ganho. O VCA é linear na faixa de fechamento.
    constexpr float probe = 0.0004f;
    std::vector<float> tail(6720, probe);
    gate.process(tail);
    const double initial = tail.back() / probe;
    check(initial > 0.1 && initial < 0.99, "primeira medicao no trecho linear do VCA");

    std::vector<float> later(1200, probe);
    gate.process(later);
    constexpr double rc = 4.7e-6 * (4700.0 + 250000.0 * (0.15 - 0.01) / (1.0 - 0.01));
    const double expected = (initial + 0.76) * std::exp(-static_cast<double>(later.size()) / kRate / rc) - 0.76;
    check(std::abs(later.back() / probe - expected) < 0.004, "queda segue o RC de Decay na excursao linear");

    std::vector<float> silence(14400, probe);
    gate.process(silence);
    check(silence.back() == 0.0f, "VCA silencia de novo depois de descarregar");
}

void testNoiseBetweenNotesAndBlockInvariance()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        auto input = tone(rate, 220.0, 0.1f, 0.2);
        auto pause = tone(rate, 60.0, 0.001f, 0.6);
        input.insert(input.end(), pause.begin(), pause.end());

        const auto render = [&](int blockSize, float release) {
            NoiseGate gate;
            gate.setRelease(release);
            gate.prepare(rate, blockSize);
            std::vector<float> output;
            for (std::size_t start = 0; start < input.size(); start += blockSize)
            {
                const auto end = std::min(input.size(), start + blockSize);
                std::vector<float> block(input.begin() + start, input.begin() + end);
                gate.process(block);
                output.insert(output.end(), block.begin(), block.end());
            }
            return output;
        };

        const auto fast = render(128, 0.01f);
        const auto normal = render(128, 0.15f);
        const auto slow = render(128, 1.0f);
        const auto window = [&](const auto& output, double start, double end) {
            return gain(input, output, static_cast<std::size_t>(start * rate), static_cast<std::size_t>(end * rate));
        };

        check(window(fast, 0.27, 0.3) == 0.0 && window(normal, 0.27, 0.3) > 0.9,
              "Release curto limpa a pausa menor, Release padrao preserva mais a cauda");
        check(window(normal, 0.54, 0.57) == 0.0 && window(slow, 0.54, 0.57) > 0.9,
              "Release longo sustenta a transicao antes de fechar");
        check(normal == render(64, 0.15f), "a curva de Decay independe do tamanho do bloco");
    }
}

void testBendWithAmplitudeBeatingKeepsSustain()
{
    NoiseGate gate;
    gate.setRelease(0.1f);
    gate.prepare(kRate, 128);

    std::vector<float> input(static_cast<std::size_t>(kRate * 2.0));
    double phase = 0.0;
    for (std::size_t n = 0; n < input.size(); ++n)
    {
        const double t = n / kRate;
        const double frequency = 440.0 * std::pow(2.0, std::min(t, 1.0) * 2.0 / 12.0);
        phase += kTwoPi * frequency / kRate;
        const double amplitude = t < 0.15 ? 0.025 : 0.0055 + 0.002 * std::cos(kTwoPi * 6.0 * t);
        input[n] = static_cast<float>(amplitude * std::sin(phase));
    }
    auto output = input;
    gate.process(output);
    check(gain(input, output, 24000, input.size()) > 0.99, "bend com batimentos conserva o sustain");
}
}

int main()
{
    testSilenceResetAndSettings();
    testFastAttackAndWeakNotes();
    testDecayFollowsTheCapacitor();
    testNoiseBetweenNotesAndBlockInvariance();
    testBendWithAmplitudeBeatingKeepsSustain();
    return reportResults();
}
