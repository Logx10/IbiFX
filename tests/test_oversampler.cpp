// Testes do Oversampler.
//
// A MEDIDA: QUANTO DA ENERGIA NÃO É HARMÔNICO
// Um seno distorcido só deveria ter energia nos múltiplos da sua frequência
// (os harmônicos). Tudo que aparecer em outra frequência é aliasing — o
// "fizz" que o Oversampler existe para tirar. A frequência do seno é
// escolhida para caber um número inteiro de períodos na janela de análise
// (sem vazamento espectral) E para 48000 não ser múltiplo dela — senão os
// harmônicos espelhados cairiam exatamente em cima dos verdadeiros, e a
// medida não os enxergaria.
//
// A infra de verificação vive em test_helpers.h.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

#include "ModuleChain.h"
#include "Oversampler.h"
#include "Preset.h"
#include "SoftClipper.h"
#include "test_helpers.h"

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kSampleRate = 48000.0;

// Janela de análise e o trecho inicial descartado (o filtro enchendo).
constexpr std::size_t kWindow = 4800;
constexpr std::size_t kSkip = 960;

std::vector<float> sine(double frequency, std::size_t length, float amplitude)
{
    std::vector<float> result(length);
    for (std::size_t i = 0; i < length; ++i)
        result[i] = amplitude * static_cast<float>(std::sin(2.0 * kPi * frequency * static_cast<double>(i) / kSampleRate));
    return result;
}

// Energia fora dos harmônicos, em dB relativos à energia total. bin0 é o
// bin da fundamental na janela de kWindow amostras.
double aliasingDb(const std::vector<float>& signal, std::size_t bin0)
{
    double total = 0.0;
    double aliasing = 0.0;

    for (std::size_t bin = 1; bin <= kWindow / 2; ++bin)
    {
        double real = 0.0;
        double imaginary = 0.0;
        for (std::size_t n = 0; n < kWindow; ++n)
        {
            const double phase = 2.0 * kPi * static_cast<double>(bin * n) / static_cast<double>(kWindow);
            real += signal[kSkip + n] * std::cos(phase);
            imaginary -= signal[kSkip + n] * std::sin(phase);
        }

        const double power = real * real + imaginary * imaginary;
        total += power;
        if (bin % bin0 != 0)
            aliasing += power;
    }

    return 10.0 * std::log10(aliasing / total);
}

double rms(const std::vector<float>& signal)
{
    double sum = 0.0;
    for (std::size_t n = 0; n < kWindow; ++n)
        sum += static_cast<double>(signal[kSkip + n]) * signal[kSkip + n];
    return std::sqrt(sum / static_cast<double>(kWindow));
}
}

// ---------------------------------------------------------------------

// Com uma "curva" que não faz nada, o que entra sai — só atrasado. O volume
// de um seno na faixa audível tem que continuar o mesmo.
void testIdentityCurvePreservesAudibleSignal()
{
    std::cout << "curva identidade: seno audivel passa com o mesmo volume\n";

    for (double frequency : {100.0, 1010.0, 10000.0})
    {
        const std::vector<float> input = sine(frequency, kWindow + kSkip, 0.5f);
        std::vector<float> output(input.size());

        Oversampler oversampler;
        for (std::size_t i = 0; i < input.size(); ++i)
            output[i] = oversampler.process(input[i], [](float x) { return x; });

        const double differenceDb = 20.0 * std::log10(rms(output) / rms(input));
        check(std::fabs(differenceDb) < 0.05,
              std::to_string(static_cast<int>(frequency)) + " Hz com o mesmo volume (+-0.05 dB)");
    }
}

// O motivo de existir: saturar com força um seno de 2,5 kHz sem
// oversampling joga uns -33 dB da energia em frequências que não são
// harmônicos (fizz audível); com ele, isso cai para perto de -115 dB.
void testSaturationAliasingDropsBelowAudibility()
{
    std::cout << "tanh forte num seno de 2,5 kHz: aliasing cai abaixo do audivel\n";

    const std::size_t bin0 = 250;  // 2500 Hz numa janela de 4800 a 48 kHz
    const std::vector<float> input = sine(2500.0, kWindow + kSkip, 0.5f);
    const auto curve = [](float x) { return std::tanh(10.0f * x); };

    std::vector<float> direct(input.size());
    std::vector<float> oversampled(input.size());
    Oversampler oversampler;

    for (std::size_t i = 0; i < input.size(); ++i)
    {
        direct[i] = curve(input[i]);
        oversampled[i] = oversampler.process(input[i], curve);
    }

    const double withoutDb = aliasingDb(direct, bin0);
    const double withDb = aliasingDb(oversampled, bin0);

    std::cout << "    sem oversampling: " << withoutDb << " dB, com: " << withDb << " dB\n";

    check(withoutDb > -40.0, "sem oversampling o aliasing e alto (o problema existe)");
    check(withDb < -90.0, "com oversampling fica abaixo de -90 dB");
}

