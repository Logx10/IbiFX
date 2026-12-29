// Testes da GearLibrary.
//
// O catálogo é dado escrito à mão, e preset::apply() IGNORA em silêncio um
// parâmetro que o módulo não reconhece (ver Preset.cpp). Um "drvie" digitado
// errado numa receita de ampli passaria despercebido para sempre — por isso
// o teste mais importante aqui confere cada parâmetro de cada equipamento
// contra o módulo de verdade.
//
// A infra de verificação vive em test_helpers.h.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "BritPreamp.h"
#include "GearLibrary.h"
#include "ModuleChain.h"
#include "IronClamp.h"
#include "OrangeSqueeze.h"
#include "Preset.h"
#include "HallReverb.h"
#include "ScreamerDrive.h"
#include "ScreamerTone.h"
#include "Serialization.h"
#include "WavFile.h"
#include "offline.h"
#include "test_helpers.h"

namespace
{
// Arquivo gravado antes da linha "format": o formato 1, que passa pelas
// migrações deduzidas da estrutura.
std::string legacyText(const Preset& preset)
{
    std::string text = preset::serialize(preset);
    const std::string line = "format " + std::to_string(preset::kFormat) + "\n";
    text.erase(text.find(line), line.size());
    return text;
}

std::filesystem::path tempDir()
{
    return std::filesystem::temp_directory_path() / "ibifx_test_gear_irs";
}

void writeIr(const std::filesystem::path& path)
{
    WavFile file;
    file.sampleRate = 48000.0;
    file.channels = {{1.0f, 0.5f, 0.25f}};
    wav::write(path.string(), file);
}

bool throws(const GearLibrary& library, const Rig& rig)
{
    try
    {
        library.buildPreset(rig, "x");
    }
    catch (const std::runtime_error&)
    {
        return true;
    }
    return false;
}

void testAmpTonePresetMigration()
{
    const GearLibrary library;
    for (const std::string id : {"amp.brit-200", "amp.brit-silver", "amp.modern-hi-gain"})
    {
        const auto& revision = *GearLibrary::ampToneRevision(id);
        auto old = library.buildSignalChain({id, "eq.tone-stack"}, "EQ antigo");
        const auto size = old.chainItems.front().moduleCount;
        const auto tone = std::find_if(old.modules.begin(), old.modules.begin() + static_cast<std::ptrdiff_t>(size),
            [](const auto& module) { return module.type == "ToneStack"; });
        const auto offset = std::distance(old.modules.begin(), tone);
        tone->parameters = {{"bass", 0.27f}, {"mid", 0.82f}, {"treble", 0.32f}};
        if (id == "amp.modern-hi-gain") tone->parameters.emplace_back("circuit", 1.0f);
        tone->bypassed = true;
        tone[1].parameters = {{"gain", revision.previousPowerMaster}};
        old.modules[size - 1].parameters = {{"gain", revision.previousOutput * 0.5f}};
        const auto migrated = preset::deserialize(legacyText(old));
        ModuleChain chain;
        preset::apply(migrated, chain);
        checkClose(chain.moduleAt(offset).findParameter("circuit")->value(), revision.circuit, "carrega o EQ identificado de " + id);
        checkClose(chain.moduleAt(offset).findParameter("bass")->value(), 0.27f, "preserva a posicao de Bass");
        checkClose(chain.moduleAt(offset).findParameter("mid")->value(), 0.82f, "preserva a posicao de Mid");
        checkClose(chain.moduleAt(offset).findParameter("treble")->value(), 0.32f, "preserva a posicao de Treble");
        check(migrated.modules[offset].bypassed, "preserva bypass do EQ identificado");
        checkClose(chain.moduleAt(offset + 1).findParameter("gain")->value(), revision.powerMaster, "converte o Power Master de fabrica");
        checkClose(chain.moduleAt(size - 1).findParameter("gain")->value(), revision.output * 0.5f, "preserva a posicao relativa de Output");
        checkClose(chain.moduleAt(size).findParameter("circuit")->value(), 0.0f, "o EQ de rack ao lado continua Bassman");
        const auto once = preset::serialize(migrated);
        check(preset::serialize(preset::deserialize(once)) == once, "reabrir o preset nao reaplica a compensacao");

        old.modules.resize(size);
        Preset::ModuleState limiter;
        limiter.type = "Limiter";
        old.modules.push_back(limiter);
        old.chainItems.clear();
        old.rig.amp = id;
        const auto rig = preset::deserialize(legacyText(old));
        preset::apply(rig, chain);
        checkClose(chain.moduleAt(offset).findParameter("circuit")->value(), revision.circuit, "migra tambem um rig sem agrupamento");
    }
}

void testBlackfacePresetMigration()
{
    const std::string modules =
        "module HighPass 1\nparam frequency 70\n"
        "module Gain 1\nparam gain 2\n"
        "module Preamp 1\nparam drive 0.45\n"
        "module ToneStack 1\nparam bass 0.24\nparam mid 0.58\nparam treble 0.76\n"
        "module Gain 0\nparam gain 2.5\n"
        "module PowerAmp 0\nparam sag 0.12\n"
        "module Gain 0\nparam gain 0.7\n";
    const auto grouped = preset::deserialize("preset AB763\nitem amp.american-clean 7\nitem eq.tone-stack 1\n"
                                            + modules + "module ToneStack 0\nparam bass 0.1\n");
    check(grouped.chainItems.size() == 2 && grouped.chainItems[0].moduleCount == 4
          && grouped.chainItems[1].moduleCount == 1 && grouped.modules.size() == 5,
          "AB763: atualiza apenas os modulos internos do amp");
    if (grouped.modules.size() != 5 || grouped.modules.front().type != "BlackfacePreamp")
    {
        check(false, "AB763: substitui o pre e o EQ pelo circuito entre os triodos");
        return;
    }

    ModuleChain chain;
    preset::apply(grouped, chain);
    check(grouped.modules.front().bypassed, "AB763: preserva bypass do pre anterior");
    checkClose(chain.moduleAt(0).findParameter("volume")->value(), 0.2f, "AB763: migra Gain para Volume");
    checkClose(chain.moduleAt(0).findParameter("bass")->value(), 0.24f, "AB763: preserva Bass");
    checkClose(chain.moduleAt(0).findParameter("mid")->value(), 0.58f, "AB763: preserva Mid");
    checkClose(chain.moduleAt(0).findParameter("treble")->value(), 0.76f, "AB763: preserva Treble");
    checkClose(chain.moduleAt(1).findParameter("gain")->value(), 2.5f, "AB763: preserva Power Master");
    const auto& feel = *GearLibrary::ampFeel("amp.american-clean");
    checkClose(chain.moduleAt(2).findParameter("sag")->value(),
               std::lerp(feel.sag, 1.0f, (0.12f - feel.previousSag) / (1.0f - feel.previousSag)),
               "AB763: Sag um pouco acima do de fabrica continua um pouco acima");
    checkClose(chain.moduleAt(3).findParameter("gain")->value(), 0.7f, "AB763: preserva Output");
    checkClose(chain.moduleAt(0).findParameter("bright")->value(), 0.0f, "AB763: preset antigo abre sem Bright, como soava");
    checkClose(chain.moduleAt(4).findParameter("bass")->value(), 0.1f, "AB763: preserva EQ de rack ao lado");
    const std::string saved = preset::serialize(grouped);
    check(preset::serialize(preset::deserialize(saved)) == saved, "AB763: reabrir nao converte Volume outra vez");

    const auto rig = preset::deserialize("preset AB763\nrig amp amp.american-clean\n" + modules + "module Limiter 0\n");
    check(rig.modules.size() == 5 && rig.modules.front().type == "BlackfacePreamp",
          "AB763: migra o amp identificado no rig antigo");
    const auto raw = preset::deserialize("preset AB763\n" + modules);
    check(raw.modules.size() == 7 && raw.modules[3].type == "ToneStack",
          "AB763: modulos avulsos conservam o circuito salvo");
}
using SavedParameters = std::vector<std::pair<std::string, float>>;

float saved(const SavedParameters& parameters, const std::string& id)
{
    const auto found = std::find_if(parameters.begin(), parameters.end(), [&](const auto& p) { return p.first == id; });
    return found == parameters.end() ? -1.0f : found->second;
}

void store(SavedParameters& parameters, const std::string& id, float value)
{
    for (auto& parameter : parameters)
        if (parameter.first == id) { parameter.second = value; return; }
    parameters.emplace_back(id, value);
}

// Devolve a receita de um amp com BritPreamp a quando ele usava o Preamp.
// No Chime 30, o High Cut fica entre a potencia e o Output.
std::size_t britOutput(const GearLibrary::BritVoicing& voice)
{
    return voice.circuit == static_cast<float>(BritPreamp::Chime30) ? 7 : 6;
}

void ageBritRecipe(Preset& preset, std::size_t first, const GearLibrary::BritVoicing& voice,
                   const GearLibrary::AmpFeel& feel)
{
    auto& m = preset.modules;
    store(m[first].parameters, "frequency", voice.previousHighPass);
    store(m[first + 1].parameters, "gain", voice.previousInput);
    m[first + 2].type = "Preamp";
    m[first + 2].parameters = {{"drive", feel.drive}, {"stage2", feel.stage2}, {"stage3", feel.stage3}, {"gain", 0.5f}};
    store(m[first + 4].parameters, "gain", voice.previousPowerMaster);
    store(m[first + 5].parameters, "drive", voice.previousPowerDrive);
    store(m[first + britOutput(voice)].parameters, "gain", voice.previousOutput);
}

// Devolve um modulo a como o formato 4 o gravava.
void ageModule(const std::string& type, SavedParameters& parameters, const GearLibrary::AmpFeel& feel)
{
    const auto drop = [&](const std::string& id) {
        std::erase_if(parameters, [&](const auto& parameter) { return parameter.first == id; });
    };
    if (type == "Preamp" && feel.drive > 0.0f)
    {
        drop("gain");
        store(parameters, "stage2", feel.stage2 * 0.1f);
    }
    if (type == "PowerAmp")
    {
        drop("sagLoad");
        drop("sagTime");
        store(parameters, "sag", feel.previousSag);
    }
}

std::string format4(const Preset& preset)
{
    std::string text = preset::serialize(preset);
    const std::string line = "format " + std::to_string(preset::kFormat) + "\n";
    text.replace(text.find(line), line.size(), "format 4\n");
    return text;
}

// Presets ate o formato 4: cada amp volta aos valores de fabrica novos, com o
// Output compensado, tambem nas cenas, no rig antigo e com um pedal no loop.
void testAmpFeelMigration()
{
    std::cout << "Gain e Sag de presets antigos\n";
    const GearLibrary library;
    for (const auto* amp : library.modelsIn(GearCategory::Amp))
    {
        const auto* feel = GearLibrary::ampFeel(amp->id);
        if (!feel || GearLibrary::britVoicing(amp->id)) continue;
        for (const std::string shape : {"itens", "loop", "rig"})
        {
            const auto current = library.buildSignalChain({"stomp.clean-boost", amp->id}, "Antigo");
            auto old = current;
            std::size_t shift = 0;
            const std::size_t first = current.chainItems[0].moduleCount;
            const std::size_t split = first + *GearLibrary::loopPoint(*amp);
            if (shape == "loop")
            {
                const auto effect = library.buildSignalChain({"stomp.clean-boost"}, "Loop");
                shift = effect.chainItems[0].moduleCount;
                old.modules.insert(old.modules.begin() + static_cast<std::ptrdiff_t>(split),
                                   effect.modules.begin(), effect.modules.begin() + static_cast<std::ptrdiff_t>(shift));
                old.chainItems.insert(old.chainItems.begin() + 2, effect.chainItems[0]);
                old.chainItems[1].loopItems = 1;
            }
            if (shape == "rig")
            {
                old.chainItems.clear();
                old.rig.amp = amp->id;
            }
            for (std::size_t i = first; i < old.modules.size(); ++i)
                ageModule(old.modules[i].type, old.modules[i].parameters, *feel);

            Scene scene;
            scene.name = "Solo";
            for (const auto& module : old.modules) scene.slots.push_back({module.type, false, false, module.parameters});
            for (auto& slot : scene.slots)
                if (slot.type == "PowerAmp") store(slot.parameters, "sag", 0.0f);
            old.scenes[0] = scene;

            const auto migrated = preset::deserialize(format4(old));
            const std::string label = amp->id + " (" + shape + ")";
            bool afterPower = false, outputSeen = false;
            for (std::size_t i = first; i < first + current.chainItems[1].moduleCount; ++i)
            {
                const std::size_t at = i + (i >= split ? shift : 0);
                const auto& type = current.modules[i].type;
                const auto& now = migrated.modules[at].parameters;
                const auto& inScene = migrated.scenes[0]->slots[at].parameters;
                if (type == "Preamp" && feel->drive > 0.0f)
                {
                    check(std::fabs(saved(now, "gain") - 0.5f) < 1e-3f, label + ": Gain de fabrica cai no meio");
                    check(std::fabs(saved(inScene, "gain") - 0.5f) < 1e-3f, label + ": Gain tambem na cena");
                    checkClose(saved(now, "stage2"), feel->stage2, label + ": segundo estagio da receita");
                }
                if (type == "PowerAmp")
                {
                    checkClose(saved(now, "sag"), feel->sag, label + ": Sag de fabrica continua o de fabrica");
                    checkClose(saved(now, "sagLoad"), feel->sagLoad, label + ": carga da receita");
                    checkClose(saved(inScene, "sag"), 0.0f, label + ": Sag zero na cena continua zero");
                    afterPower = true;
                }
                else if (afterPower && !outputSeen && type == "Gain")
                {
                    const float before = saved(old.modules[at].parameters, "gain");
                    check(std::fabs(saved(now, "gain") - before * feel->level) < 1e-4f, label + ": Output compensado");
                    check(std::fabs(saved(inScene, "gain") - before * feel->level) < 1e-4f, label + ": Output na cena");
                    outputSeen = true;
                }
            }
            check(afterPower && outputSeen, label + ": potencia e Output encontrados");
            check(migrated.modules[0].parameters == old.modules[0].parameters, label + ": o pedal da frente nao muda");
            const auto once = preset::serialize(migrated);
            check(preset::serialize(preset::deserialize(once)) == once, label + ": reabrir nao converte outra vez");
        }
    }
}
// Amps britanicos salvos com o Preamp, no formato 4 e no 5: viram o circuito
// novo com os knobs na proporcao de fabrica, tambem nas cenas.
void testBritPreampMigration()
{
    std::cout << "amps com o Preamp antigo passam ao pre do circuito\n";
    const GearLibrary library;
    for (const std::string id : {"amp.brit-plexi", "amp.brit-800", "amp.brit-200", "amp.chime-30", "amp.tweed-59",
                                 "amp.modern-hi-gain"})
        for (const bool four : {true, false})
        {
            const auto& voice = *GearLibrary::britVoicing(id);
            const auto& feel = *GearLibrary::ampFeel(id);
            const std::size_t out = britOutput(voice);
            const auto current = library.buildSignalChain({"stomp.clean-boost", id}, "Antigo");
            const std::size_t first = current.chainItems[0].moduleCount;
            auto old = current;
            ageBritRecipe(old, first, voice, feel);
            store(old.modules[first + 4].parameters, "gain", voice.previousPowerMaster * 1.5f);
            store(old.modules[first + 3].parameters, "bass", 0.33f);
            old.modules[first + 2].bypassed = true;
            if (four)
            {
                ageModule("Preamp", old.modules[first + 2].parameters, feel);
                ageModule("PowerAmp", old.modules[first + 5].parameters, feel);
                store(old.modules[first + out].parameters, "gain", voice.previousOutput / feel.level);
            }
            Scene scene;
            scene.name = "Solo";
            for (const auto& module : old.modules) scene.slots.push_back({module.type, false, false, module.parameters});
            old.scenes[1] = scene;

            const auto migrated = preset::deserialize(four ? format4(old) : preset::serialize(old));
            const std::string label = id + (four ? " (formato 4)" : " (formato 5)");
            const auto& m = migrated.modules;
            const auto& slots = migrated.scenes[1]->slots;
            const bool modern = id == "amp.modern-hi-gain";
            const std::string type = modern ? "ModernPreamp" : "BritPreamp";
            check(m[first + 2].type == type && slots[first + 2].type == type, label + ": troca o pre, tambem na cena");
            check(m[first + 2].bypassed, label + ": preserva o bypass");
            check(std::fabs(saved(m[first + 2].parameters, "gain") - voice.gainAtHalf) < 1e-3f, label + ": Gain com a mesma sujeira");
            checkClose(saved(m[first + 2].parameters, modern ? "channel" : "circuit"), voice.circuit, label + ": circuito do amp");
            checkClose(saved(m[first].parameters, "frequency"), GearLibrary::kBritHighPass, label + ": o grave passa ao circuito");
            check(std::fabs(saved(m[first + 4].parameters, "gain") - voice.powerMaster * 1.5f) < 1e-4f, label + ": Power Master na proporcao");
            checkClose(saved(m[first + 3].parameters, "bass"), 0.33f, label + ": EQ intacto");
            const float output = voice.output * std::pow(10.0f, voice.makeupDb[2] / 20.0f);
            check(std::fabs(saved(m[first + out].parameters, "gain") - output) < 1e-3f, label + ": Output compensado");
            check(std::fabs(saved(slots[first + out].parameters, "gain") - output) < 1e-3f, label + ": Output da cena compensado");
            const auto once = preset::serialize(migrated);
            check(preset::serialize(preset::deserialize(once)) == once, label + ": reabrir nao converte outra vez");
        }
}

// O Brit Silver de um canal so abre no Lead, com a sujeira e o volume parecidos,
// tambem nas cenas. Receita mexida a mao fica como esta.
void testBritSilverMigration()
{
    std::cout << "Brit Silver antigo passa ao JubileePreamp no Lead\n";
    const GearLibrary library;
    const std::string id = "amp.brit-silver";
    const auto& feel = *GearLibrary::ampFeel(id);
    const auto current = library.buildSignalChain({"stomp.clean-boost", id}, "Antigo");
    const std::size_t first = current.chainItems[0].moduleCount;
    auto old = current;
    const auto put = [&](std::size_t at, const char* type, std::vector<std::pair<std::string, float>> parameters) {
        old.modules[first + at].type = type;
        old.modules[first + at].parameters = std::move(parameters);
    };
    put(0, "HighPass", {{"frequency", 100.0f}});
    put(1, "Gain", {{"gain", 2.0f}});
    put(2, "Preamp", {{"interstage", 8000.0f}, {"drive", feel.drive}, {"stage2", feel.stage2},
                      {"stage3", feel.stage3}, {"gain", 0.7f}});
    put(3, "AsymmetricClipper", {{"drive", 3.0f}, {"bias", 0.25f}});
    Scene scene;
    scene.name = "Base";
    for (const auto& module : old.modules) scene.slots.push_back({module.type, false, false, module.parameters});
    store(scene.slots[first + 2].parameters, "gain", 0.2f);
    old.scenes[1] = scene;

    const auto migrated = preset::deserialize(preset::serialize(old));
    const auto& m = migrated.modules;
    const auto& slots = migrated.scenes[1]->slots;
    check(m[first + 2].type == "JubileePreamp" && slots[first + 2].type == "JubileePreamp", "troca o pre, tambem na cena");
    checkClose(saved(m[first + 2].parameters, "channel"), 0.0f, "abre no Lead");
    checkClose(saved(m[first + 2].parameters, "gain"), 0.55f, "Gain com a mesma sujeira");
    checkClose(saved(slots[first + 2].parameters, "gain"), 0.1f, "Gain da cena com a mesma sujeira");
    const auto once = preset::serialize(migrated);
    check(preset::serialize(preset::deserialize(once)) == once, "reabrir nao converte outra vez");

    const auto play = [](Preset preset) {
        preset.scenes = {};
        ModuleChain chain;
        preset::apply(preset, chain);
        chain.prepare(48000.0, 128);
        std::vector<float> out, block(128);
        for (int n = 0; n < 24000; n += 128)
        {
            for (int k = 0; k < 128; ++k)
                block[static_cast<std::size_t>(k)] = 0.2f * static_cast<float>(std::sin(0.0288 * (n + k)) * std::exp(-1e-4 * (n + k)));
            chain.process(block);
            out.insert(out.end(), block.begin(), block.end());
        }
        return out;
    };
    const auto rms = [](const std::vector<float>& signal) {
        double sum = 0.0;
        for (const float x : signal) sum += static_cast<double>(x) * x;
        return std::sqrt(sum / static_cast<double>(signal.size()));
    };
    const double change = 20.0 * std::log10(rms(play(migrated)) / rms(play(old)));
    std::cout << "  volume " << change << " dB\n";
    check(std::fabs(change) < 3.0, "volume parecido com o de antes");

    store(old.modules[first + 3].parameters, "bias", 0.1f);
    const auto edited = preset::deserialize(preset::serialize(old));
    check(edited.modules[first + 2].type == "Preamp", "receita mexida a mao fica como esta");
}
}

