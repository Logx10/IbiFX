#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>

#include "GearLibrary.h"
#include "ModuleChain.h"
#include "Preset.h"
#include "Rotovibe.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

std::vector<float> sineWave(std::size_t count)
{
    std::vector<float> samples(count);
    for (std::size_t i = 0; i < count; ++i)
        samples[i] = 0.5f * static_cast<float>(std::sin(kTwoPi * 440.0 * i / kSampleRate));
    return samples;
}

void set(Rotovibe& effect, const char* id, float value)
{
    effect.findParameter(id)->setValue(value);
}
}

void testModesAndTreadle()
{
    Rotovibe chorus;
    Rotovibe vibrato;
    set(chorus, "mode", 0.0f);
    set(vibrato, "mode", 1.0f);
    chorus.prepare(kSampleRate, 128);
    vibrato.prepare(kSampleRate, 128);

    auto dry = sineWave(24000);
    auto mixed = dry;
    auto wet = dry;
    chorus.process(mixed);
    vibrato.process(wet);

    bool modesCorrect = true;
    for (std::size_t i = 0; i < dry.size(); ++i)
        modesCorrect &= std::fabs(mixed[i] - 0.5f * (dry[i] + wet[i])) < 1e-5f;
    check(modesCorrect, "Chorus mistura dry/wet; Vibrato usa somente wet");

    Rotovibe fast;
    set(fast, "position", 1.0f);
    fast.prepare(kSampleRate, 128);
    auto fastOutput = dry;
    fast.process(fastOutput);
    double difference = 0.0;
    for (std::size_t i = 5000; i < dry.size(); ++i)
        difference += std::fabs(mixed[i] - fastOutput[i]);
    check(difference / 19000.0 > 0.01, "prancha altera a velocidade da modulação");
}

void testResetAndLiveMovement()
{
    Rotovibe effect;
    effect.prepare(kSampleRate, 128);
    auto input = sineWave(4096);
    auto first = input;
    effect.process(first);
    effect.reset();
    auto second = input;
    effect.process(second);
    check(first == second, "reset restaura fase e memória dos filtros");

    set(effect, "position", 1.0f);
    set(effect, "intensity", 1.0f);
    set(effect, "mode", 1.0f);
    auto moved = sineWave(4096);
    effect.process(moved);
    bool finite = true;
    for (float sample : moved)
        finite &= std::isfinite(sample) && std::fabs(sample) < 2.0f;
    check(finite, "movimento em tempo real gera saída finita e limitada");
}