// Os módulos de distorção já nascem com oversampling ligado — é o caso de
// uso real, montado por preset ou pela GearLibrary.
void testDistortionModulesOversampleByDefault()
{
    std::cout << "SoftClipper ja nasce sobreamostrado\n";

    SoftClipper softClipper;
    check(softClipper.oversampling() == 4, "oversampling de 4x por padrao");

    softClipper.prepare(kSampleRate, 128);
    softClipper.setDrive(10.0f);
    softClipper.reset();

    std::vector<float> buffer = sine(1010.0, kWindow + kSkip, 0.5f);
    softClipper.process(buffer);

    check(aliasingDb(buffer, 101) < -90.0, "seno de 1010 Hz saturado sai sem aliasing (< -90 dB)");
}

void testResetClearsHistory()
{
    std::cout << "reset() esquece o sinal anterior\n";

    Oversampler oversampler;
    for (int i = 0; i < 100; ++i)
        oversampler.process(1.0f, [](float x) { return x; });

    oversampler.reset();

    float worst = 0.0f;
    for (int i = 0; i < 100; ++i)
        worst = std::max(worst, std::fabs(oversampler.process(0.0f, [](float x) { return x; })));

    check(worst == 0.0f, "silencio depois do reset e silencio");
}

// Em todo modo, a curva identidade devolve o impulso inteiro no atraso
// declarado, e DC passa com ganho 1.
void testEveryFactorKeepsTheDeclaredDelay()
{
    std::cout << "cada modo: impulso no atraso declarado e volume preservado\n";

    for (int factor : {1, 2, 4, 8})
    {
        const std::string label = std::to_string(factor) + "x: ";
        Oversampler oversampler(factor);
        check(oversampler.factor() == factor, label + "fator escolhido");

        std::size_t peakAt = 0;
        float peak = 0.0f;
        double sum = 0.0;
        for (std::size_t i = 0; i < 400; ++i)
        {
            const float y = oversampler.process(i == 0 ? 1.0f : 0.0f, [](float x) { return x; });
            sum += y;
            if (std::fabs(y) > peak) { peak = std::fabs(y); peakAt = i; }
        }
        check(peakAt == Oversampler::latencyFor(factor) && peakAt == oversampler.latencySamples(),
              label + "pico em " + std::to_string(Oversampler::latencyFor(factor)) + " amostras");
        check(std::fabs(sum - 1.0) < 1e-5, label + "ganho 1 em DC");

        for (double frequency : {100.0, 1010.0, 10000.0})
        {
            const std::vector<float> input = sine(frequency, kWindow + kSkip, 0.5f);
            std::vector<float> output(input.size());
            oversampler.reset();
            for (std::size_t i = 0; i < input.size(); ++i)
                output[i] = oversampler.process(input[i], [](float x) { return x; });
            check(std::fabs(20.0 * std::log10(rms(output) / rms(input))) < 0.05,
                  label + std::to_string(static_cast<int>(frequency)) + " Hz com o mesmo volume");
        }
    }

    Oversampler oversampler(2);
    check(!oversampler.setFactor(3) && !oversampler.setFactor(16) && oversampler.factor() == 2,
          "fator invalido e recusado e o modo continua");
}

// Cada passo deixa menos aliasing que o anterior num corte seco, cuja
// quina gera harmônicos sem fim. Um tanh suave já chega ao piso da medida
// em 4×.
void testHigherFactorsAliasLess()
{
    std::cout << "corte seco: cada modo espelha menos que o anterior\n";

    const std::vector<float> input = sine(2500.0, kWindow + kSkip, 0.5f);
    const auto curve = [](float x) { return std::clamp(x, -0.1f, 0.1f); };
    double previous = 0.0;
    for (int factor : {1, 2, 4, 8})
    {
        Oversampler oversampler(factor);
        std::vector<float> output(input.size());
        for (std::size_t i = 0; i < input.size(); ++i)
            output[i] = oversampler.process(input[i], curve);
        const double db = aliasingDb(output, 250);
        std::cout << "    " << factor << "x: " << db << " dB\n";
        if (factor > 1)
            check(db < previous - 6.0, std::to_string(factor) + "x espelha 6 dB menos que o modo anterior");
        previous = db;
    }
}