// ---------------------------------------------------------------------

void testBuiltInCatalogHasEveryCategoryButCabinet()
{
    std::cout << "catalogo embutido tem stomps, amps e rack\n";

    GearLibrary library;

    check(!library.modelsIn(GearCategory::Stomp).empty(), "ha stomps");
    check(!library.modelsIn(GearCategory::Amp).empty(), "ha amps");
    check(!library.modelsIn(GearCategory::Rack).empty(), "ha rack");
    check(library.modelsIn(GearCategory::Cabinet).empty(), "sem cabinets antes do scan");
}

void testIdsAreUnique()
{
    std::cout << "ids sao unicos\n";

    GearLibrary library;
    std::set<std::string> seen;
    bool unique = true;

    for (const GearModel& model : library.models())
    {
        if (!seen.insert(model.id).second)
        {
            std::cout << "  repetido: " << model.id << "\n";
            unique = false;
        }
    }

    check(unique, "nenhum id repetido");
}

// Cada parâmetro de cada receita precisa existir no módulo e caber na faixa
// dele — senão o valor seria ignorado ou cortado na borda sem aviso.
void testEveryRecipeParameterExistsAndFitsItsRange()
{
    std::cout << "toda receita usa parametros validos\n";

    GearLibrary library;
    bool allValid = true;

    for (const GearModel& model : library.models())
    {
        Preset single;
        single.modules = model.modules;

        ModuleChain chain;
        preset::apply(single, chain);

        for (std::size_t m = 0; m < model.modules.size(); ++m)
        {
            const AudioModule& audioModule = chain.moduleAt(m);

            for (const auto& [id, value] : model.modules[m].parameters)
            {
                const Parameter* parameter = audioModule.findParameter(id);
                if (parameter == nullptr)
                {
                    std::cout << "  " << model.id << ": " << audioModule.name()
                              << " nao tem '" << id << "'\n";
                    allValid = false;
                }
                else if (value < parameter->minValue() || value > parameter->maxValue())
                {
                    std::cout << "  " << model.id << ": " << id << " = " << value
                              << " fora da faixa\n";
                    allValid = false;
                }
            }
        }
    }

    check(allValid, "todos os parametros existem e estao dentro da faixa");
}

// Cada knob de painel precisa apontar para um módulo que existe na receita,
// um parâmetro que esse módulo tem, e uma faixa que cabe na dele — e o
// valor da receita precisa estar dentro da faixa do knob, senão o painel
// nasceria com o knob "fora do batente".
void testEveryControlPointsToARealParameter()
{
    std::cout << "todo knob de painel aponta para um parametro real\n";

    GearLibrary library;
    bool allValid = true;
    bool everyModelHasControls = true;

    for (const GearModel& model : library.models())
    {
        // O Merge é a única exceção: só junta os caminhos, não tem o que
        // ajustar (o volume de cada caminho mora no marcador que o abre).
        if (model.controls.empty() && model.id != "route.merge")
            everyModelHasControls = false;

        Preset single;
        single.modules = model.modules;
        ModuleChain chain;
        preset::apply(single, chain);

        for (const GearControl& control : model.controls)
        {
            if (control.moduleOffset >= chain.size())
            {
                std::cout << "  " << model.id << ": " << control.label << " fora da receita\n";
                allValid = false;
                continue;
            }

            const Parameter* parameter = chain.moduleAt(control.moduleOffset).findParameter(control.parameterId);
            if (parameter == nullptr
                || control.minValue < parameter->minValue()
                || control.maxValue > parameter->maxValue()
                || control.minValue >= control.maxValue
                || parameter->value() < control.minValue
                || parameter->value() > control.maxValue)
            {
                std::cout << "  " << model.id << ": " << control.label << " invalido\n";
                allValid = false;
            }
        }
    }

    check(everyModelHasControls, "todo equipamento tem painel");
    check(allValid, "todos os knobs sao validos");
}

void testRigOrderIsStompAmpCabinetRackLimiter()
{
    std::cout << "rig segue a ordem stomp -> amp -> cabinet -> rack -> limiter\n";

    GearLibrary library;

    Rig rig;
    rig.stomps = {"stomp.gate", "stomp.yellow-drive"};
    rig.amp = "amp.brit-800";
    rig.rack = {"rack.hall"};

    const Preset result = library.buildPreset(rig, "Teste");

    check(result.name == "Teste", "nome do preset");
    check(result.modules.front().type == "NoiseGate", "primeiro e o gate");
    check(result.modules[1].type == "YellowDrive", "depois o drive");
    check(result.modules[result.modules.size() - 2].type == "Reverb", "rack logo antes do limiter");
    check(result.modules.back().type == "Limiter", "sempre termina no limiter");

    bool sawPowerAmp = false;
    for (const Preset::ModuleState& state : result.modules)
        sawPowerAmp = sawPowerAmp || state.type == "PowerAmp";
    check(sawPowerAmp, "o amp entrou na cadeia");

    ModuleChain chain;
    preset::apply(result, chain);
    check(chain.size() == result.modules.size(), "o preset aplica numa ModuleChain");
}

// A UI agrupa os pedais da tela por equipamento a partir desta lista — ela
// precisa bater, módulo a módulo, com o que buildPreset() monta.
void testRigModelsMatchBuildPreset()
{
    std::cout << "rigModels() bate com os modulos de buildPreset()\n";

    GearLibrary library;

    Rig rig;
    rig.stomps = {"stomp.clean-boost"};
    rig.amp = "amp.tweed-59";
    rig.rack = {"rack.slapback", "rack.room"};

    const std::vector<const GearModel*> models = library.rigModels(rig);
    check(models.size() == 4, "4 equipamentos");
    check(models[1]->id == "amp.tweed-59", "amp depois dos stomps");

    std::size_t total = 0;
    for (const GearModel* model : models)
        total += model->modules.size();

    check(total + 1 == library.buildPreset(rig, "x").modules.size(),
          "soma dos modulos + limiter = tamanho do preset");
}

void testEmptyRigIsJustTheLimiter()
{
    std::cout << "rig vazio vira so o limiter\n";

    GearLibrary library;
    const Preset result = library.buildPreset(Rig{}, "Vazio");

    check(result.modules.size() == 1, "um modulo");
    check(result.modules.front().type == "Limiter", "o limiter");
}

void testUnknownOrMisplacedGearThrows()
{
    std::cout << "id desconhecido ou na categoria errada lanca\n";

    GearLibrary library;

    Rig unknown;
    unknown.amp = "amp.nao-existe";
    check(throws(library, unknown), "amp desconhecido lanca");

    Rig misplaced;
    misplaced.stomps = {"amp.brit-800"};
    check(throws(library, misplaced), "amp na lista de stomps lanca");
}

// A cadeia livre não tem ordem por categoria: amp depois de cabinet, o
// mesmo pedal duas vezes e nenhum Limiter escondido no fim.
void testSignalChainKeepsAnyOrderAndDuplicates()
{
    std::cout << "cadeia livre aceita qualquer ordem e duplicatas\n";

    GearLibrary library;
    const GearModel* drive = library.find("stomp.yellow-drive");
    const GearModel* amp = library.find("amp.brit-800");
    const GearModel* eq = library.find("eq.high-pass");
    check(drive != nullptr && amp != nullptr && eq != nullptr, "modelos existem no catalogo");
    if (drive == nullptr || amp == nullptr || eq == nullptr)
        return;

    const Preset result = library.buildSignalChain(
        {"amp.brit-800", "stomp.yellow-drive", "eq.high-pass", "stomp.yellow-drive"}, "Livre");

    check(result.name == "Livre", "nome");
    check(result.rig.empty(), "sem rig legado");
    check(result.chainItems.size() == 4, "um item por equipamento, duplicatas inclusas");
    check(result.chainItems[0].gearId == "amp.brit-800", "amp primeiro");
    check(result.chainItems[1].gearId == "stomp.yellow-drive", "stomp depois do amp");
    check(result.chainItems[3].gearId == "stomp.yellow-drive", "mesmo stomp de novo");

    std::size_t covered = 0;
    for (const Preset::ChainItemState& item : result.chainItems)
        covered += item.moduleCount;
    check(covered == result.modules.size(), "itens cobrem a lista plana inteira");
    check(result.chainItems[0].moduleCount == amp->modules.size(), "amp ocupa a receita inteira");

    const std::size_t total = 2 * drive->modules.size() + amp->modules.size() + eq->modules.size();
    check(result.modules.size() == total, "nenhum Limiter implicito");
    check(result.modules.front().type == amp->modules.front().type, "receita do amp no inicio");

    ModuleChain chain;
    preset::apply(result, chain);
    check(chain.size() == total, "a cadeia livre aplica sem erro");
}

void testEmptySignalChainAndUnknownId()
{
    std::cout << "cadeia livre vazia e id desconhecido\n";

    GearLibrary library;
    const Preset empty = library.buildSignalChain({}, "Vazia");
    check(empty.modules.empty(), "lista vazia vira cadeia vazia");
    check(empty.chainItems.empty(), "sem itens");

    bool lancou = false;
    try
    {
        library.buildSignalChain({"amp.nao-existe"}, "x");
    }
    catch (const std::runtime_error&)
    {
        lancou = true;
    }
    check(lancou, "id desconhecido lanca");
}

// Passa um tom pela receita de um equipamento, em blocos do tamanho
// preparado como o callback faz, e devolve o nível de saída em dB relativo
// à entrada (RMS da segunda metade, depois do transiente).
double recipeGainDb(const GearLibrary& library, const std::string& gearId, double frequency, float amplitude)
{
    ModuleChain chain;
    preset::apply(library.buildSignalChain({gearId}, "teste"), chain);
    chain.prepare(44100.0, 512);

    std::vector<float> signal(22050);
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal[i] = amplitude * static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * frequency
                                                            * static_cast<double>(i) / 44100.0));

    for (std::size_t start = 0; start < signal.size(); start += 512)
    {
        std::vector<float> block(signal.begin() + static_cast<std::ptrdiff_t>(start),
                                 signal.begin() + static_cast<std::ptrdiff_t>(std::min(start + 512, signal.size())));
        chain.process(block);
        std::copy(block.begin(), block.end(), signal.begin() + static_cast<std::ptrdiff_t>(start));
    }

    double sum = 0.0;
    for (std::size_t i = signal.size() / 2; i < signal.size(); ++i)
        sum += static_cast<double>(signal[i]) * static_cast<double>(signal[i]);
    const double rms = std::sqrt(sum / static_cast<double>(signal.size() - signal.size() / 2));
    return 20.0 * std::log10(rms / (static_cast<double>(amplitude) / std::sqrt(2.0)));
}

void testTapeFinishRoundsPeaksAndDarkensTheTop()
{
    std::cout << "Tape Finish amacia picos e atenua agudos\n";
    const GearLibrary library;
    constexpr const char* id = "rack.tape-finish";
    const double quiet = recipeGainDb(library, id, 440.0, 0.02f);
    const double hot = recipeGainDb(library, id, 440.0, 0.8f);
    const double bright = recipeGainDb(library, id, 8000.0, 0.02f);
    check(std::abs(quiet) < 0.5, "Drive padrao preserva notas fracas perto da unidade");
    check(hot < quiet - 1.5, "Drive padrao reduz o ganho nas notas fortes");
    check(bright < quiet - 0.8, "Color padrao suaviza agudos");

    Rig rig;
    rig.rack = {id};
    const auto preset = preset::deserialize(preset::serialize(library.buildPreset(rig, "Fita")));
    ModuleChain chain;
    preset::apply(preset, chain);
    check(chain.size() == 2 && std::string(chain.moduleAt(0).name()) == "TapeFinish"
          && std::string(chain.moduleAt(1).name()) == "Limiter", "preset restaura Tape Finish antes do limiter");
}

