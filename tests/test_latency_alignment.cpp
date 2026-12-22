// Testes da compensação de latência por caminho.
//
// Os impulsos mostram onde cada caminho chega. Um módulo de teste atrasa o
// sinal e declara um atraso que pode ser diferente do real: o declarado é
// latência a compensar, e o resto é atraso acústico, que fica.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "Clipper.h"
#include "FixedDelay.h"
#include "GainProcessor.h"
#include "GearLibrary.h"
#include "ModuleChain.h"
#include "ParallelMarker.h"
#include "Preset.h"
#include "test_helpers.h"

namespace
{
constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;
using Kind = ParallelMarker::Kind;

// Atraso puro: `actual` amostras reais, `declared` declaradas.
class DelayProbe : public AudioModule
{
public:
    DelayProbe(std::size_t declared, std::size_t actual) : m_declared(declared) { m_delay.prepare(actual); }
    const char* name() const override { return "DelayProbe"; }
    std::size_t latencySamples() const override { return m_declared; }
    void reset() override { m_delay.reset(); }
    void process(std::vector<float>& buffer) override { m_delay.process(buffer); }

private:
    std::size_t m_declared;
    FixedDelay m_delay;
};

std::unique_ptr<AudioModule> probe(std::size_t declared, std::size_t actual) { return std::make_unique<DelayProbe>(declared, actual); }
std::unique_ptr<AudioModule> probe(std::size_t latency) { return probe(latency, latency); }
std::unique_ptr<AudioModule> marker(Kind kind) { return std::make_unique<ParallelMarker>(kind); }

std::vector<float> impulseThrough(ModuleChain& chain, std::size_t length = 256)
{
    std::vector<float> buffer(length, 0.0f);
    buffer[0] = 1.0f;
    chain.process(buffer);
    return buffer;
}

// Posições com amostra diferente de zero.
std::vector<std::size_t> arrivals(const std::vector<float>& signal)
{
    std::vector<std::size_t> result;
    for (std::size_t i = 0; i < signal.size(); ++i)
        if (std::fabs(signal[i]) > 1e-6f) result.push_back(i);
    return result;
}

std::string list(const std::vector<std::size_t>& values)
{
    std::string text;
    for (std::size_t value : values) text += (text.empty() ? "" : ",") + std::to_string(value);
    return text.empty() ? "nada" : text;
}
}

// Um caminho com 31 amostras e outro limpo chegam juntos ao Merge.
void testLanesAlignAtMerge()
{
    std::cout << "caminhos paralelos chegam juntos\n";

    ModuleChain chain;
    chain.add(marker(Kind::Split));
    chain.add(probe(31));
    chain.add(marker(Kind::Branch));
    chain.add(marker(Kind::Merge));
    chain.prepare(kRate, 256);
    const auto output = impulseThrough(chain);
    check(arrivals(output) == std::vector<std::size_t>{31}, "um so impulso em 31 (" + list(arrivals(output)) + ")");
    check(std::fabs(output[31] - 2.0f) < 1e-6f, "os dois caminhos somam no mesmo instante");
    check(chain.latencySamples() == 31, "latencia da cadeia e a do caminho mais longo");

    // Três caminhos de 31, 62 e 0: todos vão para 62.
    ModuleChain three;
    three.add(probe(5));
    three.add(marker(Kind::Split));
    three.add(probe(31));
    three.add(marker(Kind::Branch));
    three.add(probe(31));
    three.add(probe(31));
    three.add(marker(Kind::Branch));
    three.add(marker(Kind::Merge));
    three.add(std::make_unique<GainProcessor>());  // depois do Merge, a cadeia clona o módulo
    three.prepare(kRate, 64);
    std::vector<float> buffer(256, 0.0f);
    buffer[0] = 1.0f;
    std::vector<float> output3;
    for (std::size_t at = 0; at < buffer.size(); at += 64)
    {
        std::vector<float> block(buffer.begin() + static_cast<std::ptrdiff_t>(at),
                                 buffer.begin() + static_cast<std::ptrdiff_t>(at + 64));
        three.process(block);
        output3.insert(output3.end(), block.begin(), block.end());
    }
    check(arrivals(output3) == std::vector<std::size_t>{67}, "tres caminhos alinhados em 5 + 62, em blocos de 64 ("
          + list(arrivals(output3)) + ")");
    check(three.latencySamples() == 67, "latencia 67");
}

