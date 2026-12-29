#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "GearLibrary.h"
#include "ModuleChain.h"
#include "OutputAnalyzer.h"
#include "PresetManager.h"

// Presets de fábrica. Cada um parte de uma gravação conhecida e documentada
// (fontes em presets/factory/README.md) e termina como numa mixagem: o
// Studio EQ limpa e posiciona a guitarra, o Studio Compressor segura a
// dinâmica e o Maximizer fecha com teto de -1 dB.
// O Quatro Cenas (08) é feito à mão, com as suas cenas, e não sai daqui.
namespace
{
// Primeiro módulo da ocorrência nth do equipamento na cadeia.
std::size_t firstModule(const Preset& preset, const std::string& gearId, int nth)
{
    std::size_t first = 0;
    for (const auto& item : preset.chainItems)
    {
        if (item.gearId == gearId && nth-- == 0)
            return first;
        first += item.moduleCount;
    }
    throw std::runtime_error("equipamento inexistente: " + gearId);
}

// Ajusta um parâmetro. Se a receita não o define (Split, Studio EQ),
// acrescenta; finish() confere depois que o módulo tem esse parâmetro.
void set(Preset& preset, const std::string& gearId, std::size_t moduleOffset,
         const std::string& parameterId, float value, int nth = 0)
{
    auto& parameters = preset.modules.at(firstModule(preset, gearId, nth) + moduleOffset).parameters;
    for (auto& [id, current] : parameters)
    {
        if (id == parameterId)
        {
            current = value;
            return;
        }
    }
    parameters.emplace_back(parameterId, value);
}

void eq(Preset& preset, const std::string& parameterId, float value)
{
    set(preset, "eq.studio", 0, parameterId, value);
}

void bypass(Preset& preset, const std::string& gearId)
{
    std::size_t first = 0;
    for (const auto& item : preset.chainItems)
    {
        if (item.gearId == gearId)
        {
            for (std::size_t i = 0; i < item.moduleCount; ++i)
                preset.modules[first + i].bypassed = true;
            return;
        }
        first += item.moduleCount;
    }
    throw std::runtime_error("equipamento inexistente: " + gearId);
}

constexpr double kSampleRate = 48000.0;
constexpr float kTargetLufs = -18.0f;

// O mesmo sinal de tests/test_factory_presets.cpp (uma nota grave e a
// oitava, palhetada média de single coil), por 1,5 s. Devolve o loudness
// integrado (LUFS, BS.1770): o volume que o ouvido sente, que pesa mais os
// harmônicos de 2 a 4 kHz de um som distorcido do que o RMS.
double measure(const Preset& preset)
{
    ModuleChain chain;
    preset::apply(preset, chain);
    chain.prepare(kSampleRate, 128);
    OutputAnalyzer analyzer;
    analyzer.prepare(kSampleRate);
    constexpr std::size_t length = 72000;
    for (std::size_t start = 0; start < length; start += 128)
    {
        std::vector<float> block(std::min<std::size_t>(128, length - start));
        for (std::size_t i = 0; i < block.size(); ++i)
        {
            const double t = static_cast<double>(start + i) / kSampleRate;
            block[i] = static_cast<float>(0.08 * std::sin(6.283185307179586 * 220.0 * t)
                                          + 0.025 * std::sin(6.283185307179586 * 440.0 * t));
        }
        chain.process(block);
        analyzer.process(block.data(), nullptr, block.size());
    }
    return analyzer.loudness().integrated;
}

// Pós-produção de cada preset: o compressor de mesa e o drive do Maximizer.
struct Bus
{
    float threshold, ratio, attack, release, mix, drive;
};

void master(Preset& preset, const Bus& bus)
{
    set(preset, "rack.studio-compressor", 0, "threshold", bus.threshold);
    set(preset, "rack.studio-compressor", 0, "ratio", bus.ratio);
    set(preset, "rack.studio-compressor", 0, "attack", bus.attack);
    set(preset, "rack.studio-compressor", 0, "release", bus.release);
    set(preset, "rack.studio-compressor", 0, "mix", bus.mix);
    set(preset, "rack.studio-compressor", 0, "makeup", 0.0f);  // afinado sem ele
    set(preset, "rack.maximizer", 0, "threshold", -bus.drive);
    set(preset, "rack.maximizer", 0, "ceiling", -1.0f);
}

// Onde cada preset acerta o volume: o Output do amp, como o volume do
// amp na sala. Sem amp único (dois caminhos), o Level do Studio EQ.
struct Trim
{
    std::string gearId;
    std::size_t moduleOffset;
};

float valueOf(const Preset& preset, const Trim& trim, const std::string& parameterId)
{
    for (const auto& [id, value] : preset.modules.at(firstModule(preset, trim.gearId, 0) + trim.moduleOffset).parameters)
        if (id == parameterId) return value;
    return parameterId == "level" ? 0.0f : 1.0f;
}

// Confere os parâmetros e iguala o volume dos presets: trocar de um para
// outro não pula de volume.
void finish(Preset& preset, float targetLufs, const Trim& trim)
{
    ModuleChain chain;
    preset::apply(preset, chain);
    for (std::size_t i = 0; i < preset.modules.size(); ++i)
        for (const auto& [id, value] : preset.modules[i].parameters)
            if (chain.moduleAt(i).findParameter(id) == nullptr)
                throw std::runtime_error(preset.name + ": " + preset.modules[i].type + " sem parâmetro " + id);

    const bool eqLevel = trim.gearId == "eq.studio";
    const std::string parameterId = eqLevel ? "level" : "gain";
    for (int pass = 0; pass < 5; ++pass)
    {
        const double ratio = std::pow(10.0, (targetLufs - measure(preset)) / 20.0);
        const float current = valueOf(preset, trim, parameterId);
        const float next = eqLevel ? std::clamp(current + static_cast<float>(20.0 * std::log10(ratio)), -15.0f, 15.0f)
                                   : current * static_cast<float>(ratio);
        set(preset, trim.gearId, trim.moduleOffset, parameterId, std::round(next * 1000.0f) / 1000.0f);
    }
    std::cout << preset.name << ": " << measure(preset) << " LUFS, " << trim.gearId << " " << parameterId << " "
              << valueOf(preset, trim, parameterId) << '\n';
}

void save(Preset preset, const std::string& file, const Trim& trim, const Bus& bus)
{
    master(preset, bus);
    finish(preset, kTargetLufs, trim);
    preset::save(preset, "presets/factory/" + file + ".ibifxpreset");
}
}