void testGreenScreamerSymmetricSuppressesTheSecondHarmonic()
{
    std::cout << "Green Screamer clipa de forma simetrica\n";
    constexpr double twoPi = 6.283185307179586;
    constexpr double frequency = 1000.0;
    const GearLibrary library;

    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        WavFile input;
        input.sampleRate = rate;
        auto& samples = input.channels.emplace_back(static_cast<std::size_t>(rate / 5));
        for (std::size_t n = 0; n < samples.size(); ++n)
            samples[n] = static_cast<float>(0.25 * std::sin(twoPi * frequency * n / rate));

        const auto secondHarmonicRatio = [&](int blockSize) {
            const Preset saved = library.buildSignalChain({"stomp.green-screamer"}, "Green Screamer");
            const Preset reopened = preset::deserialize(preset::serialize(saved));
            ModuleChain chain;
            preset::apply(reopened, chain);
            const auto output = offline::processFile(input, chain, blockSize);
            const auto& channel = output.channels.front();
            const auto magnitude = [&](int harmonic) {
                double cosine = 0.0;
                double sine = 0.0;
                for (std::size_t n = channel.size() / 2; n < channel.size(); ++n)
                {
                    const double phase = twoPi * frequency * harmonic * n / rate;
                    cosine += channel[n] * std::cos(phase);
                    sine += channel[n] * std::sin(phase);
                }
                return std::hypot(cosine, sine);
            };
            return magnitude(2) / magnitude(1);
        };

        const std::string hz = " em " + std::to_string(static_cast<int>(rate)) + " Hz";
        check(secondHarmonicRatio(128) < 0.0001 && secondHarmonicRatio(64) < 0.0001,
              "segundo harmonico abaixo de -80 dBc nos dois tamanhos de bloco" + hz);
    }
}

void testGreenScreamer808RetainsBassAndFavorsMids()
{
    std::cout << "Green Screamer preserva sinal grave e amplifica mais os medios\n";
    const GearLibrary library;
    constexpr const char* id = "stomp.green-screamer";
    const double low = recipeGainDb(library, id, 20.0, 0.001f);
    const double bass = recipeGainDb(library, id, 82.0, 0.001f);
    const double mid = recipeGainDb(library, id, 1000.0, 0.001f);
    check(low > -2.0 && low < 6.0, "grave profundo passa em vez de sumir no filtro de 400 Hz");
    check(mid > bass + 7.0, "ganho extra se concentra nos medios");
    const double hot = recipeGainDb(library, id, 1000.0, 0.25f);
    check(hot < mid - 10.0 && hot > -6.0, "saturacao reduz o ganho sem suprimir a nota");
}

void testGreenScreamerVariantsMigrateToOneModel()
{
    std::cout << "Variantes do Green Screamer abrem como o modelo consolidado\n";
    const GearLibrary library;
    int listed = 0;
    for (const GearModel* model : library.modelsIn(GearCategory::Stomp))
        if (model->id.rfind("stomp.green-screamer", 0) == 0) ++listed;
    const GearModel* alias = library.find("stomp.green-screamer-808-circuit");
    check(listed == 1 && library.find("stomp.green-screamer-symmetric") == nullptr
          && library.find("stomp.green-screamer-808") == nullptr && alias != nullptr && alias->hidden,
          "catalogo lista um Green Screamer e mantem o ID do 808 fora do navegador");
    const auto& controls = library.find("stomp.green-screamer")->controls;
    check(controls.size() == 4 && controls[3].label == "Low Cut" && controls[3].moduleOffset == 0
          && controls[3].minValue == 20.0f, "Low Cut opcional parte do bloqueio de DC");

    const auto parameter = [](const Preset& preset, std::size_t module, const char* id) {
        for (const auto& [key, value] : preset.modules.at(module).parameters)
            if (key == id) return value;
        return -1.0f;
    };
    const GearModel* model = library.find("stomp.green-screamer");
    const auto types = [&](const Preset& preset, std::size_t first) {
        for (std::size_t i = 0; i < model->modules.size(); ++i)
            if (preset.modules.at(first + i).type != model->modules[i].type) return false;
        return true;
    };
    // Corte de 4 kHz contra 220 Hz do pedal em sinal fraco, pelos filtros
    // de um polo da receita anterior e pela resposta analógica da nova.
    const auto onePole = [](double cutoff, bool highPass) {
        const auto db = [&](double hz) {
            const double r = (hz / cutoff) * (hz / cutoff);
            return 10.0 * std::log10(highPass ? r / (1.0 + r) : 1.0 / (1.0 + r));
        };
        return db(4000.0) - db(220.0);
    };
    const auto newTilt = [&](double drive, double tone) {
        return onePole(20.0, true) + ScreamerDrive::smallSignalDb(drive, 4000.0)
             - ScreamerDrive::smallSignalDb(drive, 220.0) + ScreamerTone::responseDb(tone, 4000.0)
             - ScreamerTone::responseDb(tone, 220.0);
    };

    const auto old = preset::deserialize(
        "preset antigo\nitem stomp.green-screamer 4\nitem stomp.green-screamer-symmetric 4\n"
        "item stomp.green-screamer-808 4\nitem stomp.green-screamer-808-circuit 4\n"
        "module HighPass 0\nparam frequency 400\nmodule AsymmetricClipper 1\nparam drive 4\nparam bias 0.15\n"
        "module LowPass 0\nparam frequency 3000\nmodule Gain 0\nparam gain 1.2\n"
        "module HighPass 0\nparam frequency 400\nmodule AsymmetricClipper 0\nparam drive 12\nparam bias 0\n"
        "module LowPass 0\nparam frequency 500\nmodule Gain 0\nparam gain 3\n"
        "module HighPass 0\nparam frequency 20\nmodule ScreamerDrive 0\nparam drive 0.6\n"
        "module LowPass 0\nparam frequency 3000\nmodule Gain 0\nparam gain 0.7\n"
        "module HighPass 0\nparam frequency 20\nmodule ScreamerDrive 0\nparam drive 0.2\n"
        "module ScreamerTone 0\nparam tone 0.8\nmodule Gain 0\nparam gain 1.6\n");
    bool sameId = old.chainItems.size() == 4;
    for (const auto& item : old.chainItems) sameId = sameId && item.gearId == "stomp.green-screamer";
    check(sameId && types(old, 0) && types(old, 4) && types(old, 8) && types(old, 12),
          "as quatro variantes viram o mesmo modelo");
    check(old.modules[1].bypassed && parameter(old, 1, "drive") == 0.25f && parameter(old, 0, "frequency") == 20.0f
          && std::abs(newTilt(0.25, parameter(old, 2, "tone")) - onePole(400.0, true) - onePole(3000.0, false)) < 0.01
          && parameter(old, 3, "gain") > 0.0f && parameter(old, 3, "gain") < 1.2f,
          "assimetrico: Drive padrao, Tone com o mesmo corte, Level compensado e bypass preservado");
    check(parameter(old, 5, "drive") == 1.0f && parameter(old, 6, "tone") == 0.0f
          && parameter(old, 7, "gain") > 0.0f && parameter(old, 7, "gain") < 3.0f,
          "simetrico: extremos de Drive e Tone vao aos extremos");
    check(parameter(old, 9, "drive") == 0.6f && parameter(old, 11, "gain") == 0.7f
          && std::abs(ScreamerTone::responseDb(parameter(old, 10, "tone"), 4000.0)
                      - ScreamerTone::responseDb(parameter(old, 10, "tone"), 220.0) - onePole(3000.0, false)) < 0.01,
          "808 de Tone simples troca so o Tone");
    check(parameter(old, 13, "drive") == 0.2f && parameter(old, 14, "tone") == 0.8f
          && parameter(old, 15, "gain") == 1.6f, "808 de circuito so troca o ID");

    const auto rig = preset::deserialize(
        "preset rig\nrig stomp stomp.green-screamer-symmetric\nrig amp amp.american-clean\n"
        "module HighPass 0\nparam frequency 400\nmodule AsymmetricClipper 0\nparam drive 4\nparam bias 0\n"
        "module LowPass 0\nparam frequency 3000\nmodule Gain 0\nparam gain 1.2\n");
    check(rig.rig.stomps.front() == "stomp.green-screamer" && types(rig, 0), "rig antigo troca o ID e os modulos");

    // A receita do 808 de circuito soa igual depois da migração.
    WavFile input;
    input.sampleRate = 48000.0;
    auto& x = input.channels.emplace_back(4800);
    for (std::size_t n = 0; n < x.size(); ++n) x[n] = 0.3f * static_cast<float>(std::sin(0.05 * n));
    const auto renderOf = [&](const Preset& preset) {
        ModuleChain chain;
        preset::apply(preset, chain);
        return offline::processFile(input, chain, 128).channels.front();
    };
    const auto before = library.buildSignalChain({"stomp.green-screamer-808-circuit"}, "808");
    check(renderOf(preset::deserialize(preset::serialize(before)))
              == renderOf(library.buildSignalChain({"stomp.green-screamer"}, "Green Screamer")),
          "preset do 808 de circuito soa igual ao Green Screamer");
}

void testGreenScreamer808ActiveToneMatchesCircuit()
{
    std::cout << "Tone ativo do Green Screamer segue a curva analogica\n";
    const GearLibrary library;
    const auto active = library.buildSignalChain({"stomp.green-screamer"}, "Tone ativo");
    ModuleChain chain;
    preset::apply(preset::deserialize(preset::serialize(active)), chain);
    check(std::string(chain.moduleAt(2).name()) == "ScreamerTone", "preset carrega o Tone ativo");

    // Ganho AC em dB da rede de resistores e capacitores da Fig. 15
    // (DAFx-07), para 220, 1000 e 4000 Hz, sem Drive ou Level.
    constexpr std::array frequencies{220.0, 1000.0, 4000.0};
    constexpr std::array reference{
        std::array{-2.10, -9.64, -18.74},
        std::array{-1.14, -4.50, -14.26},
        std::array{-0.61, 0.52, -2.29},
    };
    AudioModule& tone = chain.moduleAt(2);
    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        bool matchesCurve = true;
        for (std::size_t pos = 0; pos < reference.size(); ++pos)
        {
            tone.findParameter("tone")->setValue(static_cast<float>(pos) * 0.5f);
            for (std::size_t i = 0; i < frequencies.size(); ++i)
            {
                tone.prepare(rate, 128);
                std::vector<float> samples(static_cast<std::size_t>(rate / 5));
                for (std::size_t n = 0; n < samples.size(); ++n)
                    samples[n] = 0.1f * static_cast<float>(std::sin(6.283185307179586 * frequencies[i] * n / rate));
                tone.process(samples);

                double energy = 0.0;
                const std::size_t start = samples.size() / 2;
                for (std::size_t n = start; n < samples.size(); ++n)
                    energy += static_cast<double>(samples[n]) * samples[n];
                const double meanSquare = energy / static_cast<double>(samples.size() - start);
                const double measured = 10.0 * std::log10(meanSquare / 0.005);
                matchesCurve = matchesCurve && std::abs(measured - reference[pos][i]) < 0.35;
            }
        }
        check(matchesCurve, "curvas em ate 0,35 dB da rede analogica em " + std::to_string(static_cast<int>(rate)) + " Hz");
    }

    bool analogMatches = true;
    for (std::size_t pos = 0; pos < reference.size(); ++pos)
        for (std::size_t i = 0; i < frequencies.size(); ++i)
            analogMatches = analogMatches
                         && std::abs(ScreamerTone::responseDb(0.5 * static_cast<double>(pos), frequencies[i])
                                     - reference[pos][i]) < 0.01;
    const double cut = ScreamerTone::responseDb(0.7, 4000.0) - ScreamerTone::responseDb(0.7, 220.0);
    check(analogMatches && std::abs(ScreamerTone::positionForTrebleCut(cut) - 0.7f) < 1e-4f,
          "resposta analogica e busca pelo corte de agudos conferem");
}

void testBlackRodentFilterFollowsRatCircuit()
{
    std::cout << "Black Rodent substitui Filter e migra presets antigos\n";
    const GearLibrary library;
    check(library.find("stomp.black-rodent-rc") == nullptr, "catalogo tem um so Black Rodent");
    const Preset revised = preset::deserialize(preset::serialize(
        library.buildSignalChain({"stomp.black-rodent"}, "Rodent revisado")));
    const std::string oldModules =
        "module HighPass 1\nparam frequency 400\nmodule Gain 1\nparam gain 4\n"
        "module Clipper 1\nparam threshold 0.4\nmodule LowPass 1\nparam frequency 2200\n"
        "module Gain 1\nparam gain 3\n";
    const Preset migrated = preset::deserialize("preset antigo\nitem stomp.black-rodent 5\n" + oldModules);
    ModuleChain chain;
    preset::apply(migrated, chain);
    check(chain.size() == 3 && migrated.chainItems.at(0).moduleCount == 3
          && std::string(chain.moduleAt(0).name()) == "RodentDrive"
          && std::string(chain.moduleAt(1).name()) == "RodentFilter", "preset antigo usa os estagios revisados");
    const float migratedPosition = chain.moduleAt(1).findParameter("position")->value();
    check(migratedPosition > 0.6f && migratedPosition < 0.7f,
          "frequencia antiga vira posicao com corte proximo");
    check(chain.isBypassed(0) && chain.isBypassed(1) && chain.isBypassed(2),
          "bypass do pedal sobrevive a migracao");
    checkClose(chain.moduleAt(0).findParameter("distortion")->value(), 3.0f / 7.0f,
               "posicao de Distortion preservada");
    checkClose(chain.moduleAt(2).findParameter("gain")->value(), 0.75f, "posicao de Volume preservada");
    const auto oldRig = preset::deserialize("preset rig\nrig stomp stomp.black-rodent\n" + oldModules
                                             + "module Limiter 0\n");
    check(library.matchesRig(oldRig, oldRig.rig), "preset antigo so com rig tambem migra");
    const auto mixed = preset::deserialize(
        "preset misto\nitem stomp.clean-boost 1\nitem stomp.black-rodent 5\nitem stomp.black-rodent 5\nitem - 1\n"
        "module Gain 0\nparam gain 2\n" + oldModules + oldModules + "module LowPass 0\n");
    check(mixed.modules.size() == 8 && mixed.modules[1].type == "RodentDrive"
          && mixed.modules[4].type == "RodentDrive" && mixed.modules[7].type == "LowPass",
          "dois Rodents migram e preservam os modulos vizinhos");
    const auto intermediate = preset::deserialize(
        "preset RC\nitem stomp.black-rodent 5\n"
        "module HighPass 0\nmodule Gain 0\nmodule Clipper 0\n"
        "module RodentFilter 0\nparam position 0.8\nmodule Gain 0\n");
    check(intermediate.modules.size() == 3 && intermediate.modules[1].type == "RodentFilter"
          && intermediate.modules[1].parameters[0].second == 0.8f, "preset RC conserva o Filter salvo");
    preset::apply(revised, chain);
    check(std::string(chain.moduleAt(1).name()) == "RodentFilter", "preset novo restaura Filter RC");

    Preset standalone;
    Preset::ModuleState standaloneFilter;
    standaloneFilter.type = "LowPass";
    standaloneFilter.parameters = {{"frequency", 2200.0f}};
    standalone.modules.push_back(standaloneFilter);
    check(preset::deserialize(preset::serialize(standalone)).modules[0].type == "LowPass",
          "LowPass avulso nao sofre migracao");

    // Medir o modulo isolado, sem a clipagem nao linear do restante do pedal.
    const auto measure = [&](double rate, float position, double frequency, int blockSize, float taper = 0.0f) {
        ModuleChain isolated;
        auto filter = preset::cloneModule(chain.moduleAt(1));
        filter->findParameter("position")->setValue(position);
        filter->findParameter("taper")->setValue(taper);
        isolated.add(std::move(filter));
        WavFile input;
        input.sampleRate = rate;
        auto& samples = input.channels.emplace_back(static_cast<std::size_t>(rate));
        for (std::size_t n = 0; n < samples.size(); ++n)
            samples[n] = static_cast<float>(0.1 * std::sin(2.0 * 3.14159265358979323846
                                      * frequency * static_cast<double>(n) / rate));
        const auto output = offline::processFile(input, isolated, blockSize);
        const auto& result = output.channels.front();
        double energy = 0.0;
        for (std::size_t n = result.size() / 2; n < result.size(); ++n)
            energy += static_cast<double>(result[n]) * result[n];
        const double rms = std::sqrt(energy / static_cast<double>(result.size() / 2));
        return 20.0 * std::log10(rms / (0.1 / std::sqrt(2.0)));
    };

    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const double open = measure(rate, 0.0f, 4000.0, 128);
        const double middle = measure(rate, 0.5f, 4000.0, 128);
        const double closed = measure(rate, 1.0f, 4000.0, 128);
        const double closedShortBlock = measure(rate, 1.0f, 4000.0, 64);
        check(open > middle + 2.5 && middle > closed + 14.0,
              "girar Filter a direita corta agudos em " + std::to_string(static_cast<int>(rate)) + " Hz");
        const double analog = -10.0 * std::log10(1.0 + std::pow(2.0 * 3.14159265358979323846
                                     * 4000.0 * 101500.0 * 3.3e-9, 2.0));
        check(std::abs(closed - analog) < 0.4 && std::abs(closedShortBlock - closed) < 0.05,
              "extremo fechado acompanha RC e independe do bloco");
        // Curso linear do pedal novo: o meio tem metade do potenciometro, e os extremos nao mudam.
        const double half = -10.0 * std::log10(1.0 + std::pow(2.0 * 3.14159265358979323846 * 4000.0 * 51500.0 * 3.3e-9, 2.0));
        check(std::abs(measure(rate, 0.5f, 4000.0, 128, 1.0f) - half) < 0.4
              && std::abs(measure(rate, 0.0f, 4000.0, 128, 1.0f) - open) < 0.01
              && std::abs(measure(rate, 1.0f, 4000.0, 128, 1.0f) - closed) < 0.01, "curso linear do Filter");
    }
}

