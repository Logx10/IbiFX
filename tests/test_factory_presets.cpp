#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "ModuleChain.h"
#include "OutputAnalyzer.h"
#include "PresetManager.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

double testPreset(const std::string& filename, int sceneIndex = -1)
{
    const auto path = std::filesystem::path(IBIFX_SOURCE_DIR) / "presets" / "factory" / filename;
    const Preset loaded = preset::load(path.string());
    ModuleChain chain;
    preset::apply(loaded, chain);
    chain.prepare(kSampleRate, 128);

    if (sceneIndex >= 0)
    {
        const auto& snapshot = loaded.scenes[sceneIndex];
        check(snapshot && chain.pushScene(*snapshot), filename + " cena " + std::to_string(sceneIndex + 1));
    }

    std::size_t represented = 0;
    for (const auto& item : loaded.chainItems)
        represented += item.moduleCount;
    check(represented == chain.size(), filename + ": layout cobre a cadeia");
    const std::string last = chain.size() > 2 ? chain.moduleAt(chain.size() - 1).name() : "";
    check(last == "Limiter" || last == "Maximizer", filename + ": termina com teto de pico");

    double energy = 0.0;
    float peak = 0.0f;
    bool finite = true;
    for (std::size_t start = 0; start < 12000; start += 128)
    {
        std::vector<float> block(std::min<std::size_t>(128, 12000 - start));
        for (std::size_t i = 0; i < block.size(); ++i)
        {
            const double t = static_cast<double>(start + i) / kSampleRate;
            block[i] = static_cast<float>(0.08 * std::sin(kTwoPi * 220.0 * t)
                                          + 0.025 * std::sin(kTwoPi * 440.0 * t));
        }
        chain.process(block);
        for (float sample : block)
        {
            finite &= std::isfinite(sample);
            energy += static_cast<double>(sample) * sample;
            peak = std::max(peak, std::fabs(sample));
        }
    }
    const double rms = std::sqrt(energy / 12000.0);
    check(finite, filename + ": saída finita");
    check(rms > 0.005 && rms < 0.5, filename + ": nível audível e controlado");
    check(peak < 1.01f, filename + ": saída sem clipping numérico");
    std::cout << "  RMS=" << rms << " peak=" << peak << '\n';
    return rms;
}
}

// Loudness integrado (LUFS) do mesmo sinal por 1,5 s: o volume que o
// ouvido sente, a medida usada para igualar os presets.
double loudnessOf(const std::string& filename)
{
    const Preset loaded = preset::load((std::filesystem::path(IBIFX_SOURCE_DIR) / "presets" / "factory" / filename).string());
    ModuleChain chain;
    preset::apply(loaded, chain);
    chain.prepare(kSampleRate, 128);
    OutputAnalyzer analyzer;
    analyzer.prepare(kSampleRate);
    for (std::size_t start = 0; start < 72000; start += 128)
    {
        std::vector<float> block(128);
        for (std::size_t i = 0; i < block.size(); ++i)
        {
            const double t = static_cast<double>(start + i) / kSampleRate;
            block[i] = static_cast<float>(0.08 * std::sin(kTwoPi * 220.0 * t) + 0.025 * std::sin(kTwoPi * 440.0 * t));
        }
        chain.process(block);
        analyzer.process(block.data(), nullptr, block.size());
    }
    return analyzer.loudness().integrated;
}