// Voz 1: os alvos parados (Intensity em zero) são ganhos medidos na referência,
// não saídas deste código.
void testMeasuredVoice()
{
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto render = [&](std::vector<float> buffer, float mode, float intensity, float position, std::size_t block) {
            Rotovibe effect;
            set(effect, "voice", 1.0f);
            set(effect, "mode", mode);
            set(effect, "intensity", intensity);
            set(effect, "position", position);
            effect.prepare(rate, static_cast<int>(block));
            for (std::size_t start = 0; start < buffer.size(); start += block)
            {
                const auto first = buffer.begin() + static_cast<std::ptrdiff_t>(start);
                const auto last = buffer.begin() + static_cast<std::ptrdiff_t>(std::min(buffer.size(), start + block));
                std::vector<float> part(first, last);
                effect.process(part);
                std::copy(part.begin(), part.end(), first);
            }
            return buffer;
        };
        const auto tone = [&](double hz, double seconds) {
            std::vector<float> samples(static_cast<std::size_t>(rate * seconds));
            for (std::size_t i = 0; i < samples.size(); ++i)
                samples[i] = 0.25f * static_cast<float>(std::sin(kTwoPi * hz * static_cast<double>(i) / rate));
            return samples;
        };
        const auto gainDb = [&](double hz, float mode) {
            const auto out = render(tone(hz, 1.0), mode, 0.0f, 0.2f, 128);
            double energy = 0.0;
            for (std::size_t i = out.size() / 2; i < out.size(); ++i) energy += static_cast<double>(out[i]) * out[i];
            return 10.0 * std::log10(energy / (static_cast<double>(out.size() - out.size() / 2) * 0.03125));
        };
        struct Point { double hz, chorus, vibrato; };
        bool chorusRight = true, vibratoRight = true;
        for (const Point& point : {Point{125.0, 6.2, 4.6}, Point{200.0, 4.9, 5.3}, Point{500.0, -0.9, 6.4},
                                   Point{2000.0, 5.6, 9.0}, Point{5000.0, 7.7, 6.7}})
        {
            chorusRight &= std::fabs(gainDb(point.hz, 0.0f) - point.chorus) < 0.45;
            vibratoRight &= std::fabs(gainDb(point.hz, 1.0f) - point.vibrato) < 0.35;
        }
        check(chorusRight, "voz 1: Chorus parado segue a referência");
        check(gainDb(800.0, 0.0f) < -11.0, "voz 1: o vale do Chorus fica em 800 Hz");
        check(vibratoRight, "voz 1: Vibrato segue a referência e não corta nada");

        // 4 Hz: um tom de 400 Hz volta ao mesmo ponto a cada quarto de segundo.
        const auto sweep = render(tone(400.0, 1.0), 0.0f, 1.0f, static_cast<float>((4.0 - 0.3) / 7.7), 128);
        const std::size_t period = static_cast<std::size_t>(rate / 4.0);
        float same = 0.0f, half = 0.0f;
        for (std::size_t i = period; i + period < sweep.size(); ++i)
        {
            same = std::max(same, std::fabs(sweep[i] - sweep[i + period]));
            half = std::max(half, std::fabs(sweep[i] - sweep[i + period / 2]));
        }
        check(same < 0.005f && half > 0.1f, "voz 1: a prancha dá a velocidade certa");

        std::vector<float> noise(8192);
        unsigned seed = 1;
        for (float& sample : noise) sample = static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f;
        const auto whole = render(noise, 0.0f, 1.0f, 1.0f, 128);
        check(whole == render(noise, 0.0f, 1.0f, 1.0f, 37), "voz 1: o som independe do bloco");
        check(std::all_of(whole.begin(), whole.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 12.0f; }),
              "voz 1: saída finita com Intensity e prancha no máximo");
    }

    check(std::fabs(Rotovibe::rateForPosition(0.0f, 1) - 0.3) < 1e-6 && std::fabs(Rotovibe::rateForPosition(0.5f, 1) - 4.15) < 1e-6
              && std::fabs(Rotovibe::rateForPosition(1.0f, 1) - 8.0) < 1e-6,
          "voz 1: prancha linear de 0,3 a 8 Hz");

    Rotovibe effect;
    set(effect, "voice", 1.0f);
    effect.prepare(kSampleRate, 128);
    const auto input = sineWave(4096);
    auto first = input;
    effect.process(first);
    effect.reset();
    auto second = input;
    effect.process(second);
    check(first == second, "voz 1: reset restaura fase e filtros");

    // Trocar de modo no meio da nota não pode dar um degrau maior que o do som.
    const auto largestStep = [](const std::vector<float>& s) {
        float step = 0.0f;
        for (std::size_t i = 1; i < s.size(); ++i) step = std::max(step, std::fabs(s[i] - s[i - 1]));
        return step;
    };
    effect.reset();
    auto before = sineWave(4800), after = sineWave(4800);
    effect.process(before);
    set(effect, "mode", 1.0f);
    effect.process(after);
    const float seam = std::fabs(after.front() - before.back());
    check(seam < 1.5f * std::max(largestStep(before), largestStep(after)) && largestStep(after) < 0.2f, "voz 1: trocar de modo não estala");
}

void testCatalogAndPreset()
{
    GearLibrary library;
    const GearModel* model = library.find("stomp.rotovibe");
    check(model != nullptr, "Rotovibe aparece no catálogo");
    if (model == nullptr)
        return;

    Rig rig;
    rig.stomps.push_back(model->id);
    ModuleChain chain;
    preset::apply(library.buildPreset(rig, "Vibe"), chain);
    check(chain.moduleAt(0).name() == std::string("Rotovibe"), "rig cria o módulo Rotovibe");
    check(chain.moduleAt(0).findParameter("position") != nullptr, "prancha é parâmetro do preset e MIDI");
    const Preset saved = preset::capture("Vibe", chain);
    ModuleChain restored;
    preset::apply(saved, restored);
    check(restored.moduleAt(0).name() == std::string("Rotovibe"), "preset restaura o módulo");
}

int main()
{
    std::cout << "\n=== testes do Rotovibe ===\n\n";
    testModesAndTreadle();
    testResetAndLiveMovement();
    testMeasuredVoice();
    testCatalogAndPreset();
    return reportResults();
}