void testBlackRodentDriveFollowsFeedbackNetwork()
{
    std::cout << "Black Rodent: realimentacao do LM308 e resposta a palhetada\n";
    const GearLibrary library;
    const auto measure = [&](double rate, int blockSize, double frequency, float amplitude, float distortion, float voice = 0.0f) {
        const auto recipe = library.buildSignalChain({"stomp.black-rodent"}, "Black Rodent");
        ModuleChain chain;
        preset::apply(recipe, chain);
        chain.moduleAt(0).findParameter("distortion")->setValue(distortion);
        chain.moduleAt(0).findParameter("voice")->setValue(voice);
        chain.remove(2);
        chain.remove(1);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate / 5));
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = amplitude * static_cast<float>(std::sin(6.283185307179586 * frequency * n / rate));
        const auto result = offline::processFile(input, chain, blockSize);
        const auto& samples = result.channels.front();
        const std::size_t start = samples.size() / 2;
        double energy = 0.0;
        for (std::size_t n = start; n < samples.size(); ++n)
            energy += static_cast<double>(samples[n]) * samples[n];
        return std::sqrt(2.0 * energy / (samples.size() - start)) / amplitude;
    };

    // Analise AC da rede continua, usando as impedancias em paralelo.
    // No meio do curso, o potenciometro aproximado fica perto de 10 kOhm.
    const auto analogGain = [](double frequency) {
        const std::complex<double> s(0.0, 6.283185307179586 * frequency);
        const auto feedback = 1.0 / (1.0 / 10001.0 + s * 100e-12);
        const auto ground = 1.0 / (47.0 + 1.0 / (s * 2.2e-6))
                          + 1.0 / (560.0 + 1.0 / (s * 4.7e-6));
        const auto openLoop = 6.283185307179586 * 1e6 / s;
        const auto input = s * 0.022 / (1.0 + s * 0.022);
        return std::abs(input / (1.0 / openLoop + 1.0 / (1.0 + feedback * ground)));
    };
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        for (double hz : {80.0, 220.0, 1000.0, 4000.0})
        {
            const double gain = measure(rate, 128, hz, 1e-5f, 0.5f);
            check(std::abs(20.0 * std::log10(gain / analogGain(hz))) < 0.6,
                  "ganho de pequeno sinal acompanha a rede analogica");
        }
        const double hot = measure(rate, 128, 1000.0, 0.25f, 1.0f);
        check(hot > 1.0 && hot < 4.0, "diodos limitam o ganho em sinal forte");
        check(std::abs(hot - measure(rate, 64, 1000.0, 0.25f, 1.0f)) < 1e-6,
              "clipagem nao muda com tamanho do bloco");

        // Voz 1: o Distortion sobe em dB por igual e o ganho e o mesmo do medio ao agudo.
        const auto voiced = [&](double hz, float distortion) { return 20.0 * std::log10(measure(rate, 128, hz, 1e-5f, distortion, 1.0f)); };
        for (float at : {0.25f, 0.5f, 0.75f, 1.0f})
            check(std::abs(voiced(1000.0, at) - 49.6 * at) < 0.7, "voz nova: 12,4 dB a cada quarto do Distortion");
        check(std::abs(voiced(4000.0, 1.0f) - voiced(1000.0, 1.0f)) < 0.7, "voz nova: sem realce nem perda de agudo no ganho");
        check(voiced(80.0, 1.0f) - voiced(1000.0, 1.0f) > voiced(80.0, 0.2f) - voiced(1000.0, 0.2f) + 4.0,
              "voz nova: o grave enche conforme o Distortion abre");
    }
}

// Voz 2: o Round Fuzz recebe a guitarra 5 dB mais forte, e o Green Siberian segura a
// nota fraca e satura o grave junto com o medio.
void testFuzzSustainVoices()
{
    std::cout << "voz 2 do Round Fuzz e do Green Siberian: mais sustain\n";
    const GearLibrary library;
    const auto level = [&](const char* id, const char* gain, float position, float voice, double hz, float amplitude) {
        ModuleChain chain;
        preset::apply(library.buildSignalChain({id}, "Fuzz"), chain);
        chain.moduleAt(0).findParameter(gain)->setValue(position);
        chain.moduleAt(0).findParameter("voice")->setValue(voice);
        WavFile input;
        input.sampleRate = 48000.0;
        auto& signal = input.channels.emplace_back(24000);
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = amplitude * static_cast<float>(std::sin(6.283185307179586 * hz * n / 48000.0));
        const auto samples = offline::processFile(input, chain, 128).channels.front();
        double energy = 0.0;
        for (std::size_t n = 12000; n < samples.size(); ++n) energy += static_cast<double>(samples[n]) * samples[n];
        return 10.0 * std::log10(energy / 12000.0);
    };
    for (float at : {0.0f, 0.5f, 1.0f})
        checkClose(static_cast<float>(level("stomp.round-fuzz", "fuzz", at, 2.0f, 330.0, 0.01f)),
                   static_cast<float>(level("stomp.round-fuzz", "fuzz", at, 1.0f, 330.0, 0.0178f)), "Round Fuzz: entrada 5 dB mais forte");
    const auto muff = [&](float at, float voice, double hz, float amplitude) { return level("stomp.green-siberian", "sustain", at, voice, hz, amplitude); };
    for (float at : {0.5f, 1.0f})
    {
        const double drop = muff(at, 2.0f, 330.0, 0.25f) - muff(at, 2.0f, 330.0, 0.001f);
        check(drop < 2.5 && drop < muff(at, 1.0f, 330.0, 0.25f) - muff(at, 1.0f, 330.0, 0.001f) - 1.0,
              "Green Siberian: a nota 48 dB mais fraca sai quase no mesmo volume");
        check(muff(at, 2.0f, 98.0, 0.4f) - muff(at, 2.0f, 392.0, 0.4f) < 4.0
              && muff(at, 1.0f, 98.0, 0.4f) - muff(at, 1.0f, 392.0, 0.4f) > 5.0, "Green Siberian: o grave satura junto com o medio");
    }
}

// Voz 2 do Bakersfield: transistor quase em corte. A nota fraca quase nao ganha, a media
// dispara e a forte satura, em qualquer taxa.
void testBakersfieldStarvedVoice()
{
    std::cout << "voz 2 do Bakersfield: corta a nota fraca e estoura no ataque\n";
    const GearLibrary library;
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto run = [&](float amplitude, float depth, int block) {
            ModuleChain chain;
            preset::apply(library.buildSignalChain({"stomp.bakersfield-fuzz"}, "Fuzz"), chain);
            chain.moduleAt(0).findParameter("depth")->setValue(depth);
            WavFile input;
            input.sampleRate = rate;
            auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate / 2));
            for (std::size_t n = 0; n < signal.size(); ++n)
                signal[n] = amplitude * static_cast<float>(std::sin(6.283185307179586 * 392.0 * n / rate));
            return offline::processFile(input, chain, block).channels.front();
        };
        const auto gain = [&](float amplitude, float depth) {
            const auto samples = run(amplitude, depth, 128);
            double energy = 0.0;
            for (std::size_t n = samples.size() / 2; n < samples.size(); ++n) energy += static_cast<double>(samples[n]) * samples[n];
            return 10.0 * std::log10(4.0 * energy / samples.size()) - 20.0 * std::log10(amplitude);
        };
        const double weak = gain(0.001f, 0.5f), middle = gain(0.063f, 0.5f), strong = gain(0.5f, 0.5f);
        check(std::abs(weak - 9.7) < 1.5, "ganho em sinal fraco acompanha a medida");
        check(middle > weak + 5.0 && strong < middle - 8.0, "a nota media dispara e a forte satura");
        check(run(0.25f, 0.3f, 128) == run(0.25f, 0.3f, 64), "a voz independe do tamanho do bloco");
    }
}

// Curso novo do Dist: no meio o pedal ainda distorce pouco, e a forca fica para o fim.
void testOrangeTurboGradualTravel()
{
    std::cout << "Orange Turbo: Dist gradual\n";
    const GearLibrary library;
    const auto level = [&](float at, float taper) {
        ModuleChain chain;
        preset::apply(library.buildSignalChain({"stomp.orange-turbo"}, "Turbo"), chain);
        chain.moduleAt(0).findParameter("distortion")->setValue(at);
        chain.moduleAt(0).findParameter("taper")->setValue(taper);
        WavFile input;
        input.sampleRate = 48000.0;
        auto& signal = input.channels.emplace_back(9600);
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = 0.0001f * static_cast<float>(std::sin(6.283185307179586 * 1000.0 * n / 48000.0));
        const auto samples = offline::processFile(input, chain, 128).channels.front();
        double energy = 0.0;
        for (std::size_t n = 4800; n < samples.size(); ++n) energy += static_cast<double>(samples[n]) * samples[n];
        return 10.0 * std::log10(energy);
    };
    check(level(0.5f, 1.0f) < level(0.5f, 0.0f) - 8.0, "no meio do curso ha bem menos ganho que antes");
    check(level(1.0f, 1.0f) - level(0.5f, 1.0f) > 2.0 * (level(0.5f, 1.0f) - level(0.0f, 1.0f)), "a segunda metade guarda a forca");
}

// A voz nova so vale para pedal novo: sem o parametro, o preset abre com o som de antes.
void testPedalVoicingIsOptInForSavedPresets()
{
    std::cout << "volume novo dos fuzzes e voz nova do Black Rodent nao mudam presets salvos\n";
    const GearLibrary library;
    struct Case { const char* id; std::size_t module; const char* key; float voice; double minimumDb; };
    for (const Case& item : {Case{"stomp.round-fuzz", 0, "voice", 2.0f, 9.9}, Case{"stomp.green-siberian", 0, "voice", 2.0f, 11.0},
                             Case{"stomp.bakersfield-fuzz", 0, "voice", 2.0f, 15.9}, Case{"stomp.gate", 0, "voice", 1.0f, -100.0},
                             Case{"stomp.orange-turbo", 0, "taper", 1.0f, -100.0}, Case{"stomp.ensemble-chorus", 0, "voice", 1.0f, -100.0}, Case{"stomp.blue-chorus", 0, "voice", 3.0f, -100.0}, Case{"stomp.rotovibe", 0, "voice", 1.0f, -100.0},
                             Case{"stomp.orange-swirl", 0, "voice", 1.0f, -100.0}, Case{"stomp.silver-siren", 0, "voice", 1.0f, -100.0}, Case{"stomp.seven-band", 0, "voice", 1.0f, -100.0}, Case{"stomp.chrome-wah", 0, "voice", 1.0f, -100.0},
                             Case{"stomp.analog-echo", 0, "voice", 1.0f, -100.0}, Case{"stomp.transpose", 0, "voice", 1.0f, -100.0}, Case{"stomp.octave-down", 0, "voice", 1.0f, -100.0},
                             Case{"stomp.saturator", 0, "voice", 1.0f, -100.0}, Case{"stomp.bit-crusher", 0, "voice", 1.0f, -100.0},
                             Case{"rack.slapback", 0, "voice", 2.0f, -100.0}, Case{"rack.digital-delay", 0, "voice", 1.0f, -100.0}, Case{"rack.long-echo", 0, "voice", 3.0f, -100.0},
                             Case{"rack.ping-pong", 0, "voice", 1.0f, -100.0}, Case{"rack.frequency-shifter", 0, "voice", 1.0f, -100.0},
                             Case{"stomp.iron-clamp", 0, "taper", 1.0f, -100.0},
                             Case{"rack.room", 0, "voice", 1.0f, -100.0}, Case{"rack.hall", 0, "voice", 2.0f, -100.0}, Case{"rack.stereo-hall", 0, "voice", 1.0f, -100.0},
                             Case{"rack.stereo-chorus", 0, "voice", 1.0f, -100.0}, Case{"stomp.black-rodent", 0, "voice", 1.0f, -100.0},
                             Case{"stomp.black-rodent", 1, "taper", 1.0f, -100.0}})
    {
        const std::string label = item.id;
        auto current = library.buildSignalChain({item.id}, "Voz");
        const auto& controls = library.find(item.id)->controls;
        check(std::none_of(controls.begin(), controls.end(), [&](const GearControl& c) { return c.parameterId == item.key; }),
              label + ": a voz fica fora do painel");
        const auto run = [&](const Preset& preset) {
            const Preset saved = preset::deserialize(preset::serialize(preset));
            ModuleChain chain;
            preset::apply(saved, chain);
            WavFile input;
            input.sampleRate = 48000.0;
            auto& signal = input.channels.emplace_back(12000);
            for (std::size_t n = 0; n < signal.size(); ++n)
                signal[n] = 0.1f * static_cast<float>(std::sin(6.283185307179586 * 330.0 * n / 48000.0));
            const auto samples = offline::processFile(input, chain, 128).channels.front();
            double energy = 0.0;
            for (std::size_t n = 6000; n < samples.size(); ++n) energy += static_cast<double>(samples[n]) * samples[n];
            return std::pair{chain.moduleAt(item.module).findParameter(item.key)->value(), 10.0 * std::log10(energy / 6000.0)};
        };
        const auto fresh = run(current);
        std::erase_if(current.modules[item.module].parameters, [&](const auto& parameter) { return parameter.first == item.key; });
        const auto old = run(current);
        check(fresh.first == item.voice && old.first == 0.0f, label + ": pedal novo guarda a voz e preset antigo fica sem ela");
        check(fresh.second - old.second > item.minimumDb, label + ": a voz nova sobe o volume");
        if (item.minimumDb > 0.0)
            check(fresh.second > 20.0 * std::log10(0.1 / std::numbers::sqrt2), label + ": no ajuste de fabrica sai mais alto que a entrada");
    }
}