int main()
{
    std::vector<double> levels;
    for (const char* filename : {
             "01-texas-pride-blues.ibifxpreset",
             "02-numb-sky-lead.ibifxpreset",
             "03-streets-dotted-eighth.ibifxpreset",
             "04-brown-phase-rock.ibifxpreset",
             "05-puppets-thrash-rhythm.ibifxpreset",
             "06-teen-spirit-grunge.ibifxpreset",
             "07-sandman-dual-amp.ibifxpreset",
             "09-gravity-smooth-clean.ibifxpreset"})
    {
        testPreset(filename);
        levels.push_back(loudnessOf(filename));
        std::cout << "  " << levels.back() << " LUFS\n";
    }

    const auto [quietest, loudest] = std::minmax_element(levels.begin(), levels.end());
    check(*loudest - *quietest < 1.0, "presets mantêm o mesmo loudness para a mesma entrada (menos de 1 LU)");
    std::vector<double> scenes;
    for (int i = 0; i < 4; ++i)
        scenes.push_back(testPreset("08-quatro-cenas.ibifxpreset", i));
    const auto [low, high] = std::minmax_element(scenes.begin(), scenes.begin() + 3);
    check(*high < *low * 1.15 && scenes.back() > *high && scenes.back() < *low * 1.4,
          "bases com niveis proximos e solo pouco acima");

    // Dois amps em paralelo: cada cena liga os seus pedais, e os dois
    // caminhos ficam abertos em todas.
    const std::string dual = "10-under-bridge-dual-amp.ibifxpreset";
    for (int i = 0; i < 4; ++i)
        testPreset(dual, i);
    const Preset rig = preset::load((std::filesystem::path(IBIFX_SOURCE_DIR) / "presets" / "factory" / dual).string());
    check(rig.chainItems.size() <= 16, dual + ": cabe no limite de 16 itens");
    std::vector<std::vector<std::string>> pedals;
    for (const auto& snapshot : rig.scenes)
    {
        check(snapshot && snapshot->slots.size() == rig.modules.size(), dual + ": cena cobre a cadeia");
        std::vector<std::string> on;
        std::size_t module = 0;
        for (const auto& item : rig.chainItems)
        {
            const bool pedal = item.gearId == "stomp.orange-turbo" || item.gearId == "stomp.green-siberian"
                               || item.gearId == "stomp.clean-boost";
            const bool lane = item.gearId.starts_with("amp.") || item.gearId.starts_with("cab.");
            if (snapshot && pedal && !snapshot->slots[module].bypassed)
                on.push_back(item.gearId);
            if (snapshot && lane)
                check(!snapshot->slots[module].bypassed, dual + ": amps e caixas ligados");
            module += item.moduleCount;
        }
        pedals.push_back(on);
    }
    check(pedals == std::vector<std::vector<std::string>>{{}, {"stomp.clean-boost"}, {"stomp.orange-turbo"},
                                                         {"stomp.green-siberian"}},
          dual + ": limpo, crunch com boost, solo com distorção e solo com fuzz");
    // Dois amps, um de cada vez: o caminho que não toca fica mudo e desligado.
    const std::string half = "11-jungle-half-stack.ibifxpreset";
    const Preset stack = preset::load((std::filesystem::path(IBIFX_SOURCE_DIR) / "presets" / "factory" / half).string());
    check(stack.chainItems.size() <= 16, half + ": cabe no limite de 16 itens");
    std::vector<std::string> playing;
    for (int i = 0; i < 4; ++i)
    {
        testPreset(half, i);
        const auto& snapshot = stack.scenes[i];
        std::size_t module = 0;
        float lane = 0.0f;
        for (const auto& item : stack.chainItems)
        {
            if (!snapshot)
                break;
            const auto& slot = snapshot->slots.at(module);
            if (item.gearId == "route.split" || item.gearId == "route.branch")
                for (const auto& [id, value] : slot.parameters)
                    if (id == "level")
                        lane = value;
            if (item.gearId.starts_with("amp."))
            {
                check(slot.bypassed == (lane == 0.0f), half + ": amp mudo está desligado");
                if (!slot.bypassed)
                    playing.push_back(item.gearId);
            }
            module += item.moduleCount;
        }
    }
    check(playing == std::vector<std::string>{"amp.brit-silver", "amp.brit-800", "amp.brit-800", "amp.brit-silver"},
          half + ": cada cena toca um amp");
    return reportResults();
}