// O atraso que o módulo não declara, como o tempo de voo de uma IR ou um
// eco, não é compensado: a diferença entre os caminhos fica.
void testAcousticDelayIsKept()
{
    std::cout << "atraso acustico nao e compensado\n";

    ModuleChain chain;
    chain.add(marker(Kind::Split));
    chain.add(probe(31));
    chain.add(marker(Kind::Branch));
    chain.add(probe(0, 10));
    chain.add(marker(Kind::Merge));
    chain.prepare(kRate, 256);
    const auto output = impulseThrough(chain);
    check(arrivals(output) == std::vector<std::size_t>{31, 41}, "caminho A em 31, B em 31 + 10 (" + list(arrivals(output)) + ")");
    check(chain.latencySamples() == 31, "so a latencia declarada entra na conta");
}

// As mesmas regras do processamento para estruturas malformadas.
void testMalformedSectionsFollowTheProcessing()
{
    std::cout << "trechos sem Merge, Split dentro de trecho e marcadores soltos\n";

    ModuleChain open;
    open.add(marker(Kind::Branch));
    open.add(probe(3));
    open.add(marker(Kind::Merge));
    open.add(marker(Kind::Split));
    open.add(probe(31));
    open.add(marker(Kind::Split));
    open.add(probe(10));
    open.prepare(kRate, 256);
    const auto output = impulseThrough(open);
    check(arrivals(output) == std::vector<std::size_t>{34}, "Split dentro do trecho abre caminho e o fim fecha ("
          + list(arrivals(output)) + ")");
    check(open.latencySamples() == 34, "latencia 3 + 31");
}

// Bypass, mudo e solo não mudam o alinhamento: o módulo desligado passa o
// sinal seco com a sua latência.
void testBypassAndMuteKeepTheLatency()
{
    std::cout << "bypass e mudo mantem o alinhamento\n";

    ModuleChain chain;
    chain.add(marker(Kind::Split));
    chain.add(probe(31));
    chain.add(marker(Kind::Branch));
    chain.add(probe(0, 4));
    chain.add(marker(Kind::Merge));
    chain.prepare(kRate, 256);
    chain.setBypassed(1, true);
    check(arrivals(impulseThrough(chain)) == std::vector<std::size_t>{31, 35}, "modulo em bypass ainda chega em 31");
    check(chain.latencySamples() == 31, "bypass nao muda a latencia");

    chain.reset();
    chain.setBypassed(1, false);
    chain.setBypassed(0, true);
    const auto muted = impulseThrough(chain);
    check(arrivals(muted) == std::vector<std::size_t>{35}, "com o caminho A mudo, B continua em 31 + 4 ("
          + list(arrivals(muted)) + ")");
    check(chain.latencySamples() == 31, "caminho mudo continua na conta");
}