void testOrangeTurboModesAndPresetMigration()
{
    std::cout << "Orange Turbo: modos I/II e migracao do EQ antigo\n";
    const GearLibrary library;
    const std::string oldModules =
        "module HighPass 1\nmodule Gain 1\nparam gain 6\nmodule Clipper 1\n"
        "module GraphicEQ 1\nparam band800 4\nparam band6400 -8\nmodule Gain 1\nparam gain 0.5\n";
    const auto old = preset::deserialize(
        "preset antigo\nitem stomp.clean-boost 1\nitem stomp.orange-turbo 5\nitem - 1\n"
        "module Gain 0\n" + oldModules + "module GraphicEQ 0\n");
    ModuleChain chain;
    preset::apply(old, chain);
    check(chain.size() == 3 && old.chainItems.at(1).moduleCount == 1
          && std::string(chain.moduleAt(1).name()) == "OrangeTurbo"
          && std::string(chain.moduleAt(2).name()) == "GraphicEQ",
          "converte o pedal e preserva a posicao do EQ vizinho");
    check(chain.isBypassed(1), "bypass do Orange Turbo preservado");
    checkClose(chain.moduleAt(1).findParameter("mode")->value(), 0.0f, "Turbo abaixo da metade vira I");
    checkClose(chain.moduleAt(1).findParameter("distortion")->value(), 0.5f, "Dist antigo migrado");
    checkClose(chain.moduleAt(1).findParameter("tone")->value(), 0.5f, "Tone antigo migrado");
    checkClose(chain.moduleAt(1).findParameter("level")->value(), 0.25f, "Level antigo migrado");
    const auto oldRig = preset::deserialize("preset rig\nrig stomp stomp.orange-turbo\n" + oldModules
                                             + "module Limiter 0\n");
    check(library.matchesRig(oldRig, oldRig.rig), "formato antigo de rig tambem converge para o mesmo pedal");

    const auto newPreset = preset::deserialize(preset::serialize(
        library.buildSignalChain({"stomp.orange-turbo"}, "Orange Turbo")));
    const auto gainDb = [&](double rate, double hz, float mode, float tone, int blockSize) {
        preset::apply(newPreset, chain);
        chain.moduleAt(0).findParameter("mode")->setValue(mode);
        chain.moduleAt(0).findParameter("tone")->setValue(tone);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate / 5));
        constexpr float peak = 0.0001f;
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = peak * static_cast<float>(std::sin(6.283185307179586 * hz * n / rate));
        const auto result = offline::processFile(input, chain, blockSize);
        const auto& samples = result.channels.front();
        double energy = 0.0;
        for (std::size_t n = samples.size() / 2; n < samples.size(); ++n)
            energy += static_cast<double>(samples[n]) * samples[n];
        return 10.0 * std::log10(4.0 * energy / (samples.size() * peak * peak));
    };

    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const double mid = gainDb(rate, 1050.0, 1.0f, 0.5f, 128);
        const double high = gainDb(rate, 2500.0, 1.0f, 0.5f, 128);
        check(mid > gainDb(rate, 1050.0, 0.0f, 0.5f, 128) + 8.0
              && high < gainDb(rate, 2500.0, 0.0f, 0.5f, 128) - 8.0,
              "modo II realca 1 kHz e cava 2,5 kHz comparado ao I");
        check(gainDb(rate, 4000.0, 0.0f, 1.0f, 128) > gainDb(rate, 4000.0, 0.0f, 0.0f, 128) + 8.0,
              "Tone abre os agudos");
        check(std::abs(mid - gainDb(rate, 1050.0, 1.0f, 0.5f, 64)) < 0.001,
              "resposta dos modos independe do bloco");
    }
}

void testYellowDriveCircuitAndPresetMigration()
{
    std::cout << "Yellow Drive: curva assimetrica do SD-1 e migracao\n";
    const GearLibrary library;
    const std::string oldModules =
        "module SoftClipper 1\nparam drive 5.25\nmodule Gain 1\nparam gain 1.25\n";
    const auto mixed = preset::deserialize(
        "preset misto\nitem - 1\nitem stomp.yellow-drive 2\nitem - 1\n"
        "module Gain 0\n" + oldModules + "module SoftClipper 0\n");
    ModuleChain chain;
    preset::apply(mixed, chain);
    check(chain.size() == 4 && mixed.chainItems.at(1).moduleCount == 2
          && std::string(chain.moduleAt(1).name()) == "YellowDrive"
          && std::string(chain.moduleAt(3).name()) == "SoftClipper",
          "converte apenas o grupo do Yellow Drive");
    check(chain.isBypassed(1) && chain.isBypassed(2), "bypass dos dois modulos preservado");
    checkClose(chain.moduleAt(1).findParameter("drive")->value(), 0.5f, "posicao de Drive preservada");
    checkClose(chain.moduleAt(1).findParameter("tone")->value(), 0.5f, "Tone novo entra no meio");
    checkClose(chain.moduleAt(2).findParameter("gain")->value(), 0.5f, "posicao de Level preservada");
    const auto oldRig = preset::deserialize("preset rig\nrig stomp stomp.yellow-drive\n"
                                             + oldModules + "module Limiter 0\n");
    check(library.matchesRig(oldRig, oldRig.rig), "preset com rig antigo conserva o agrupamento");

    const auto revised = preset::deserialize(preset::serialize(
        library.buildSignalChain({"stomp.yellow-drive"}, "Yellow Drive")));
    const auto harmonics = [&](double rate, int blockSize, double hz, double peak, float tone, float drive) {
        preset::apply(revised, chain);
        chain.moduleAt(0).findParameter("tone")->setValue(tone);
        chain.moduleAt(0).findParameter("drive")->setValue(drive);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate / 5));
        constexpr double twoPi = 6.283185307179586;
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = static_cast<float>(peak * std::sin(twoPi * hz * n / rate));
        const auto result = offline::processFile(input, chain, blockSize);
        const auto& samples = result.channels.front();
        const auto magnitude = [&](double frequency) {
            std::complex<double> sum{};
            for (std::size_t n = samples.size() / 2; n < samples.size(); ++n)
                sum += static_cast<double>(samples[n]) * std::polar(1.0, twoPi * frequency * n / rate);
            return 4.0 * std::abs(sum) / samples.size();
        };
        return std::array{magnitude(hz), magnitude(2.0 * hz)};
    };

    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        constexpr float drive = 2.5f / 9.5f;
        const auto bass = harmonics(rate, 128, 80.0, 0.0001, 0.5f, drive);
        const auto mid = harmonics(rate, 128, 1000.0, 0.0001, 0.5f, drive);
        check(mid[0] > 4.0 * bass[0], "ganho com sinal fraco favorece os medios");
        const auto overdriven = harmonics(rate, 128, 1000.0, 0.005, 0.5f, drive);
        check(overdriven[1] > 0.02 * overdriven[0], "diodos assimetricos geram segundo harmonico");
        const auto hot = harmonics(rate, 128, 1000.0, 0.25, 0.5f, drive);
        check(hot[0] / 0.25 < mid[0] / 0.001, "clipagem comprime a fundamental");
        const auto hotShort = harmonics(rate, 64, 1000.0, 0.25, 0.5f, drive);
        check(std::abs(hot[0] - hotShort[0]) < 1e-6 && std::abs(hot[1] - hotShort[1]) < 1e-6,
              "fundamental e segundo harmonico independem do bloco");
        const auto dark = harmonics(rate, 128, 4000.0, 0.0001, 0.0f, drive);
        const auto bright = harmonics(rate, 128, 4000.0, 0.0001, 1.0f, drive);
        check(bright[0] > 2.0 * dark[0], "Tone ativo abre os agudos");
    }
}

void testCleanBoostHeadroomAndPresetMigration()
{
    std::cout << "Clean Boost: ganho, margem antes da clipagem e migracao\n";
    const GearLibrary library;
    Rig rig;
    rig.stomps = {"stomp.orange-squeeze", "stomp.clean-boost"};
    auto legacy = library.buildPreset(rig, "Rig antigo");
    legacy.rig = rig;
    legacy.modules[1].type = "Gain";
    legacy.modules[1].parameters = {{"gain", 2.0f}};
    legacy.modules[1].bypassed = true;
    const auto oldRig = preset::deserialize(legacyText(legacy));
    check(library.matchesRig(oldRig, rig) && oldRig.modules[0].type == "OrangeSqueeze"
          && oldRig.modules[1].bypassed, "migra o boost no rig sem trocar o compressor");

    const auto mixed = preset::deserialize(
        "preset misto\nitem - 1\nitem stomp.clean-boost 1\nitem stomp.clean-boost 1\n"
        "module Gain 0\nparam gain -2\nmodule Gain 1\nparam gain 2\nmodule Gain 0\nparam gain 0\n");
    check(mixed.modules[0].type == "Gain" && mixed.modules[0].parameters[0].second == -2.0f
          && mixed.modules[1].type == "CleanBoost" && mixed.modules[1].bypassed
          && mixed.modules[2].type == "CleanBoost" && mixed.modules[2].parameters[0].second == 0.0f,
          "migra somente boosts identificados e limita valores abaixo da unidade");

    const auto recipe = library.buildSignalChain({"stomp.clean-boost"}, "Clean Boost");
    const auto measure = [&](double rate, int blockSize, double hz, float amplitude, float control) {
        ModuleChain chain;
        preset::apply(recipe, chain);
        chain.moduleAt(0).findParameter("gain")->setValue(control);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate / 2));
        constexpr double twoPi = 6.283185307179586;
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = amplitude * static_cast<float>(std::sin(twoPi * hz * n / rate));
        const auto result = offline::processFile(input, chain, blockSize);
        const auto& samples = result.channels.front();
        std::complex<double> fundamental{}, third{};
        for (std::size_t n = samples.size() / 2; n < samples.size(); ++n)
        {
            const double phase = twoPi * hz * n / rate;
            fundamental += static_cast<double>(samples[n]) * std::polar(1.0, phase);
            third += static_cast<double>(samples[n]) * std::polar(1.0, 3.0 * phase);
        }
        const double h1 = 4.0 * std::abs(fundamental) / samples.size();
        return std::array{20.0 * std::log10(h1 / amplitude), std::abs(third) / std::abs(fundamental)};
    };

    const float migratedGain = mixed.modules[1].parameters[0].second;
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto minimum = measure(rate, 128, 1000.0, 0.02f, 0.0f);
        const auto previousDefault = measure(rate, 128, 1000.0, 0.02f, migratedGain);
        const auto maximum = measure(rate, 128, 1000.0, 0.02f, 1.0f);
        check(std::abs(minimum[0] - 0.52) < 0.1 && std::abs(previousDefault[0] - 6.02) < 0.1
              && std::abs(maximum[0] - 26.34) < 0.1,
              "ganho minimo, 2x migrado e maximo seguem a rede de resistores");
        const auto bass = measure(rate, 128, 80.0, 0.02f, 1.0f);
        check(std::abs(bass[0] - maximum[0]) < 0.3 && maximum[1] < 0.0001,
              "resposta plana na guitarra e sem harmonicos relevantes abaixo do limite");
        const auto hot = measure(rate, 128, 1000.0, 0.25f, 1.0f);
        const auto hotShort = measure(rate, 64, 1000.0, 0.25f, 1.0f);
        check(hot[0] < maximum[0] - 2.0 && hot[1] > 0.08
              && std::abs(hot[0] - hotShort[0]) < 1e-6,
              "atingir a margem do op amp limita ganho e gera harmonicos");
    }
}

void testRoundFuzzCircuitAndPresetMigration()
{
    std::cout << "Round Fuzz: realimentacao, bias e transientes fortes\n";
    const GearLibrary library;
    const std::string original = "module Gain 1\nparam gain 6\n"
                                 "module AsymmetricClipper 1\nparam drive 20\nparam bias 0.5\n";
    const auto mixed = preset::deserialize(
        "preset misto\nitem - 1\nitem stomp.round-fuzz 2\nitem - 1\nmodule Gain 0\n"
        + original + "module AsymmetricClipper 0\n");
    check(mixed.modules.size() == 3 && mixed.chainItems[1].moduleCount == 1
          && mixed.modules[0].type == "Gain" && mixed.modules[2].type == "AsymmetricClipper"
          && mixed.modules[1].type == "RoundFuzz" && mixed.modules[1].bypassed,
          "migra o fuzz identificado e conserva bypass e modulos vizinhos");
    const auto oldRig = preset::deserialize(
        "preset antigo\nrig stomp stomp.round-fuzz\n" + original + "module Limiter 0\n");
    check(library.matchesRig(oldRig, oldRig.rig), "tambem migra preset com metadados de rig");

    ModuleChain chain;
    preset::apply(mixed, chain);
    checkClose(chain.moduleAt(1).findParameter("fuzz")->value(), 5.0f / 7.0f, "posicao de Fuzz preservada");
    checkClose(chain.moduleAt(1).findParameter("bias")->value(), 0.5f, "Bias de fabrica antigo vira centro");
    const auto recipe = library.buildSignalChain({"stomp.round-fuzz"}, "Round Fuzz");
    const auto run = [&](double rate, int block, float fuzz, float bias, float amplitude) {
        preset::apply(recipe, chain);
        chain.moduleAt(0).findParameter("fuzz")->setValue(fuzz);
        chain.moduleAt(0).findParameter("bias")->setValue(bias);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate / 2));
        constexpr double twoPi = 6.283185307179586;
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = amplitude * static_cast<float>(std::sin(twoPi * 1000.0 * n / rate));
        return offline::processFile(input, chain, block).channels.front();
    };
    const auto levels = [](const std::vector<float>& samples) {
        double dc = 0.0, energy = 0.0;
        for (std::size_t i = samples.size() / 2; i < samples.size(); ++i)
        {
            const double sample = samples[i];
            dc += sample;
            energy += sample * sample;
        }
        return std::pair{std::sqrt(2.0 * energy / samples.size()), 2.0 * dc / samples.size()};
    };
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto minFuzz = levels(run(rate, 128, 0.0f, 0.5f, 0.01f));
        const auto maxFuzz = levels(run(rate, 128, 1.0f, 0.5f, 0.01f));
        check(minFuzz.first > 0.008 && maxFuzz.first > minFuzz.first * 3.0,
              "Fuzz aumenta ganho sem apagar a nota fraca no minimo");
        const auto hot = run(rate, 128, 1.0f, 0.5f, 0.75f);
        const auto [rms, dc] = levels(hot);
        check(rms > 0.04 && rms < 0.6 && std::abs(dc) < 0.0001,
              "sinal forte continua audivel e sem DC depois do acoplamento");
        check(hot == run(rate, 64, 1.0f, 0.5f, 0.75f), "estado do circuito independe do tamanho do bloco");
        const auto lowBias = levels(run(rate, 128, 1.0f, 0.0f, 0.25f));
        const auto highBias = levels(run(rate, 128, 1.0f, 1.0f, 0.25f));
        check(lowBias.first > highBias.first * 1.3 && highBias.first > 0.04,
              "Bias muda a excursao sem suprimir a saida");
    }
}