// Todo módulo que sobreamostra aceita os quatro modos, declara o atraso do
// modo e recalcula a taxa interna no prepare(). Trocar o modo de um módulo já
// preparado, prepará-lo de novo e zerá-lo dá o mesmo som de um módulo novo.
void testEveryModuleAcceptsEveryFactor()
{
    std::cout << "todos os modulos com curva aceitam 1x, 2x, 4x e 8x\n";

    const char* types[] = {"Gain", "Clipper", "SoftClipper", "TapeFinish", "ScreamerDrive", "ScreamerTone",
                           "RodentFilter", "RodentDrive", "OrangeTurbo", "YellowDrive", "CleanBoost",
                           "RoundFuzz", "GreenSiberian", "BakersfieldFuzz", "AsymmetricClipper", "NoiseGate",
                           "Compressor", "HighPass", "LowPass", "Delay", "Reverb", "Chorus", "Rotovibe", "Wah",
                           "Phaser", "Flanger", "Preamp", "BlackfacePreamp", "BritPreamp", "ModernPreamp", "IronheartPreamp",
                           "IronheartMaster", "ToneStack", "GraphicEQ", "PowerAmp", "Cabinet", "NamModel",
                           "Limiter"};

    // Nota de 220 Hz com harmônicos, como o probe do benchmark.
    std::vector<float> note(static_cast<std::size_t>(0.3 * kSampleRate));
    for (std::size_t n = 0; n < note.size(); ++n)
    {
        const double t = static_cast<double>(n) / kSampleRate;
        note[n] = static_cast<float>(0.3 * std::exp(-4.0 * t)
                                     * (std::sin(2.0 * kPi * 220.0 * t) + 0.5 * std::sin(2.0 * kPi * 660.0 * t)));
    }
    const auto render = [&](AudioModule& module) {
        std::vector<float> output;
        std::vector<float> block;
        for (std::size_t at = 0; at < note.size(); at += 128)
        {
            block.assign(note.begin() + static_cast<std::ptrdiff_t>(at),
                         note.begin() + static_cast<std::ptrdiff_t>(std::min(note.size(), at + 128)));
            module.process(block);
            output.insert(output.end(), block.begin(), block.end());
        }
        return output;
    };
    const auto create = [](const std::string& type) {
        Preset single;
        single.modules.push_back({type, false, {}, {}});
        ModuleChain chain;
        preset::apply(single, chain);
        return preset::cloneModule(chain.moduleAt(0));
    };

    std::size_t oversampled = 0;
    for (const char* type : types)
    {
        auto probe = create(type);
        if (probe->oversampling() == 0)
        {
            check(!probe->setOversampling(2), std::string(type) + " sem curva recusa o modo");
            continue;
        }
        ++oversampled;
        check(probe->oversampling() == Oversampler::kDefaultFactor, std::string(type) + " nasce em 4x");

        bool finite = true, latency = true, same = true, invalid = true;
        for (int factor : {1, 2, 4, 8})
        {
            auto fresh = create(type);
            fresh->setOversampling(factor);
            fresh->prepare(kSampleRate, 128);
            const std::vector<float> expected = render(*fresh);

            auto reused = create(type);
            reused->prepare(kSampleRate, 128);
            render(*reused);
            reused->setOversampling(factor);
            reused->prepare(kSampleRate, 128);
            reused->reset();
            same = same && render(*reused) == expected;

            finite = finite && std::all_of(expected.begin(), expected.end(), [](float x) { return std::isfinite(x); });
            latency = latency && fresh->latencySamples() == Oversampler::latencyFor(factor);
        }
        // Pequeno sinal em 1 kHz: com a taxa interna certa, 4× e 8× dão o
        // mesmo ganho. Um filtro interno preso à taxa de 4× mudaria em 8×.
        std::vector<double> gains;
        for (int factor : {4, 8})
        {
            auto module = create(type);
            module->setOversampling(factor);
            module->prepare(kSampleRate, 128);
            std::vector<float> tone = sine(1000.0, kWindow + kSkip, 0.01f);
            for (std::size_t at = 0; at < tone.size(); at += 120)
            {
                std::vector<float> block(tone.begin() + static_cast<std::ptrdiff_t>(at),
                                         tone.begin() + static_cast<std::ptrdiff_t>(at + 120));
                module->process(block);
                std::copy(block.begin(), block.end(), tone.begin() + static_cast<std::ptrdiff_t>(at));
            }
            gains.push_back(20.0 * std::log10(rms(tone) / (0.01 / std::sqrt(2.0))));
        }
        check(std::fabs(gains[0] - gains[1]) < 0.25,
              std::string(type) + ": 1 kHz com o mesmo ganho em 4x e 8x (" + std::to_string(gains[0] - gains[1]) + " dB)");

        invalid = !probe->setOversampling(3) && probe->oversampling() == Oversampler::kDefaultFactor;
        check(finite, std::string(type) + ": saida finita em todos os modos");
        check(latency, std::string(type) + ": atraso declarado de cada modo");
        check(same, std::string(type) + ": trocar o modo e preparar de novo soa como um modulo novo");
        check(invalid, std::string(type) + ": fator 3 recusado");
    }
    check(oversampled == 19, "19 tipos de modulo sobreamostram (" + std::to_string(oversampled) + ")");
}

int main()
{
    std::cout << "\n=== testes do Oversampler ===\n\n";

    testIdentityCurvePreservesAudibleSignal();
    testSaturationAliasingDropsBelowAudibility();
    testDistortionModulesOversampleByDefault();
    testResetClearsHistory();
    testEveryFactorKeepsTheDeclaredDelay();
    testHigherFactorsAliasLess();
    testEveryModuleAcceptsEveryFactor();

    return reportResults();
}