// Na rampa do bypass suave, o seco e o processado chegam juntos: um seno
// não cai de volume no meio da troca. Sem alinhar, 31 amostras em 1 kHz
// somariam com 232° de fase, uma queda de 7 dB no meio da rampa.
void testSoftBypassHasNoCombDip()
{
    std::cout << "rampa do bypass sem cancelamento\n";

    for (bool turningOff : {true, false})
    {
        ModuleChain chain;
        chain.add(std::make_unique<Clipper>());  // limiar 1: linear para um seno de 0,5
        chain.setBypassSettings({BypassMode::Smooth, false, 10});
        chain.prepare(kRate, 64);
        if (!turningOff) chain.setBypassed(0, true);

        std::vector<float> output;
        for (std::size_t block = 0; block < 60; ++block)
        {
            if (block == 30)
                chain.pushCommand({Command::Type::SetBypass, 0, 0, turningOff ? 1.0f : 0.0f});
            std::vector<float> buffer(64);
            for (std::size_t i = 0; i < buffer.size(); ++i)
                buffer[i] = 0.5f * static_cast<float>(std::sin(2.0 * kPi * 1000.0 * static_cast<double>(block * 64 + i) / kRate));
            chain.process(buffer);
            output.insert(output.end(), buffer.begin(), buffer.end());
        }
        // Pico de cada período de 48 amostras, da metade em diante.
        float lowest = 1.0f, highest = 0.0f;
        for (std::size_t start = 960; start + 48 <= output.size(); start += 48)
        {
            float peak = 0.0f;
            for (std::size_t i = start; i < start + 48; ++i) peak = std::max(peak, std::fabs(output[i]));
            lowest = std::min(lowest, peak);
            highest = std::max(highest, peak);
        }
        check(lowest > 0.49f && highest < 0.51f, std::string(turningOff ? "desligando" : "ligando")
              + ": volume constante na rampa (" + std::to_string(lowest) + " a " + std::to_string(highest) + ")");
    }
}

// Depois do Merge, o bypass atrasa os dois canais do mesmo jeito.
void testStereoBypassAfterMerge()
{
    std::cout << "bypass depois do Merge, em estereo\n";

    ModuleChain chain;
    chain.add(marker(Kind::Split));
    chain.add(marker(Kind::Merge));
    chain.add(std::make_unique<Clipper>());
    chain.prepare(kRate, 256);
    chain.setBypassed(2, true);
    std::vector<float> left(256, 0.0f), right(256, 0.0f);
    left[0] = 1.0f;
    chain.processStereo(left, right);
    check(arrivals(left) == std::vector<std::size_t>{31} && arrivals(right) == std::vector<std::size_t>{31},
          "L e R em 31 (" + list(arrivals(left)) + " / " + list(arrivals(right)) + ")");
}

// Com equipamentos do catálogo: um Brit 800 (62 amostras) num caminho e um
// caminho limpo no outro. O caminho limpo sai atrasado em 62.
void testCatalogAmpAgainstCleanLane()
{
    std::cout << "Brit 800 em paralelo com um caminho limpo\n";

    GearLibrary library;
    const Preset amp = library.buildSignalChain({"amp.brit-800"}, "Amp");
    Preset preset;
    preset.modules.push_back({"Split", false, {}, {}});
    for (const auto& module : amp.modules) preset.modules.push_back(module);
    preset.modules.push_back({"Branch", false, {}, {}});
    preset.modules.push_back({"Gain", false, {{"gain", 1.0f}}, {}});
    preset.modules.push_back({"Merge", false, {}, {}});

    ModuleChain chain;
    preset::apply(preset, chain);
    chain.prepare(kRate, 256);
    check(chain.latencySamples() == 62, "latencia do amp: pre e potencia");
    chain.setBypassed(0, true);  // só o caminho limpo soa
    const auto clean = impulseThrough(chain);
    check(arrivals(clean) == std::vector<std::size_t>{62}, "caminho limpo atrasado em 62 (" + list(arrivals(clean)) + ")");
}

int main()
{
    std::cout << "\n=== testes do alinhamento de latencia ===\n\n";

    testLanesAlignAtMerge();
    testAcousticDelayIsKept();
    testMalformedSectionsFollowTheProcessing();
    testBypassAndMuteKeepTheLatency();
    testSoftBypassHasNoCombDip();
    testStereoBypassAfterMerge();
    testCatalogAmpAgainstCleanLane();

    return reportResults();
}