void testGreenSiberianCircuitAndPresetMigration()
{
    std::cout << "Green Siberian: Tone passivo e sustain das duas malhas de diodos\n";
    const GearLibrary library;
    const std::string legacy = "module Gain 1\nparam gain 3\nmodule SoftClipper 1\nmodule GraphicEQ 1\n"
                               "module SoftClipper 1\nmodule GraphicEQ 1\nparam band3200 -4\nmodule Gain 1\nparam gain 0.3\n";
    const auto old = preset::deserialize("preset antigo\nitem stomp.green-siberian 6\nitem - 1\n"
                                        + legacy + "module Gain 0\n");
    check(old.modules.size() == 2 && old.chainItems[0].moduleCount == 1 && old.modules[0].bypassed
          && old.modules[0].type == "GreenSiberian" && old.modules[1].type == "Gain",
          "migra o fuzz agrupado, seu bypass e preserva o Gain vizinho");
    const auto oldRig = preset::deserialize("preset rig\nrig stomp stomp.clean-boost\nrig stomp stomp.green-siberian\n"
                                           "module Gain 0\nparam gain 2\n" + legacy + "module Limiter 0\n");
    check(library.matchesRig(oldRig, oldRig.rig), "migra tambem os dois pedais em ordem no rig antigo");

    ModuleChain chain;
    preset::apply(old, chain);
    checkClose(chain.moduleAt(0).findParameter("sustain")->value(), 2.0f / 7.0f, "Sustain mantem a posicao relativa");
    checkClose(chain.moduleAt(0).findParameter("tone")->value(), 0.5f, "Tone antigo de fabrica vira o centro");
    checkClose(chain.moduleAt(0).findParameter("volume")->value(), 0.6f, "Volume mantem a posicao relativa");
    const auto recipe = library.buildSignalChain({"stomp.green-siberian"}, "Green Siberian");
    const auto run = [&](double rate, int block, double hz, float peak, float tone, float sustain = 2.0f / 7.0f) {
        preset::apply(recipe, chain);
        chain.moduleAt(0).findParameter("tone")->setValue(tone);
        chain.moduleAt(0).findParameter("sustain")->setValue(sustain);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate / 2));
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = peak * static_cast<float>(std::sin(6.283185307179586 * hz * n / rate));
        return offline::processFile(input, chain, block).channels.front();
    };
    const auto rms = [](const std::vector<float>& samples) {
        double energy = 0.0;
        for (std::size_t n = samples.size() / 2; n < samples.size(); ++n)
            energy += static_cast<double>(samples[n]) * samples[n];
        return std::sqrt(2.0 * energy / samples.size());
    };
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto dark = rms(run(rate, 128, 880.0, 0.25f, 0.0f));
        const auto middle = rms(run(rate, 128, 880.0, 0.25f, 0.5f));
        const auto bright = rms(run(rate, 128, 880.0, 0.25f, 1.0f));
        check(middle < std::min(dark, bright) * 0.8, "mistura central cava o medio perto de 880 Hz");
        const auto bassDark = rms(run(rate, 128, 110.0, 0.0001f, 0.0f));
        const auto bassBright = rms(run(rate, 128, 110.0, 0.0001f, 1.0f));
        const auto trebleDark = rms(run(rate, 128, 4000.0, 0.0001f, 0.0f));
        const auto trebleBright = rms(run(rate, 128, 4000.0, 0.0001f, 1.0f));
        check(bassDark > bassBright * 4.0 && trebleBright > trebleDark * 3.0,
              "ha troca entre grave e agudo ao girar o Tone");
        const auto weak = rms(run(rate, 128, 220.0, 0.001f, 0.5f, 1.0f));
        const auto strong = run(rate, 128, 220.0, 0.25f, 0.5f, 1.0f);
        check(weak > 0.02 && rms(strong) < weak * 12.0,
              "Sustain alto comprime o ataque e conserva a cauda fraca");
        check(strong == run(rate, 64, 220.0, 0.25f, 0.5f, 1.0f),
              "estado do circuito independe do tamanho do bloco");
    }
}

void testBakersfieldFuzzCircuitAndPresetMigration()
{
    std::cout << "Bakersfield Fuzz: mistura dos dois coletores e migracao\n";
    const GearLibrary library;
    const std::string oldRecipe = "module HighPass 1\nmodule Gain 1\nmodule AsymmetricClipper 1\nparam drive 8\n"
                                  "param bias 0.3\nmodule GraphicEQ 1\nmodule Gain 1\nparam gain 0.5\n";
    const auto migrated = preset::deserialize("preset antigo\nitem stomp.bakersfield-fuzz 5\nitem - 1\n"
                                             + oldRecipe + "module Gain 0\n");
    check(migrated.chainItems[0].moduleCount == 1 && migrated.modules.size() == 2
          && migrated.modules[0].type == "BakersfieldFuzz" && migrated.modules[0].bypassed
          && migrated.modules[1].type == "Gain", "preserva o bypass e o modulo ao lado do Bakersfield");
    const auto legacyRig = preset::deserialize("preset antigo\nrig stomp stomp.bakersfield-fuzz\n"
                                               + oldRecipe + "module Limiter 0\n");
    check(library.matchesRig(legacyRig, legacyRig.rig), "migra o Bakersfield em rigs antigos");

    ModuleChain chain;
    preset::apply(migrated, chain);
    checkClose(chain.moduleAt(0).findParameter("depth")->value(), 7.0f / 29.0f, "Depth mantem a posicao relativa");
    checkClose(chain.moduleAt(0).findParameter("volume")->value(), 0.75f, "Volume antigo de fabrica vira a nova referencia");
    const auto recipe = library.buildSignalChain({"stomp.bakersfield-fuzz"}, "Bakersfield Fuzz");
    const auto run = [&](double rate, int block, double hz, float peak, float depth) {
        preset::apply(recipe, chain);
        chain.moduleAt(0).findParameter("depth")->setValue(depth);
        chain.moduleAt(0).findParameter("voice")->setValue(1.0f);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate / 2));
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = peak * static_cast<float>(std::sin(6.283185307179586 * hz * n / rate));
        return offline::processFile(input, chain, block).channels.front();
    };
    const auto harmonic = [](const std::vector<float>& samples, double rate, double hz) {
        double real = 0.0, imaginary = 0.0;
        for (std::size_t n = samples.size() / 2; n < samples.size(); ++n)
        {
            const double phase = 6.283185307179586 * hz * n / rate;
            real += samples[n] * std::cos(phase);
            imaginary += samples[n] * std::sin(phase);
        }
        return std::hypot(real, imaginary) * 4.0 / samples.size();
    };
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto mixed = run(rate, 128, 330.0, 0.25f, 0.55f);
        const auto first = run(rate, 128, 330.0, 0.25f, 0.0f);
        const auto second = run(rate, 128, 330.0, 0.25f, 1.0f);
        check(harmonic(mixed, rate, 330.0) < 0.6 * std::min(harmonic(first, rate, 330.0), harmonic(second, rate, 330.0)),
              "Depth intermediario cancela parte da fundamental de 330 Hz");
        check(mixed == run(rate, 64, 330.0, 0.25f, 0.55f), "mistura independe do tamanho do bloco");
        const auto weakFirst = run(rate, 128, 1600.0, 0.01f, 0.0f);
        const auto weakSecond = run(rate, 128, 1600.0, 0.01f, 1.0f);
        const double thirdFirst = harmonic(weakFirst, rate, 4800.0) / harmonic(weakFirst, rate, 1600.0);
        const double thirdSecond = harmonic(weakSecond, rate, 4800.0) / harmonic(weakSecond, rate, 1600.0);
        check(thirdSecond > 2.0 * thirdFirst, "o segundo coletor acentua o terceiro harmonico em sinal fraco");
    }
}

void testOrangeSqueezeCircuitAndPresetMigration()
{
    std::cout << "Orange Squeeze: nivelamento, ataque, recuperacao e migracao\n";
    const GearLibrary library;
    const auto legacyModules = [](float sensitivity, float output, int bypass) {
        const std::string flag = std::to_string(bypass);
        return "module Gain " + flag + "\nparam gain " + std::to_string(sensitivity) + "\nmodule Compressor " + flag
            + "\nparam threshold -24\nparam ratio 8\nparam attack 0.004\nparam release 0.3\nmodule Gain " + flag
            + "\nparam gain " + std::to_string(output) + "\n";
    };
    const auto migrated = preset::deserialize("preset antigo\nitem stomp.orange-squeeze 3\nitem stomp.iron-clamp 3\n"
                                             "item stomp.orange-squeeze 3\nitem stomp.orange-squeeze 3\n"
                                             + legacyModules(2.0f, 3.0f, 1) + legacyModules(2.0f, 3.0f, 0)
                                             + legacyModules(6.0f, 8.0f, 0) + legacyModules(1.0f, 0.0f, 0));
    check(migrated.modules.size() == 4 && migrated.chainItems[0].moduleCount == 1
          && migrated.chainItems[1].moduleCount == 1 && migrated.modules[0].type == "OrangeSqueeze"
          && migrated.modules[0].bypassed && migrated.modules[1].type == "IronClamp"
          && migrated.modules[2].type == "OrangeSqueeze" && migrated.modules[3].type == "OrangeSqueeze",
          "cada compressor antigo vira o seu modelo e o bypass e preservado");
    ModuleChain chain;
    preset::apply(migrated, chain);
    checkClose(chain.moduleAt(0).findParameter("sensitivity")->value(), 0.5f, "Sensitivity padrao antigo vai ao centro");
    checkClose(chain.moduleAt(0).findParameter("output")->value(), OrangeSqueeze::kDefaultOutput,
               "Output padrao antigo vira o novo padrao");
    checkClose(chain.moduleAt(2).findParameter("sensitivity")->value(), 1.0f, "Sensitivity maxima continua maxima");
    checkClose(chain.moduleAt(2).findParameter("output")->value(), 1.0f, "Output acima da faixa vai ao maximo");
    checkClose(chain.moduleAt(3).findParameter("sensitivity")->value(), 0.0f, "Sensitivity minima continua minima");
    checkClose(chain.moduleAt(3).findParameter("output")->value(), 0.0f, "Output zero continua mudo");

    const auto legacyRig = preset::deserialize("preset antigo\nrig stomp stomp.orange-squeeze\nrig stomp stomp.iron-clamp\n"
                                               + legacyModules(2.0f, 3.0f, 0) + legacyModules(2.0f, 3.0f, 0)
                                               + "module Limiter 0\n");
    check(library.matchesRig(legacyRig, legacyRig.rig) && legacyRig.modules[0].type == "OrangeSqueeze"
          && legacyRig.modules[1].type == "IronClamp", "migra o Orange Squeeze e o Iron Clamp em rigs antigos");

    const auto recipe = library.buildSignalChain({"stomp.orange-squeeze"}, "Orange Squeeze");
    // Seno de 220 Hz em trechos de pico fixo.
    const auto render = [&](double rate, int block, float sensitivity,
                            const std::vector<std::pair<double, double>>& parts) {
        preset::apply(recipe, chain);
        chain.moduleAt(0).findParameter("sensitivity")->setValue(sensitivity);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back();
        for (const auto& [peak, seconds] : parts)
        {
            const std::size_t start = signal.size();
            for (std::size_t n = 0; n < static_cast<std::size_t>(seconds * rate); ++n)
                signal.push_back(static_cast<float>(peak * std::sin(6.283185307179586 * 220.0
                                                                    * static_cast<double>(start + n) / rate)));
        }
        return offline::processFile(input, chain, block).channels.front();
    };
    // Pico equivalente, em dBFS, de uma janela de um período.
    const auto levelAt = [](const std::vector<float>& samples, double rate, double seconds) {
        const auto start = static_cast<std::size_t>(seconds * rate);
        const auto period = static_cast<std::size_t>(std::round(rate / 220.0));
        double energy = 0.0;
        for (std::size_t n = start; n < start + period; ++n) energy += static_cast<double>(samples[n]) * samples[n];
        return 20.0 * std::log10(std::sqrt(2.0 * energy / static_cast<double>(period)));
    };
    const std::vector<std::pair<double, double>> steps{{0.0316, 1.0}, {0.316, 1.0}, {0.0316, 2.0}};
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto middle = render(rate, 128, 0.5f, steps);
        check(middle == render(rate, 64, 0.5f, steps), "resposta independe do tamanho do bloco");
        const double loud = levelAt(middle, rate, 1.98);
        const double quiet = levelAt(middle, rate, 3.98);
        check(loud - quiet < 8.0, "20 dB de diferenca na entrada viram menos de 8 dB no centro");
        check(levelAt(middle, rate, 1.002) > loud + 3.0, "o ataque deixa passar o inicio da palhetada");
        check(levelAt(middle, rate, 1.2) < loud + 1.0, "o ganho assenta em menos de 200 ms");
        check(levelAt(middle, rate, 2.3) < quiet - 3.0, "a recuperacao leva mais de 300 ms");
        check(std::abs(levelAt(middle, rate, 3.9) - quiet) < 1.5, "e termina em menos de 1,9 s");
        const auto maximum = render(rate, 128, 1.0f, steps);
        const auto minimum = render(rate, 128, 0.0f, steps);
        const double spreadMax = levelAt(maximum, rate, 1.98) - levelAt(maximum, rate, 3.98);
        const double spreadMin = levelAt(minimum, rate, 1.98) - levelAt(minimum, rate, 3.98);
        check(spreadMax < 1.5, "Sensitivity maxima deixa as duas palhetadas quase no mesmo nivel");
        check(spreadMin > loud - quiet + 3.0, "Sensitivity minima comprime menos que o centro");

        // Abaixo do limiar, a pré-ênfase na entrada do OTA e a de-ênfase na
        // carga quase se cancelam entre graves e agudos.
        const auto tone = [&](double hz) {
            preset::apply(recipe, chain);
            chain.moduleAt(0).findParameter("sensitivity")->setValue(0.0f);
            WavFile input;
            input.sampleRate = rate;
            auto& signal = input.channels.emplace_back(static_cast<std::size_t>(rate));
            for (std::size_t n = 0; n < signal.size(); ++n)
                signal[n] = 0.002f * static_cast<float>(std::sin(6.283185307179586 * hz * static_cast<double>(n) / rate));
            const auto out = offline::processFile(input, chain, 128).channels.front();
            double energy = 0.0;
            for (std::size_t n = out.size() / 2; n < out.size(); ++n) energy += static_cast<double>(out[n]) * out[n];
            return 10.0 * std::log10(energy);
        };
        check(std::abs(tone(110.0) - tone(1760.0)) < 3.0, "abaixo do limiar, 110 Hz e 1,76 kHz ficam a 3 dB");
    }

    // Ruído, rajadas e automação: saída finita, sem DC e dentro da excursão.
    preset::apply(recipe, chain);
    chain.prepare(48000.0, 128);
    std::uint32_t seed = 12345;
    double maxPeak = 0.0, sum = 0.0;
    std::size_t count = 0;
    bool finite = true;
    for (int block = 0; block < 3000; ++block)
    {
        chain.moduleAt(0).findParameter("sensitivity")->setValue(static_cast<float>((block % 300) / 299.0));
        chain.moduleAt(0).findParameter("output")->setValue(block % 500 < 250 ? 1.0f : 0.6f);
        const float gain = block % 200 < 20 ? 4.0f : 0.05f;
        std::vector<float> samples(128);
        for (float& sample : samples)
        {
            seed = seed * 1664525u + 1013904223u;
            sample = gain * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
        }
        chain.process(samples);
        for (float sample : samples)
        {
            finite = finite && std::isfinite(sample);
            maxPeak = std::max(maxPeak, std::abs(static_cast<double>(sample)));
            sum += sample;
            ++count;
        }
    }
    check(finite, "saida finita com ruido, rajadas e automacao");
    check(maxPeak < 2.2, "pico fica dentro da excursao do divisor de fase");
    check(std::abs(sum / static_cast<double>(count)) < 1e-3, "sem DC na saida");
}