int main()
{
    std::filesystem::create_directories("presets/factory");
    GearLibrary library;
    library.scanImpulseResponses("irs");

    // Texas Pride: Tube Screamer de drive baixo e volume alto empurrando um
    // blackface limpo e alto (o Vibroverb do Texas Flood), mola curta.
    auto texas = library.buildSignalChain({"stomp.green-screamer", "amp.american-clean", "cab.factory.open-1x12",
                                           "stomp.spring-room", "eq.studio", "rack.studio-compressor", "rack.maximizer"},
                                          "Texas Pride Blues");
    set(texas, "stomp.green-screamer", 1, "drive", 0.15f);
    set(texas, "stomp.green-screamer", 2, "tone", 0.55f);
    set(texas, "stomp.green-screamer", 3, "gain", 1.3f);
    set(texas, "amp.american-clean", 0, "volume", 0.50f);
    set(texas, "amp.american-clean", 0, "bass", 0.45f);
    set(texas, "amp.american-clean", 0, "mid", 0.55f);
    set(texas, "amp.american-clean", 0, "treble", 0.62f);
    set(texas, "amp.american-clean", 0, "bright", 0.0f);
    set(texas, "amp.american-clean", 0, "taper", 0.0f);  // afinado com o curso de antes
    set(texas, "amp.american-clean", 0, "voice", 0.0f);
    set(texas, "amp.american-clean", 2, "load", 0.0f);
    set(texas, "amp.american-clean", 2, "sag", 0.36f);
    set(texas, "stomp.spring-room", 0, "decay", 0.40f);
    set(texas, "stomp.spring-room", 0, "mix", 0.16f);
    eq(texas, "lowCut", 75.0f);
    eq(texas, "lowMidFreq", 250.0f);
    eq(texas, "lowMidGain", -2.5f);
    eq(texas, "highMidFreq", 2200.0f);
    eq(texas, "highMidGain", 2.0f);
    eq(texas, "highCut", 11000.0f);
    save(texas, "01-texas-pride-blues", {"amp.american-clean", 3}, {-20.0f, 2.0f, 20.0f, 150.0f, 0.7f, 0.0f});

    // Numb Sky Lead: fuzz russo de sustain longo num Plexi de 200 W limpo e
    // folgado (o papel do Hiwatt), eco de ~480 ms com quatro ou cinco
    // repetições, um chorus largo e discreto no lugar da caixa rotativa e
    // um salão grande.
    auto numb = library.buildSignalChain({"stomp.green-siberian", "amp.brit-200", "cab.factory.brit-4x12",
                                          "rack.digital-delay", "rack.stereo-chorus", "rack.stereo-hall",
                                          "eq.studio", "rack.studio-compressor", "rack.maximizer"},
                                         "Numb Sky Lead");
    set(numb, "stomp.green-siberian", 0, "sustain", 0.72f);
    set(numb, "stomp.green-siberian", 0, "tone", 0.55f);
    set(numb, "stomp.green-siberian", 0, "volume", 0.45f);
    set(numb, "stomp.green-siberian", 0, "voice", 0.0f);  // afinado com o volume de antes
    set(numb, "amp.brit-200", 2, "gain", 0.35f);
    set(numb, "amp.brit-200", 2, "voice", 0.0f);  // afinado com a voz de antes
    set(numb, "amp.brit-200", 3, "bass", 0.40f);
    set(numb, "amp.brit-200", 3, "mid", 0.62f);
    set(numb, "amp.brit-200", 3, "treble", 0.55f);
    set(numb, "rack.digital-delay", 0, "time", 0.48f);
    set(numb, "rack.digital-delay", 0, "feedback", 0.42f);
    set(numb, "rack.digital-delay", 0, "mix", 0.24f);
    set(numb, "rack.digital-delay", 0, "voice", 0.0f);  // afinado com a voz de antes
    set(numb, "rack.stereo-chorus", 0, "rate", 0.35f);
    set(numb, "rack.stereo-chorus", 0, "depth", 0.30f);
    set(numb, "rack.stereo-chorus", 0, "mix", 0.18f);
    set(numb, "rack.stereo-chorus", 0, "voice", 0.0f);  // afinado com a voz de antes
    set(numb, "rack.stereo-hall", 0, "decay", 0.80f);
    set(numb, "rack.stereo-hall", 0, "mix", 0.20f);
    set(numb, "rack.stereo-hall", 0, "damping", 0.4f);
    set(numb, "rack.stereo-hall", 0, "voice", 0.0f);  // afinado com a voz de antes
    eq(numb, "lowCut", 90.0f);
    eq(numb, "lowMidFreq", 400.0f);
    eq(numb, "lowMidGain", -2.0f);
    eq(numb, "highMidFreq", 1800.0f);
    eq(numb, "highMidGain", 2.5f);
    eq(numb, "highMidQ", 0.7f);
    eq(numb, "highCut", 9000.0f);
    save(numb, "02-numb-sky-lead", {"amp.brit-200", 6}, {-22.0f, 3.0f, 15.0f, 200.0f, 1.0f, 1.5f});

    // Streets Dotted Eighth: limpo de válvula no limite, brilhante, com eco
    // de colcheia pontuada (~360 ms a 125 bpm) bem presente e um segundo eco
    // de semínima abrindo para os lados.
    auto streets = library.buildSignalChain({"amp.chime-30", "cab.factory.open-1x12", "rack.digital-delay",
                                             "rack.ping-pong", "rack.stereo-hall", "eq.studio",
                                             "rack.studio-compressor", "rack.maximizer"},
                                            "Streets Dotted Eighth");
    // O combo de 30 W com Top Boost do original: brilho do próprio circuito,
    // Bass contido e a potência no limite da quebra.
    set(streets, "amp.chime-30", 2, "gain", 0.31f);
    set(streets, "amp.chime-30", 2, "voice", 0.0f);  // afinado com a voz de antes
    set(streets, "amp.chime-30", 5, "load", 0.0f);
    set(streets, "amp.chime-30", 3, "bass", 0.35f);
    set(streets, "amp.chime-30", 3, "treble", 0.50f);
    set(streets, "amp.chime-30", 6, "frequency", 5500.0f);
    set(streets, "rack.digital-delay", 0, "time", 0.36f);
    set(streets, "rack.digital-delay", 0, "feedback", 0.38f);
    set(streets, "rack.digital-delay", 0, "mix", 0.38f);
    set(streets, "rack.digital-delay", 0, "voice", 0.0f);  // afinado com a voz de antes
    set(streets, "rack.ping-pong", 0, "time", 0.48f);
    set(streets, "rack.ping-pong", 0, "feedback", 0.25f);
    set(streets, "rack.ping-pong", 0, "mix", 0.15f);
    set(streets, "rack.ping-pong", 0, "voice", 0.0f);  // afinado com a voz de antes
    set(streets, "rack.stereo-hall", 0, "decay", 0.70f);
    set(streets, "rack.stereo-hall", 0, "mix", 0.14f);
    set(streets, "rack.stereo-hall", 0, "damping", 0.4f);
    set(streets, "rack.stereo-hall", 0, "voice", 0.0f);  // afinado com a voz de antes
    eq(streets, "lowCut", 110.0f);
    eq(streets, "lowMidFreq", 300.0f);
    eq(streets, "lowMidGain", -3.0f);
    eq(streets, "highMidFreq", 3200.0f);
    eq(streets, "highMidGain", 2.5f);
    eq(streets, "highCut", 12000.0f);
    save(streets, "03-streets-dotted-eighth", {"amp.chime-30", 7}, {-24.0f, 3.0f, 8.0f, 120.0f, 0.8f, 0.0f});

    // Brown Phase: phaser lento na frente de um Plexi no talo, com o sag de
    // um amp britânico em voltagem baixa, eco curto de fita e sala.
    auto brown = library.buildSignalChain({"stomp.orange-swirl", "stomp.analog-echo", "amp.brit-plexi",
                                           "cab.factory.brit-4x12", "rack.room", "eq.studio",
                                           "rack.studio-compressor", "rack.maximizer"},
                                          "Brown Phase Rock");
    set(brown, "stomp.orange-swirl", 0, "rate", 0.35f);
    set(brown, "stomp.orange-swirl", 0, "feedback", 0.0f);  // afinado com a voz de antes
    set(brown, "stomp.orange-swirl", 0, "voice", 0.0f);
    set(brown, "stomp.analog-echo", 0, "voice", 0.0f);  // afinado com o eco de antes
    set(brown, "stomp.analog-echo", 0, "time", 0.29f);
    set(brown, "stomp.analog-echo", 0, "feedback", 0.22f);
    set(brown, "stomp.analog-echo", 0, "mix", 0.14f);
    // Continua no circuito do Plexi, que hoje é o Brit 45.
    set(brown, "amp.brit-plexi", 2, "circuit", 0.0f);
    set(brown, "amp.brit-plexi", 3, "circuit", 1.0f);
    set(brown, "amp.brit-plexi", 5, "sagTime", 25.0f);
    set(brown, "amp.brit-plexi", 5, "load", 0.0f);
    set(brown, "amp.brit-plexi", 1, "gain", 2.1f);
    set(brown, "amp.brit-plexi", 2, "gain", 0.87f);
    set(brown, "amp.brit-plexi", 3, "bass", 0.50f);
    set(brown, "amp.brit-plexi", 3, "mid", 0.70f);
    set(brown, "amp.brit-plexi", 3, "treble", 0.60f);
    set(brown, "amp.brit-plexi", 5, "drive", 1.80f);
    set(brown, "amp.brit-plexi", 5, "sag", 0.56f);
    set(brown, "rack.room", 0, "decay", 0.55f);
    set(brown, "rack.room", 0, "mix", 0.15f);
    set(brown, "rack.room", 0, "damping", 0.6f);
    set(brown, "rack.room", 0, "voice", 0.0f);  // afinado com a voz de antes
    eq(brown, "lowCut", 85.0f);
    eq(brown, "lowMidFreq", 350.0f);
    eq(brown, "lowMidGain", -2.0f);
    eq(brown, "midFreq", 1000.0f);
    eq(brown, "midGain", 1.5f);
    eq(brown, "highCut", 9500.0f);
    save(brown, "04-brown-phase-rock", {"amp.brit-plexi", 6}, {-18.0f, 2.0f, 25.0f, 120.0f, 0.6f, 1.5f});

    // Puppets Thrash: gate, pré de alto ganho americano e caixa 4x12, base
    // de palhetada para baixo. O médio fica (o disco é menos cavado do que
    // parece); a pós-produção tira a lama em 400 Hz e o chiado de cima.
    auto puppets = library.buildSignalChain({"stomp.gate", "amp.modern-hi-gain", "cab.factory.brit-4x12",
                                             "rack.room", "eq.studio", "rack.studio-compressor", "rack.maximizer"},
                                            "Puppets Thrash Rhythm");
    set(puppets, "stomp.gate", 0, "threshold", 0.012f);
    set(puppets, "stomp.gate", 0, "release", 0.08f);
    set(puppets, "stomp.gate", 0, "voice", 0.0f);  // afinado com o gate de antes
    set(puppets, "amp.modern-hi-gain", 2, "gain", 0.334f);
    set(puppets, "amp.modern-hi-gain", 3, "bass", 0.55f);
    set(puppets, "amp.modern-hi-gain", 3, "mid", 0.42f);
    set(puppets, "amp.modern-hi-gain", 3, "treble", 0.62f);
    set(puppets, "rack.room", 0, "mix", 0.05f);
    set(puppets, "rack.room", 0, "decay", 0.4f);
    set(puppets, "rack.room", 0, "damping", 0.6f);
    set(puppets, "rack.room", 0, "voice", 0.0f);  // afinado com a voz de antes
    eq(puppets, "lowCut", 90.0f);
    eq(puppets, "lowGain", 1.5f);
    eq(puppets, "lowFreq", 110.0f);
    eq(puppets, "lowMidFreq", 420.0f);
    eq(puppets, "lowMidGain", -4.0f);
    eq(puppets, "lowMidQ", 1.4f);
    eq(puppets, "highMidFreq", 2800.0f);
    eq(puppets, "highMidGain", 1.5f);
    eq(puppets, "highCut", 7500.0f);
    save(puppets, "05-puppets-thrash-rhythm", {"amp.modern-hi-gain", 6}, {-16.0f, 2.0f, 30.0f, 80.0f, 0.5f, 2.0f});

    // Teen Spirit: distorção de pedal sobre um amp limpo e grande (o pré
    // limpo com potência de PA da época), 4x12. O chorus do pré-refrão vem
    // desligado: ligue só nessa parte.
    auto spirit = library.buildSignalChain({"stomp.blue-chorus", "stomp.orange-turbo", "amp.brit-200",
                                            "cab.factory.brit-4x12", "rack.room", "eq.studio",
                                            "rack.studio-compressor", "rack.maximizer"},
                                           "Teen Spirit Grunge");
    set(spirit, "stomp.blue-chorus", 0, "rate", 0.9f);
    set(spirit, "stomp.blue-chorus", 0, "mix", 0.45f);
    set(spirit, "stomp.blue-chorus", 0, "voice", 0.0f);  // afinado com a voz de antes
    bypass(spirit, "stomp.blue-chorus");
    set(spirit, "stomp.orange-turbo", 0, "distortion", 0.70f);
    set(spirit, "stomp.orange-turbo", 0, "tone", 0.40f);
    set(spirit, "stomp.orange-turbo", 0, "level", 0.45f);
    set(spirit, "stomp.orange-turbo", 0, "mode", 0.0f);
    set(spirit, "stomp.orange-turbo", 0, "taper", 0.0f);  // Dist no curso de antes
    set(spirit, "amp.brit-200", 2, "gain", 0.35f);
    set(spirit, "amp.brit-200", 2, "voice", 0.0f);
    set(spirit, "amp.brit-200", 3, "bass", 0.55f);
    set(spirit, "amp.brit-200", 3, "mid", 0.50f);
    set(spirit, "amp.brit-200", 3, "treble", 0.55f);
    set(spirit, "rack.room", 0, "mix", 0.08f);
    set(spirit, "rack.room", 0, "decay", 0.4f);
    set(spirit, "rack.room", 0, "damping", 0.6f);
    set(spirit, "rack.room", 0, "voice", 0.0f);  // afinado com a voz de antes
    eq(spirit, "lowCut", 80.0f);
    eq(spirit, "lowMidFreq", 500.0f);
    eq(spirit, "lowMidGain", -2.5f);
    eq(spirit, "highMidFreq", 3500.0f);
    eq(spirit, "highMidGain", 1.5f);
    eq(spirit, "highCut", 8500.0f);
    save(spirit, "06-teen-spirit-grunge", {"amp.brit-200", 6}, {-18.0f, 2.5f, 20.0f, 120.0f, 0.6f, 2.0f});

    // Sandman Dual Amp: dois amps em paralelo, como na mistura do disco
    // preto: o pré americano de alto ganho no caminho A e o 800 britânico
    // modificado no B, para devolver o médio. Cada um levemente para um lado.
    auto sandman = library.buildSignalChain({"stomp.gate", "route.split", "amp.modern-hi-gain",
                                             "cab.factory.brit-4x12", "route.branch", "amp.brit-800",
                                             "cab.factory.brit-4x12", "route.merge", "rack.room", "eq.studio",
                                             "rack.studio-compressor", "rack.maximizer"},
                                            "Sandman Dual Amp");
    set(sandman, "stomp.gate", 0, "threshold", 0.010f);
    set(sandman, "stomp.gate", 0, "release", 0.15f);
    set(sandman, "stomp.gate", 0, "voice", 0.0f);
    set(sandman, "route.split", 0, "pan", -0.35f);
    set(sandman, "route.split", 0, "level", 0.75f);
    set(sandman, "route.branch", 0, "pan", 0.35f);
    set(sandman, "route.branch", 0, "level", 0.75f);
    set(sandman, "amp.modern-hi-gain", 2, "gain", 0.2444f);
    set(sandman, "amp.modern-hi-gain", 3, "mid", 0.30f);
    set(sandman, "amp.modern-hi-gain", 3, "bass", 0.60f);
    set(sandman, "amp.brit-800", 2, "gain", 0.65f);
    set(sandman, "amp.brit-800", 3, "mid", 0.70f);
    set(sandman, "amp.brit-800", 3, "bass", 0.45f);
    set(sandman, "rack.room", 0, "mix", 0.06f);
    set(sandman, "rack.room", 0, "decay", 0.4f);
    set(sandman, "rack.room", 0, "damping", 0.6f);
    set(sandman, "rack.room", 0, "voice", 0.0f);  // afinado com a voz de antes
    eq(sandman, "lowCut", 85.0f);
    eq(sandman, "lowMidFreq", 300.0f);
    eq(sandman, "lowMidGain", -3.0f);
    eq(sandman, "highMidFreq", 2500.0f);
    eq(sandman, "highMidGain", 1.0f);
    eq(sandman, "highCut", 8000.0f);
    save(sandman, "07-sandman-dual-amp", {"eq.studio", 0}, {-18.0f, 2.0f, 30.0f, 100.0f, 0.6f, 2.0f});

    // Gravity Clean: amps limpos e o drive vindo de pedal. Compressor leve,
    // overdrive de médios com pouco ganho, limpo americano com folga, mola
    // e salão. A pós-produção tira o grave do corpo e arredonda o topo.
    auto gravity = library.buildSignalChain({"stomp.orange-squeeze", "stomp.green-screamer", "amp.american-clean",
                                             "cab.factory.open-1x12", "stomp.spring-room", "rack.hall", "eq.studio",
                                             "rack.studio-compressor", "rack.maximizer"},
                                            "Gravity Smooth Clean");
    set(gravity, "stomp.orange-squeeze", 0, "sensitivity", 0.35f);
    set(gravity, "stomp.green-screamer", 1, "drive", 0.20f);
    set(gravity, "stomp.green-screamer", 2, "tone", 0.40f);
    set(gravity, "stomp.green-screamer", 3, "gain", 0.9f);
    set(gravity, "amp.american-clean", 0, "volume", 0.33f);
    set(gravity, "amp.american-clean", 0, "bass", 0.50f);
    set(gravity, "amp.american-clean", 0, "mid", 0.50f);
    set(gravity, "amp.american-clean", 0, "treble", 0.55f);
    set(gravity, "amp.american-clean", 0, "bright", 0.0f);
    set(gravity, "amp.american-clean", 0, "taper", 0.0f);
    set(gravity, "amp.american-clean", 0, "voice", 0.0f);
    set(gravity, "amp.american-clean", 2, "load", 0.0f);
    set(gravity, "stomp.spring-room", 0, "mix", 0.14f);
    set(gravity, "rack.hall", 0, "decay", 0.70f);
    set(gravity, "rack.hall", 0, "mix", 0.14f);
    set(gravity, "rack.hall", 0, "damping", 0.3f);
    set(gravity, "rack.hall", 0, "voice", 0.0f);  // afinado com a voz de antes
    eq(gravity, "lowCut", 90.0f);
    eq(gravity, "lowMidFreq", 220.0f);
    eq(gravity, "lowMidGain", -2.0f);
    eq(gravity, "midFreq", 900.0f);
    eq(gravity, "midGain", 1.0f);
    eq(gravity, "highGain", -1.5f);
    eq(gravity, "highFreq", 7000.0f);
    save(gravity, "09-gravity-smooth-clean", {"amp.american-clean", 3}, {-24.0f, 3.0f, 10.0f, 180.0f, 0.8f, 0.0f});
}
