#include "Delay.h"
#include "GainProcessor.h"
#include "ModuleChain.h"
#include "ParallelMarker.h"
#include "Preset.h"
#include "Reverb.h"
#include "Serialization.h"
#include "test_helpers.h"

#include <limits>
#include <stdexcept>

#ifdef __APPLE__
#include "gui/SceneMidi.h"
#include <CoreMIDI/CoreMIDI.h>
#endif

#ifndef __EMSCRIPTEN__
#include <thread>
#endif

namespace
{
void atomicBatch()
{
    ModuleChain chain;
    chain.add(std::make_unique<GainProcessor>());
    chain.prepare(1000, 16);
    auto snapshot = scene::capture(chain);
    snapshot.slots[0].parameters[0].second = 2;
    snapshot.outputDb = -6.0206f;
    snapshot.transitionMs = 4;
    for (int i = 0; i < 255; ++i)
        chain.pushCommand({Command::Type::SetBypass, 0, 0, 0});
    check(!chain.pushScene(snapshot) && chain.pendingCommandCount() == 255, "fila quase cheia recusa o lote");
    std::vector<float> buffer(2, 1);
    chain.process(buffer);
    check(buffer[0] == 1 && chain.outputDb() == 0, "recusa preserva todos os controles");
    check(chain.pushScene(snapshot) && chain.outputDb() == 0, "espera a fronteira do bloco");
    chain.process(buffer);
    checkClose(buffer[0], 1.25f * 0.875f, "ganho e saida comecam juntos");
    checkClose(buffer[1], 1.5f * 0.75f, "metade da rampa");
    buffer.assign(5, 1);
    chain.process(buffer);
    checkClose(buffer[1], 1, "termina na quarta amostra mesmo com blocos diferentes");
    checkClose(buffer[4], 1, "estavel no destino");

    auto bad = snapshot;
    bad.slots[0].parameters[0].second = std::numeric_limits<float>::quiet_NaN();
    check(!chain.pushScene(bad), "rejeita NaN");
    bad = snapshot;
    bad.slots[0].parameters[0].first = "outro";
    check(!chain.pushScene(bad), "rejeita parametro trocado");
    bad.slots.clear();
    check(!chain.pushScene(bad) && !chain.pendingCommandCount(), "rejeita topologia diferente");
    chain.clear();
    for (int i = 0; i < 150; ++i) chain.add(std::make_unique<GainProcessor>());
    chain.prepare(1000, 16);
    auto large = scene::capture(chain);
    large.slots.back().bypassed = true;
    check(chain.pushScene(large), "cena maior que 256 comandos");
    chain.process(buffer);
    check(chain.isBypassed(149), "ultimo comando da cadeia grande");
}

void mixer()
{
    ModuleChain chain;
    using Kind = ParallelMarker::Kind;
    for (auto kind : {Kind::Split, Kind::Branch, Kind::Merge, Kind::Split, Kind::Branch, Kind::Merge})
        chain.add(std::make_unique<ParallelMarker>(kind));
    chain.add(std::make_unique<GainProcessor>());
    chain.prepare(48000, 32);
    auto snapshot = scene::capture(chain);
    snapshot.transitionMs = 0;
    snapshot.slots[0].solo = true;
    snapshot.slots[0].parameters[0].second = 0.5f;
    snapshot.slots[3].parameters[2].second = -1;
    snapshot.slots[4].parameters[2].second = 0.5f;
    snapshot.slots[6].parameters[0].second = 2;
    check(chain.pushScene(snapshot), "cena com mixer e ganho apos Merge");
    std::vector<float> l(8, 1), r(8);
    chain.processStereo(l, r);
    checkClose(l[0], 1.5f, "solo se limita ao primeiro trecho");
    checkClose(r[0], 1, "pan e ganho tambem na copia direita");
    snapshot.slots[0].bypassed = true;
    chain.pushScene(snapshot);
    chain.processStereo(l, r);
    check(l[0] == 0 && r[0] == 0, "mudo prevalece sobre solo");

    Preset preset = preset::capture("Show", chain);
    snapshot.name = "Solo \"A\"";
    snapshot.midiProgram = 18;
    snapshot.color = 0xbc88d4;
    preset.scenes[3] = snapshot;
    preset.outputDb = -3;
    const auto text = preset::serialize(preset);
    auto loaded = preset::deserialize(text);
    check(preset::serialize(loaded) == text, "ida e volta com nome, cor, MIDI, mixer e saida");
    check(scene::program(loaded.scenes, {MidiMessage::Type::ProgramChange, 15, 18}) == 3
        && !scene::program(loaded.scenes, {MidiMessage::Type::ControlChange, 0, 18})
        && !scene::program(loaded.scenes, {MidiMessage::Type::ProgramChange, 0, -1}),
        "somente Program Change mapeado");
    preset::apply(loaded, chain);
    check(chain.isSolo(0) && chain.outputDb() == -3, "estado base independente da cena");
    loaded.insertModules(0, {{"Gain", false, {}, {}}});
    loaded.moveModules(7, 1, 0);
    loaded.eraseModules(1, 1);
    preset::apply(loaded, chain);
    check(loaded.scenes[3]->slots[0].parameters[0].second == 2 && chain.isSolo(1),
          "edicoes acompanham o modulo certo mesmo com tipos iguais");
    bool rejected = false;
    try { preset::deserialize(text.substr(0, text.find("endScene"))); }
    catch (const std::runtime_error&) { rejected = true; }
    check(rejected, "cena truncada recusada");
    loaded.scenes[0] = loaded.scenes[3];
    rejected = false;
    try { preset::serialize(loaded); }
    catch (const std::runtime_error&) { rejected = true; }
    check(rejected, "programa MIDI repetido recusado");
}

void tails()
{
    ModuleChain chain;
    auto delay = std::make_unique<Delay>();
    delay->setTime(0.1f);
    delay->setMix(0.5f);
    chain.add(std::move(delay));
    chain.prepare(1000, 128);
    std::vector<float> buffer{1};
    chain.process(buffer);
    auto snapshot = scene::capture(chain);
    snapshot.slots[0].bypassed = true;
    chain.pushScene(snapshot);
    buffer.assign(128, 0);
    chain.process(buffer);
    checkClose(buffer[99], 0.5f, "cena preserva tempo e amplitude do eco em Trails");

    chain.clear();
    chain.add(std::make_unique<Reverb>());
    chain.prepare(48000, 128);
    buffer.assign(1, 1);
    chain.process(buffer);
    snapshot = scene::capture(chain);
    snapshot.slots[0].bypassed = true;
    chain.pushScene(snapshot);
    double energy = 0;
    for (int i = 0; i < 100; ++i)
    {
        buffer.assign(128, 0);
        chain.process(buffer);
        for (float sample : buffer) energy += sample * sample;
    }
    check(energy > 0, "reverb continua depois da troca em Trails");
}

#ifdef __APPLE__
void midiPackets()
{
    if (__builtin_available(macOS 12.0, *))
    {
        MIDIEventList events{};
        auto* packet = MIDIEventListInit(&events, kMIDIProtocol_1_0);
        const UInt32 notes[] = {MIDI1UPNoteOn(0, 1, 60, 90)};
        packet = MIDIEventListAdd(&events, sizeof(events), packet, 0, 1, notes);
        check(packet && SceneMidi::lastProgram(events) == -1, "CoreMIDI ignora notas");
        if (!packet) return;
        const UInt32 programs[] = {MIDI1UPProgramChange(0, 0, 6), MIDI1UPProgramChange(0, 15, 42)};
        packet = MIDIEventListAdd(&events, sizeof(events), packet, 0, 2, programs);
        check(packet && SceneMidi::lastProgram(events) == 42, "CoreMIDI le o ultimo programa do pacote");
    }
}
#endif

#ifndef __EMSCRIPTEN__
void stress()
{
    ModuleChain chain;
    for (int i = 0; i < 2; ++i) chain.add(std::make_unique<GainProcessor>());
    chain.prepare(48000, 32);
    auto a = scene::capture(chain);
    a.transitionMs = 0;
    auto b = a;
    b.slots[0].parameters[0].second = 2;
    b.slots[1].parameters[0].second = 0.5f;
    std::atomic<bool> done{false};
    std::thread control([&] {
        for (int i = 0; i < 10000; ++i)
            while (!chain.pushScene(i % 2 ? a : b)) std::this_thread::yield();
        done.store(true);
    });
    bool intact = true;
    std::vector<float> buffer(32, 1);
    while (!done.load() || chain.pendingCommandCount())
    {
        chain.process(buffer);
        for (float sample : buffer) intact &= sample == 1;
    }
    control.join();
    check(intact, "10 mil trocas concorrentes sem bloco parcial");
}

void loadedModels()
{
    Preset preset;
    preset.modules = {{"NamModel", false, {}, {}, IBIFX_NAM_TEST_MODEL},
                      {"Cabinet", false, {}, IBIFX_TEST_CABINET}};
    ModuleChain chain, reference;
    for (auto* item : {&chain, &reference})
    {
        preset::apply(preset, *item);
        item->prepare(48000, 64);
    }
    auto* nam = &chain.moduleAt(0);
    auto* cab = &chain.moduleAt(1);
    auto snapshot = scene::capture(chain);
    snapshot.transitionMs = 0;
    bool equal = true;
    for (int i = 0; i < 16; ++i)
    {
        std::vector<float> input(64, i == 0 ? 0.2f : 0);
        auto original = input;
        snapshot.outputDb = i % 2 ? -6.0206f : 0;
        equal &= chain.pushScene(snapshot);
        chain.process(input);
        reference.process(original);
        for (std::size_t j = 0; j < input.size(); ++j)
            equal &= std::abs(input[j] - original[j] * (i % 2 ? 0.5f : 1)) < 1e-5f;
    }
    check(equal && &chain.moduleAt(0) == nam && &chain.moduleAt(1) == cab,
          "mesmas instancias e mesmo historico de NAM e IR que a referencia continua");
}
#endif
}

int main()
{
#ifdef __APPLE__
    midiPackets();
#endif
    atomicBatch();
    mixer();
    tails();
#ifndef __EMSCRIPTEN__
    stress();
    loadedModels();
#endif
    return reportResults();
}