void testIronClampDetectorBlendAndPresetMigration()
{
    std::cout << "Iron Clamp: detector com hold, Blend sem salto de nivel e migracao\n";
    const GearLibrary library;
    const auto legacyModules = [](float sensitivity, float mix, float output, int bypass) {
        const std::string flag = std::to_string(bypass);
        return "module Gain " + flag + "\nparam gain " + std::to_string(sensitivity) + "\nmodule Compressor " + flag
            + "\nparam threshold -30\nparam ratio 12\nparam attack 0.001\nparam release 0.08\nparam mix "
            + std::to_string(mix) + "\nmodule Gain " + flag + "\nparam gain " + std::to_string(output) + "\n";
    };
    const auto migrated = preset::deserialize("preset antigo\nitem stomp.iron-clamp 3\nitem - 1\nitem stomp.iron-clamp 3\n"
                                             + legacyModules(2.0f, 0.9f, 3.0f, 1) + "module Gain 0\nparam gain 1\n"
                                             + legacyModules(6.0f, 1.0f, 0.0f, 0));
    check(migrated.modules.size() == 3 && migrated.chainItems[0].moduleCount == 1
          && migrated.modules[0].type == "IronClamp" && migrated.modules[0].bypassed
          && migrated.modules[1].type == "Gain" && migrated.modules[2].type == "IronClamp",
          "migra o Iron Clamp e preserva o bypass e o modulo vizinho");
    ModuleChain chain;
    preset::apply(migrated, chain);
    const auto parameter = [&](std::size_t index, const char* id) { return chain.moduleAt(index).findParameter(id)->value(); };
    check(std::abs(parameter(0, "sensitivity") - IronClamp::kDefaultSensitivity) < 0.002f
          && std::abs(parameter(0, "blend") - IronClamp::kDefaultBlend) < 0.002f
          && std::abs(parameter(0, "output") - IronClamp::kDefaultOutput) < 0.01f,
          "os ajustes de fabrica antigos viram os novos padroes");
    check(parameter(2, "blend") == 1.0f && parameter(2, "output") == 0.0f && parameter(2, "sensitivity") > 0.95f,
          "Blend 1, Output 0 e Sensitivity maxima continuam nos extremos");
    const auto legacyRig = preset::deserialize("preset antigo\nrig stomp stomp.iron-clamp\n"
                                               + legacyModules(2.0f, 0.9f, 3.0f, 0) + "module Limiter 0\n");
    check(library.matchesRig(legacyRig, legacyRig.rig) && legacyRig.modules[0].type == "IronClamp",
          "migra o Iron Clamp em rigs antigos");

    const auto recipe = library.buildSignalChain({"stomp.iron-clamp"}, "Iron Clamp");
    const auto render = [&](double rate, int block, float sensitivity, float blend, double hz,
                            const std::vector<std::pair<double, double>>& parts) {
        preset::apply(recipe, chain);
        chain.moduleAt(0).findParameter("sensitivity")->setValue(sensitivity);
        chain.moduleAt(0).findParameter("blend")->setValue(blend);
        WavFile input;
        input.sampleRate = rate;
        auto& signal = input.channels.emplace_back();
        for (const auto& [peak, seconds] : parts)
        {
            const std::size_t start = signal.size();
            for (std::size_t n = 0; n < static_cast<std::size_t>(seconds * rate); ++n)
                signal.push_back(static_cast<float>(peak * std::sin(6.283185307179586 * hz
                                                                    * static_cast<double>(start + n) / rate)));
        }
        return offline::processFile(input, chain, block).channels.front();
    };
    // Janela de Hann na segunda metade: sem ela, o vazamento da fundamental
    // em 55 e 82 Hz aparece nos bins dos harmônicos perto de -45 dBc.
    const auto harmonic = [](const std::vector<float>& samples, double rate, double hz) {
        double real = 0.0, imaginary = 0.0;
        const std::size_t start = samples.size() / 2;
        const double length = static_cast<double>(samples.size() - start);
        for (std::size_t n = start; n < samples.size(); ++n)
        {
            const double window = 1.0 - std::cos(6.283185307179586 * static_cast<double>(n - start) / length);
            const double phase = 6.283185307179586 * hz * static_cast<double>(n) / rate;
            real += window * samples[n] * std::cos(phase);
            imaginary += window * samples[n] * std::sin(phase);
        }
        return std::hypot(real, imaginary) * 2.0 / length;
    };
    const auto levelAt = [](const std::vector<float>& samples, double rate, double hz, double seconds) {
        const auto start = static_cast<std::size_t>(seconds * rate);
        const auto period = static_cast<std::size_t>(std::round(rate / hz));
        double energy = 0.0;
        for (std::size_t n = start; n < start + period; ++n) energy += static_cast<double>(samples[n]) * samples[n];
        return 20.0 * std::log10(std::sqrt(2.0 * energy / static_cast<double>(period)));
    };
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        // Numa palhetada de -12 dBFS, Blend e Sensitivity não mudam o nível.
        for (float blend : {0.0f, IronClamp::kDefaultBlend, 1.0f})
            for (float sensitivity : {0.0f, 0.5f, 1.0f})
            {
                const auto out = render(rate, 128, sensitivity, blend, 220.0, {{0.251, 1.0}});
                check(std::abs(20.0 * std::log10(harmonic(out, rate, 220.0) / 0.251)) < 1.0,
                      "palhetada de referencia sai a 1 dB da entrada com qualquer Blend e Sensitivity");
            }
        // O hold cobre um ciclo inteiro do grave: a redução não ondula.
        for (double hz : {55.0, 82.41})
        {
            const auto out = render(rate, 128, IronClamp::kWideSensitivity, 1.0f, hz, {{0.251, 1.0}});
            const double fundamental = harmonic(out, rate, hz);
            check(harmonic(out, rate, 2.0 * hz) < 1e-3 * fundamental && harmonic(out, rate, 3.0 * hz) < 1e-3 * fundamental,
                  "grave sustentado sai com harmonicos abaixo de -60 dBc");
        }
        const std::vector<std::pair<double, double>> steps{{0.0316, 0.5}, {0.251, 0.5}, {0.0316, 0.5}};
        const auto middle = render(rate, 128, IronClamp::kWideSensitivity, 1.0f, 220.0, steps);
        check(middle == render(rate, 64, IronClamp::kWideSensitivity, 1.0f, 220.0, steps), "resposta independe do tamanho do bloco");
        const double quiet = levelAt(middle, rate, 220.0, 1.45);
        const double loud = levelAt(middle, rate, 220.0, 0.95);
        check(loud - quiet < 3.0, "18 dB de diferenca na entrada viram menos de 3 dB com Blend 1");
        check(levelAt(middle, rate, 220.0, 1.03) < quiet - 3.0, "logo depois da nota forte o ganho ainda esta reduzido");
        check(std::abs(levelAt(middle, rate, 220.0, 1.15) - quiet) < 1.0, "e se recupera em menos de 150 ms");
    }

    // Sensitivity age em toda a faixa de tocar: quanto de 14 dB de diferença
    // entre duas notas (-10 e -24 dBFS) sobra na saída, com Blend 1.
    const auto spread = [&](float sensitivity) {
        const auto out = render(48000.0, 128, sensitivity, 1.0f, 220.0, {{0.316, 0.6}, {0.0631, 0.6}});
        return levelAt(out, 48000.0, 220.0, 0.55) - levelAt(out, 48000.0, 220.0, 1.15);
    };
    check(spread(0.0f) > 13.0, "Sensitivity em 0 quase nao comprime (" + std::to_string(spread(0.0f)) + " dB)");
    check(spread(0.25f) > 5.0 && spread(0.25f) < 11.0, "em 0,25 comprime em parte (" + std::to_string(spread(0.25f)) + " dB)");
    check(spread(0.5f) < 3.0, "no meio segura as duas (" + std::to_string(spread(0.5f)) + " dB)");
    for (float position : {0.0f, 0.3f, 0.7f})
        check(IronClamp::thresholdDb(position, true) > IronClamp::thresholdDb(position + 0.3f, true) + 1.0f, "o limiar desce em todo o curso");
    check(std::abs(IronClamp::thresholdDb(IronClamp::kWideSensitivity, true) - IronClamp::thresholdDb(IronClamp::kDefaultSensitivity)) < 0.01f, "o ajuste de fabrica e o mesmo nos dois cursos");

    // Automação e rajadas fortes: saída finita.
    preset::apply(recipe, chain);
    chain.prepare(48000.0, 128);
    bool finite = true;
    for (int block = 0; block < 2000; ++block)
    {
        chain.moduleAt(0).findParameter("sensitivity")->setValue(static_cast<float>((block % 200) / 199.0));
        chain.moduleAt(0).findParameter("blend")->setValue(static_cast<float>((block % 130) / 129.0));
        std::vector<float> samples(128);
        for (std::size_t n = 0; n < samples.size(); ++n)
            samples[n] = (block % 50 < 5 ? 2.0f : 0.01f) * static_cast<float>(std::sin(0.05 * static_cast<double>(n + 128 * block)));
        chain.process(samples);
        for (float sample : samples) finite = finite && std::isfinite(sample);
    }
    check(finite, "saida finita com rajadas e automacao");
}

void testStompReverbsHaveTheirOwnTails()
{
    std::cout << "Chapel Reverb e Spring Room: hall longo, chirp de mola e migracao\n";
    const GearLibrary library;
    const auto migrated = preset::deserialize(
        "preset antigo\nitem stomp.chapel-reverb 1\nitem stomp.spring-room 1\nitem rack.hall 1\n"
        "module Reverb 1\nparam decay 0.8\nparam damping 0.45\nparam mix 0.3\n"
        "module Reverb 0\nparam decay 0.45\nparam damping 0.72\nparam mix 0.22\n"
        "module Reverb 0\nparam decay 0.85\nparam damping 0.3\nparam mix 0.35\n");
    check(migrated.modules[0].type == "HallReverb" && migrated.modules[0].bypassed
          && migrated.modules[1].type == "SpringReverb" && migrated.modules[2].type == "Reverb"
          && migrated.modules[1].parameters[0].second == 0.45f,
          "pedais trocam de modulo com os mesmos valores e o rack fica no Reverb");

    // Passa-faixa RBJ (Q = 1,4) e RT60 pela reta de -5 a -25 dB de Schroeder.
    const auto band = [](const std::vector<float>& x, double rate, double hz) {
        const double w0 = 6.283185307179586 * hz / rate;
        const double alpha = std::sin(w0) / 2.8;
        const double a0 = 1.0 + alpha;
        const double b0 = alpha / a0, a1 = -2.0 * std::cos(w0) / a0, a2 = (1.0 - alpha) / a0;
        std::vector<double> y(x.size());
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            y[i] = b0 * x[i] - b0 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;
            x1 = x[i];
            y2 = y1;
            y1 = y[i];
        }
        return y;
    };
    const auto rt60 = [](const std::vector<double>& y, double rate) {
        std::vector<double> curve(y.size());
        double sum = 0.0;
        for (std::size_t i = y.size(); i-- > 0;) curve[i] = sum += y[i] * y[i];
        double t5 = -1.0;
        for (std::size_t i = 0; i < curve.size(); ++i)
        {
            const double level = 10.0 * std::log10(std::max(curve[i] / curve.front(), 1e-30));
            if (t5 < 0.0 && level <= -5.0) t5 = static_cast<double>(i) / rate;
            if (level <= -25.0) return 3.0 * (static_cast<double>(i) / rate - t5);
        }
        return 0.0;
    };
    const auto halfEnergy = [](const std::vector<double>& y) {
        double total = 0.0;
        for (double v : y) total += v * v;
        double sum = 0.0;
        for (std::size_t i = 0; i < y.size(); ++i)
            if ((sum += y[i] * y[i]) >= 0.5 * total) return i;
        return y.size();
    };
    const auto impulse = [&](const char* id, double rate, int blockSize, float decay) {
        ModuleChain chain;
        preset::apply(library.buildSignalChain({id}, id), chain);
        chain.moduleAt(0).findParameter("mix")->setValue(1.0f);
        if (decay >= 0.0f) chain.moduleAt(0).findParameter("decay")->setValue(decay);
        WavFile input;
        input.sampleRate = rate;
        auto& x = input.channels.emplace_back(static_cast<std::size_t>(5.0 * rate), 0.0f);
        x[0] = 1.0f;
        return offline::processFile(input, chain, blockSize).channels.front();
    };

    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        const std::string hz = " em " + std::to_string(static_cast<int>(rate)) + " Hz";
        const auto hall = impulse("stomp.chapel-reverb", rate, 128, -1.0f);
        const double mid = rt60(band(hall, rate, 1000.0), rate);
        const double treble = rt60(band(hall, rate, 4000.0), rate);
        check(std::abs(mid / HallReverb::rt60ForDecay(0.8f) - 1.0) < 0.15 && treble < 0.85 * mid,
              "hall com o RT60 do Decay e cauda mais escura nos agudos" + hz);

        const auto spring = impulse("stomp.spring-room", rate, 64, -1.0f);
        check(halfEnergy(band(spring, rate, 4000.0)) > halfEnergy(band(spring, rate, 500.0)) + rate * 0.003,
              "na mola os agudos chegam pelo menos 3 ms depois dos graves" + hz);

        bool finite = true;
        for (const char* id : {"stomp.chapel-reverb", "stomp.spring-room"})
            for (float v : impulse(id, rate, 128, 1.0f)) finite = finite && std::isfinite(v) && std::abs(v) < 4.0f;
        check(finite, "Decay maximo continua finito e limitado" + hz);
    }
}

void testAnalogEchoDarkensRepeatsAndGlides()
{
    std::cout << "Analog Echo: repeticoes escurecem, Time desliza e migracao\n";
    const GearLibrary library;
    const auto migrated = preset::deserialize("preset antigo\nitem stomp.analog-echo 1\nitem - 1\n"
                                             "module Delay 1\nparam time 0.9\nparam feedback 0.4\nparam mix 0.3\n"
                                             "module Delay 0\nparam time 0.5\n");
    check(migrated.modules[0].type == "AnalogEcho" && migrated.modules[0].bypassed
          && migrated.modules[0].parameters[0].second == 0.6f && migrated.modules[1].type == "Delay",
          "migra so o Analog Echo, preserva o bypass e limita o tempo");

    ModuleChain chain;
    preset::apply(library.buildSignalChain({"stomp.analog-echo"}, "Analog Echo"), chain);
    chain.moduleAt(0).findParameter("time")->setValue(0.1f);
    chain.moduleAt(0).findParameter("feedback")->setValue(0.6f);
    chain.moduleAt(0).findParameter("mix")->setValue(1.0f);
    WavFile input;
    input.sampleRate = 48000.0;
    auto& x = input.channels.emplace_back(48000, 0.0f);
    x[0] = 0.5f;
    const auto y = offline::processFile(input, chain, 128).channels.front();
    // Energia e energia de agudos (diferença entre amostras) de cada eco.
    std::vector<double> energy, bright;
    for (int k = 1; k <= 3; ++k)
    {
        const auto start = static_cast<std::size_t>(k * 4800 - 600);
        double e = 0.0, h = 0.0;
        for (std::size_t i = start; i < start + 1200; ++i)
        {
            e += static_cast<double>(y[i]) * y[i];
            const double d = static_cast<double>(y[i]) - y[i - 1];
            h += d * d;
        }
        energy.push_back(e);
        bright.push_back(h / e);
    }
    check(energy[0] > 0.0 && energy[1] < energy[0] && energy[2] < energy[1], "cada repeticao fica mais baixa");
    check(bright[1] < 0.9 * bright[0] && bright[2] < 0.9 * bright[1], "cada repeticao fica mais escura");

    // A voz do catálogo contra a resposta medida da referência: dB a mais que
    // a entrada na primeira repetição, e a mais que a anterior na segunda, com
    // Feedback em 0,38.
    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        chain.moduleAt(0).findParameter("feedback")->setValue(0.38f);
        WavFile click;
        click.sampleRate = rate;
        auto& c = click.channels.emplace_back(static_cast<std::size_t>(rate * 0.29), 0.0f);
        c[0] = 0.05f;
        const auto out = offline::processFile(click, chain, 128).channels.front();
        const auto gain = [&](int repeat, double hz) {
            const auto start = static_cast<std::size_t>(rate * (0.1 * repeat - 0.02));
            double re = 0.0, im = 0.0;
            for (std::size_t i = start; i < start + static_cast<std::size_t>(rate * 0.09); ++i)
            {
                const double w = 6.283185307179586 * hz * static_cast<double>(i) / rate;
                re += out[i] * std::cos(w);
                im += out[i] * std::sin(w);
            }
            return 20.0 * std::log10(std::hypot(re, im) / 0.05);
        };
        const double hz[] = {125.0, 500.0, 1000.0, 2500.0, 5000.0};
        const double first[] = {0.0, -0.3, -1.3, -5.5, -12.6}, loss[] = {-7.0, -7.2, -8.3, -13.6, -23.5};
        double gap = 0.0;
        for (int i = 0; i < 5; ++i)
            gap = std::max({gap, std::fabs(gain(1, hz[i]) - first[i]), std::fabs(gain(2, hz[i]) - gain(1, hz[i]) - loss[i])});
        std::cout << "  " << rate << " Hz: ate " << gap << " dB da referencia\n";
        check(gap < 0.5, "as duas primeiras repeticoes seguem a referencia");
    }

    // Feedback no máximo faz o eco crescer sozinho, mas ele para na saturação.
    chain.moduleAt(0).findParameter("feedback")->setValue(0.95f);
    WavFile drone;
    drone.sampleRate = 48000.0;
    auto& d = drone.channels.emplace_back(48000 * 12, 0.0f);
    for (std::size_t i = 0; i < 4800; ++i) d[i] = 0.5f * static_cast<float>(std::sin(0.05 * static_cast<double>(i)));
    const auto grown = offline::processFile(drone, chain, 128).channels.front();
    float loudest = 0.0f;
    for (float v : grown) loudest = std::max(loudest, std::isfinite(v) ? std::fabs(v) : 1e9f);
    check(loudest < 2.0f, "Feedback no maximo fica limitado");

    // Mudar o Time com a cauda soando não cria degrau: a maior diferença
    // entre amostras vizinhas fica perto da que o tom já tem.
    preset::apply(library.buildSignalChain({"stomp.analog-echo"}, "Analog Echo"), chain);
    chain.prepare(48000.0, 128);
    double worst = 0.0, previous = 0.0;
    for (int block = 0; block < 750; ++block)
    {
        if (block == 300) chain.moduleAt(0).findParameter("time")->setValue(0.12f);
        std::vector<float> samples(128);
        for (std::size_t i = 0; i < samples.size(); ++i)
        {
            const double t = static_cast<double>(block * 128 + static_cast<int>(i)) / 48000.0;
            samples[i] = t < 0.5 ? static_cast<float>(0.3 * std::sin(6.283185307179586 * 220.0 * t)) : 0.0f;
        }
        chain.process(samples);
        for (float sample : samples)
        {
            if (block >= 200) worst = std::max(worst, std::abs(sample - previous));
            previous = sample;
        }
    }
    check(worst < 0.02, "Time girado durante a cauda desliza sem estalo");
}

