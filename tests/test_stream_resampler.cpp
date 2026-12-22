#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "StreamResampler.h"
#include "test_helpers.h"

// Conversão de taxa em fluxo usada pelo NAM quando o motor roda numa taxa
// diferente da do modelo. Os testes passam o sinal por ida e volta com um
// processador identidade: a saída deve ser a entrada atrasada pela latência
// declarada, com blocos de qualquer tamanho e sem faltar amostra na fila.

namespace
{
constexpr double kPi = 3.14159265358979323846;

std::vector<float> sine(double frequency, double rate, std::size_t length, double amplitude = 0.5)
{
    std::vector<float> signal(length);
    for (std::size_t i = 0; i < length; ++i)
        signal[i] = static_cast<float>(amplitude * std::sin(2.0 * kPi * frequency * static_cast<double>(i) / rate));
    return signal;
}

// Passa o sinal pelo adaptador em blocos de tamanho aleatório entre 1 e maxBlock.
std::vector<float> roundTrip(RateAdapter& adapter, std::vector<float> signal, int maxBlock, unsigned seed)
{
    std::mt19937 random(seed);
    std::uniform_int_distribution<int> size(1, maxBlock);
    std::size_t offset = 0;
    while (offset < signal.size())
    {
        const int frames = static_cast<int>(std::min<std::size_t>(signal.size() - offset, static_cast<std::size_t>(size(random))));
        adapter.process(signal.data() + offset, frames, [](float*, int) {});
        offset += static_cast<std::size_t>(frames);
    }
    return signal;
}

// Erro da saída contra a entrada atrasada, em dB relativos à entrada.
double errorDb(const std::vector<float>& input, const std::vector<float>& output, std::size_t delay, std::size_t skip)
{
    double error = 0.0;
    double power = 0.0;
    for (std::size_t i = skip; i < output.size(); ++i)
    {
        const double expected = input[i - delay];
        error += (output[i] - expected) * (output[i] - expected);
        power += expected * expected;
    }
    return 10.0 * std::log10(error / power + 1e-30);
}

std::string db(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f dB", value);
    return text;
}

void testRoundTrip(double engineRate, double modelRate, double maxErrorDb)
{
    const std::string label = std::to_string(static_cast<int>(engineRate)) + " -> "
                              + std::to_string(static_cast<int>(modelRate)) + " Hz";
    const int maxBlock = 256;
    for (const double frequency : {100.0, 1000.0, 8000.0, 15000.0})
    {
        RateAdapter adapter;
        adapter.prepare(engineRate, modelRate, maxBlock);
        const std::size_t length = static_cast<std::size_t>(engineRate * 0.5);
        const std::vector<float> input = sine(frequency, engineRate, length);
        const std::vector<float> output = roundTrip(adapter, input, maxBlock, static_cast<unsigned>(frequency));
        const std::size_t delay = static_cast<std::size_t>(adapter.latencySamples());
        const double error = errorDb(input, output, delay, delay + 2048);
        std::cout << "  " << label << ", " << frequency << " Hz: erro " << db(error) << ", atraso " << delay << "\n";
        check(error < maxErrorDb, label + ": seno de " + std::to_string(static_cast<int>(frequency))
                                      + " Hz volta igual, atrasado pela latência declarada");
        check(adapter.underruns() == 0, label + ": a fila nunca fica sem amostras");
    }

    RateAdapter adapter;
    adapter.prepare(engineRate, modelRate, maxBlock);
    std::vector<float> impulse(4096, 0.0f);
    impulse[1000] = 1.0f;
    const std::vector<float> response = roundTrip(adapter, impulse, maxBlock, 7);
    const auto peak = std::max_element(response.begin(), response.end(),
                                       [](float a, float b) { return std::abs(a) < std::abs(b); });
    const std::size_t at = static_cast<std::size_t>(peak - response.begin());
    check(at == 1000 + static_cast<std::size_t>(adapter.latencySamples()),
          label + ": o pico do impulso sai exatamente na latência declarada");
    // O impulso passa pela banda da menor taxa, com corte em 92% da Nyquist
    // dela; o pico é a fração da banda do motor que sobra.
    const double band = 0.92 * std::min(engineRate, modelRate) / engineRate;
    check(std::abs(*peak - band) < 0.05 * band, label + ": o pico do impulso tem a altura da banda que sobra");

    std::vector<float> constant(8192, 0.25f);
    const std::vector<float> settled = roundTrip(adapter, constant, maxBlock, 9);
    bool flat = true;
    for (std::size_t i = 4096; i < settled.size(); ++i)
        flat = flat && std::abs(settled[i] - 0.25f) < 1e-5f;
    check(flat, label + ": DC passa com ganho exato de 1");
}

void testAliasing()
{
    // 48 → 44,1 kHz: um tom de 23,5 kHz fica acima da nova Nyquist (22,05 kHz)
    // e precisa ser filtrado, não espelhado em 20,6 kHz.
    StreamResampler down;
    down.prepare(48000.0, 44100.0, 512);
    const std::vector<float> high = sine(23500.0, 48000.0, 48000);
    std::vector<float> output(static_cast<std::size_t>(down.maxOutput(512)) * 100);
    std::size_t produced = 0;
    for (std::size_t offset = 0; offset < high.size(); offset += 512)
    {
        const int frames = static_cast<int>(std::min<std::size_t>(512, high.size() - offset));
        produced += static_cast<std::size_t>(down.process(high.data() + offset, frames, output.data() + produced));
    }
    double power = 0.0;
    for (std::size_t i = 4096; i < produced; ++i)
        power += output[i] * output[i];
    const double level = 10.0 * std::log10(power / static_cast<double>(produced - 4096) / 0.125 + 1e-30);
    std::cout << "  23,5 kHz em 48 -> 44,1 kHz: " << db(level) << "\n";
    check(level < -60.0, "um tom acima da nova Nyquist é filtrado antes de dobrar");
    check(produced > 44000 && produced < 44200, "48 kHz viram 44,1 kHz em quantidade de amostras");
}

void testRejectedRates()
{
    const auto rejected = [](double in, double out) {
        try
        {
            StreamResampler resampler;
            resampler.prepare(in, out, 64);
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    check(rejected(44100.5, 48000.0), "taxa não inteira é recusada");
    check(rejected(0.0, 48000.0), "taxa zero é recusada");
    check(rejected(47999.0, 48000.0), "razão sem forma simples é recusada");
    check(!rejected(11025.0, 48000.0), "11,025 kHz para 48 kHz é aceito");
}
}

int main()
{
    testRoundTrip(44100.0, 48000.0, -70.0);
    testRoundTrip(48000.0, 44100.0, -70.0);
    testRoundTrip(96000.0, 48000.0, -70.0);
    testRoundTrip(48000.0, 96000.0, -70.0);
    testAliasing();
    testRejectedRates();

    std::cout << "\n=== testes da conversão de taxa em fluxo ===\n";
    return failures == 0 ? 0 : 1;
}