// O tone stack é passivo e perde volume; a receita avulsa repõe com um
// estágio de ganho, como os amplis. Com os knobs no meio, tons de 250 Hz,
// 1 kHz e 3 kHz saem a até 4 dB do nível de entrada.
void testStandaloneToneStackKeepsTheLevel()
{
    std::cout << "tone stack avulso nao derruba o volume\n";

    GearLibrary library;
    for (const double frequency : {250.0, 1000.0, 3000.0})
    {
        const double levelDb = recipeGainDb(library, "eq.tone-stack", frequency, 0.5f);
        check(std::fabs(levelDb) < 4.0, "nivel em " + std::to_string(static_cast<int>(frequency))
                                            + " Hz a ate 4 dB da entrada");
    }
}

// O compressor de pedal nos valores do catálogo: uma palhetada forte
// (-12 dBFS) sai perto do mesmo nível — o Output padrão repõe o que o
// compressor tira —, e uma nota fraca (-30 dBFS) sobe bem mais que ela. A distância
// entre as duas, 18 dB na entrada, encolhe: é o sustain do pedal.
void testCompressorPedalKeepsTheLevelAndSqueezes()
{
    std::cout << "compressor de pedal mantem o volume e espreme a dinamica\n";

    GearLibrary library;
    const double loudGainDb = recipeGainDb(library, "stomp.orange-squeeze", 440.0, 0.25f);
    const double softGainDb = recipeGainDb(library, "stomp.orange-squeeze", 440.0, 0.0316f);

    check(std::fabs(loudGainDb) < 3.0, "palhetada forte sai a ate 3 dB da entrada");
    check(softGainDb - loudGainDb > 9.0, "nota fraca sobe pelo menos 9 dB a mais que a forte");
}

// O compressor de metal num Mi grave (82 Hz), a nota dos chugs: palhetada
// forte (-12 dBFS) sai perto do nível de entrada, e uma nota fraca
// (-30 dBFS) sobe bem mais — mesmo com o Blend devolvendo parte do seco.
// Em Blend 1.0 (só comprimido) a distância entre as duas encolhe ainda mais.
void testMetalCompressorEvensTheChugs()
{
    std::cout << "compressor de metal nivela os chugs no Mi grave\n";

    GearLibrary library;
    const double loudGainDb = recipeGainDb(library, "stomp.iron-clamp", 82.4, 0.25f);
    const double softGainDb = recipeGainDb(library, "stomp.iron-clamp", 82.4, 0.0316f);

    std::cout << "    forte " << loudGainDb << " dB, fraca " << softGainDb << " dB\n";
    check(std::fabs(loudGainDb) < 3.0, "palhetada forte sai a ate 3 dB da entrada");
    check(softGainDb - loudGainDb > 9.0, "nota fraca sobe pelo menos 9 dB a mais que a forte");
}

// O Orange Turbo sobe perto de 900 Hz, então o volume de uma nota só não
// representa o ganho do pedal com os controles padrão.
void testOrangeTurboKeepsTheLevel()
{
    std::cout << "Orange Turbo mantem o volume medio\n";
    const GearLibrary library;
    double sumDb = 0.0;
    for (double frequency : {110.0, 330.0, 880.0})
    {
        const double gainDb = recipeGainDb(library, "stomp.orange-turbo", frequency, 0.25f);
        std::cout << "    " << frequency << " Hz: " << gainDb << " dB\n";
        sumDb += gainDb;
    }
    check(std::fabs(sumDb / 3.0) < 3.0, "media a ate 3 dB da entrada");
}

void testFuzzControlsKeepWeakNotesAndHeadroom()
{
    std::cout << "fuzzes deixam passar notas fracas e conservam margem na saida\n";
    constexpr double rate = 48000.0;
    constexpr double twoPi = 6.283185307179586;
    const GearLibrary library;
    const auto signal = [&](const char* id, float amplitude, const std::vector<double>& frequencies, float voice) {
        const auto& model = *library.find(id);
        ModuleChain chain;
        preset::apply(library.buildSignalChain({id}, "Fuzz"), chain);
        for (const GearControl& knob : model.controls)
        {
            const float value = knob.label == "Fuzz" ? knob.minValue : knob.maxValue;
            chain.moduleAt(knob.moduleOffset).findParameter(knob.parameterId)->setValue(value);
        }
        if (voice > chain.moduleAt(0).findParameter("voice")->maxValue()) voice = 1.0f;
        chain.moduleAt(0).findParameter("voice")->setValue(voice);

        WavFile input;
        input.sampleRate = rate;
        auto& samples = input.channels.emplace_back();
        for (const double hz : frequencies)
            for (int n = 0; n < 12000; ++n)
                samples.push_back(amplitude * static_cast<float>(std::sin(twoPi * hz * n / rate)));
        return offline::processFile(input, chain, 128);
    };

    for (const char* id : {"stomp.round-fuzz", "stomp.bakersfield-fuzz"})
    {
        const auto output = signal(id, 0.01f, {330.0}, 0.0f);
        const auto& samples = output.channels.front();
        double energy = 0.0;
        for (std::size_t n = samples.size() / 2; n < samples.size(); ++n)
            energy += static_cast<double>(samples[n]) * samples[n];
        const double rms = std::sqrt(energy / static_cast<double>(samples.size() / 2));
        check(rms > 0.005, std::string(id) + ": nota fraca preservada no extremo de Bias ou Depth");
    }

    for (const char* id : {"stomp.green-siberian", "stomp.bakersfield-fuzz"})
    {
        // A voz nova passa da escala no Volume maximo, como os drives: quem limita e o
        // amp ou o fim da cadeia. O teto e a excursao que a bateria de 9 V permite.
        for (const auto& [voice, ceiling] : {std::pair{0.0f, 1.0f}, std::pair{1.0f, 4.5f}, std::pair{2.0f, 4.5f}})
        {
            const auto output = signal(id, 0.9f, {82.0, 330.0, 880.0, 1600.0, 3200.0, 6400.0}, voice);
            const auto& samples = output.channels.front();
            check(std::all_of(samples.begin(), samples.end(), [&](float x) { return std::abs(x) < ceiling; }),
                  std::string(id) + ": Volume maximo dentro da escala com sinal forte, sem limiter");
        }
    }
}

void testScanFindsCabinetsAndMicrophones()
{
    std::cout << "scan encontra cabinets (pastas) e microfones (.wav)\n";

    const std::filesystem::path root = tempDir();
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "4x12 Brit");
    std::filesystem::create_directories(root / "1x12 Open");

    writeIr(root / "4x12 Brit" / "SM57 On-Axis.wav");
    writeIr(root / "4x12 Brit" / "Ribbon.WAV");
    writeIr(root / "1x12 Open" / "Condenser.wav");
    {
        WavFile notAnIr;
        notAnIr.sampleRate = 48000.0;
        notAnIr.channels = {{0.0f}};
        wav::write((root / "leia-me.wav").string(), notAnIr);
    }

    GearLibrary library;
    const std::size_t found = library.scanImpulseResponses(root.string());

    check(found == 3, "3 IRs encontradas (o .wav solto na raiz nao conta)");

    const GearModel* sm57 = library.find("cab.4x12-brit.sm57-on-axis");
    check(sm57 != nullptr, "id montado a partir de pasta + arquivo");
    if (sm57 != nullptr)
    {
        check(sm57->name == "4x12 Brit", "nome do cabinet = nome da pasta");
        check(sm57->microphone == "SM57 On-Axis", "microfone = nome do arquivo");
        check(sm57->modules.front().type == "Cabinet", "vira um modulo Cabinet");
        check(sm57->controls.size() == 4 && sm57->controls[0].parameterId == "mix"
              && sm57->controls[1].parameterId == "blend" && sm57->controls[3].choices.size() == 2,
              "painel com o mix e o mic B");
    }

    Rig rig;
    rig.amp = "amp.tweed-59";
    rig.cabinet = "cab.1x12-open.condenser";
    ModuleChain chain;
    preset::apply(library.buildPreset(rig, "Com cab"), chain);
    check(chain.moduleAt(chain.size() - 2).name() == std::string("Cabinet"),
          "a IR carrega de verdade ao aplicar");

    check(library.scanImpulseResponses(root.string()) == 3, "re-scan nao duplica");
    check(library.modelsIn(GearCategory::Cabinet).size() == 3, "continua com 3 cabinets");

    std::filesystem::remove_all(root);
}

bool sameRig(const Rig& a, const Rig& b)
{
    return a.stomps == b.stomps && a.amp == b.amp && a.cabinet == b.cabinet && a.rack == b.rack;
}

void testInferRigRecoversTheRigOfASavedChain()
{
    std::cout << "inferRig reconhece o rig de uma cadeia salva, mesmo com knobs mexidos\n";

    const std::filesystem::path root = tempDir();
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "4x12 Brit");
    writeIr(root / "4x12 Brit" / "SM57.wav");

    GearLibrary library;
    library.scanImpulseResponses(root.string());

    Rig original;
    original.stomps = {"stomp.orange-squeeze", "stomp.yellow-drive"};
    original.amp = "amp.brit-plexi";
    original.cabinet = "cab.4x12-brit.sm57";
    original.rack = {"rack.room"};

    // Como a janela salvaria depois de girar knobs: mesma estrutura,
    // valores e bypass diferentes da receita.
    Preset saved = library.buildPreset(original, "Interstate");
    for (Preset::ModuleState& state : saved.modules)
    {
        for (auto& [id, value] : state.parameters)
            value *= 0.9f;
    }
    saved.modules.back().bypassed = true;

    Rig inferred;
    check(library.inferRig(saved, inferred), "deduz um rig");
    check(sameRig(inferred, original), "o mesmo rig que montou a cadeia");
    check(library.matchesRig(saved, inferred), "e a estrutura bate com ele");

    std::filesystem::remove_all(root);
}

void testInferRigPicksTheClosestOfTwoLookalikes()
{
    std::cout << "inferRig desempata receitas de mesma estrutura pelos valores\n";

    GearLibrary library;

    // Room e Hall são os dois um Reverb só — a estrutura não separa os
    // dois, os valores sim.
    for (const char* rackId : {"rack.room", "rack.hall"})
    {
        Rig original;
        original.amp = "amp.american-clean";
        original.rack = {rackId};

        Rig inferred;
        check(library.inferRig(library.buildPreset(original, "x"), inferred), "deduz um rig");
        check(inferred.rack.size() == 1 && inferred.rack[0] == rackId,
              std::string("reconhece ") + rackId);
    }
}

void testInferRigRejectsAChainThatIsNotARig()
{
    std::cout << "inferRig recusa cadeia que nao veio de um rig\n";

    GearLibrary library;
    Rig rig;

    Preset noLimiter;
    noLimiter.modules.push_back({"Delay", false, {}, ""});
    check(!library.inferRig(noLimiter, rig), "sem o Limiter no fim");

    Preset onlyLimiter;
    onlyLimiter.modules.push_back({"Limiter", false, {}, ""});
    check(!library.inferRig(onlyLimiter, rig), "so o Limiter nao e um rig");

    Rig stomp;
    stomp.stomps = {"stomp.gate"};
    check(!library.matchesRig(onlyLimiter, stomp), "estrutura diferente nao bate");

    Rig unknown;
    unknown.amp = "amp.nao-existe";
    check(!library.matchesRig(library.buildPreset(Rig{}, "x"), unknown), "id desconhecido nao bate");
}

void testScanOfMissingDirectoryFindsNothing()
{
    std::cout << "scan de pasta inexistente nao e erro\n";

    GearLibrary library;
    check(library.scanImpulseResponses((tempDir() / "nao-existe").string()) == 0,
          "nenhum cabinet");
}

void testOnlyBritAmpsHavePresence()
{
    std::cout << "so os Brit tem o knob de Presence\n";

    GearLibrary library;
    for (const GearModel* amp : library.modelsIn(GearCategory::Amp))
    {
        bool hasPresence = false;
        for (const GearControl& control : amp->controls)
            hasPresence = hasPresence || control.parameterId == "presence";

        const bool isBrit = amp->id.rfind("amp.brit-", 0) == 0;
        check(hasPresence == isBrit, amp->id + (isBrit ? " tem Presence" : " nao tem Presence"));
    }
}
int main()
{
    std::cout << "\n=== testes da GearLibrary ===\n\n";

    testBuiltInCatalogHasEveryCategoryButCabinet();
    testIdsAreUnique();
    testEveryRecipeParameterExistsAndFitsItsRange();
    testEveryControlPointsToARealParameter();
    testRigOrderIsStompAmpCabinetRackLimiter();
    testAmpTonePresetMigration();
    testBlackfacePresetMigration();
    testAmpFeelMigration();
    testBritPreampMigration();
    testBritSilverMigration();
    testRigModelsMatchBuildPreset();
    testEmptyRigIsJustTheLimiter();
    testUnknownOrMisplacedGearThrows();
    testSignalChainKeepsAnyOrderAndDuplicates();
    testEmptySignalChainAndUnknownId();
    testTapeFinishRoundsPeaksAndDarkensTheTop();
    testGreenScreamerSymmetricSuppressesTheSecondHarmonic();
    testGreenScreamer808RetainsBassAndFavorsMids();
    testGreenScreamerVariantsMigrateToOneModel();
    testGreenScreamer808ActiveToneMatchesCircuit();
    testBlackRodentFilterFollowsRatCircuit();
    testBlackRodentDriveFollowsFeedbackNetwork();
    testPedalVoicingIsOptInForSavedPresets();
    testFuzzSustainVoices();
    testBakersfieldStarvedVoice();
    testOrangeTurboGradualTravel();
    testOrangeTurboModesAndPresetMigration();
    testYellowDriveCircuitAndPresetMigration();
    testCleanBoostHeadroomAndPresetMigration();
    testRoundFuzzCircuitAndPresetMigration();
    testGreenSiberianCircuitAndPresetMigration();
    testBakersfieldFuzzCircuitAndPresetMigration();
    testOrangeSqueezeCircuitAndPresetMigration();
    testIronClampDetectorBlendAndPresetMigration();
    testAnalogEchoDarkensRepeatsAndGlides();
    testStompReverbsHaveTheirOwnTails();
    testStandaloneToneStackKeepsTheLevel();
    testCompressorPedalKeepsTheLevelAndSqueezes();
    testMetalCompressorEvensTheChugs();
    testOrangeTurboKeepsTheLevel();
    testFuzzControlsKeepWeakNotesAndHeadroom();
    testScanFindsCabinetsAndMicrophones();
    testScanOfMissingDirectoryFindsNothing();
    testInferRigRecoversTheRigOfASavedChain();
    testInferRigPicksTheClosestOfTwoLookalikes();
    testInferRigRejectsAChainThatIsNotARig();
    testOnlyBritAmpsHavePresence();

    return reportResults();
}
