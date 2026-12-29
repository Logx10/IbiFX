// A ponte entre o rig da interface e o .ibifxpreset do desktop: um preset
// aberto na web toca os mesmos módulos, e o que a web grava o desktop abre.
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "ModuleChain.h"
#include "PresetBridge.h"
#include "RigAssembly.h"
#include "RigBindings.h"
#include "Serialization.h"
#include "test_helpers.h"

namespace
{
using Json = presetbridge::Json;

std::string read(const std::string& relative)
{
    std::ifstream in(std::string(IBIFX_SOURCE_DIR) + "/" + relative);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

// Como a ponte nativa: os gabinetes de fábrica apontam para irs/Factory.
Json nativeFiles(Json rig)
{
    for (auto& item : rig.at("items"))
        if (item.at("gearId") == "cab.factory.brit-4x12")
            item["filePath"] = std::string(IBIFX_SOURCE_DIR) + "/irs/Factory/Brit 4x12.wav";
    return rig;
}

// Mesmos tipos, bypass e parâmetros, módulo a módulo.
bool sameModules(const Preset& a, const Preset& b)
{
    if (a.modules.size() != b.modules.size()) return false;
    for (std::size_t i = 0; i < a.modules.size(); ++i)
    {
        const auto& x = a.modules[i];
        const auto& y = b.modules[i];
        if (x.type != y.type || x.bypassed != y.bypassed || x.parameters.size() != y.parameters.size()) return false;
        for (std::size_t p = 0; p < x.parameters.size(); ++p)
            if (x.parameters[p] != y.parameters[p]) return false;
    }
    return true;
}

Preset played(const std::string& text)
{
    ModuleChain chain;
    std::vector<std::string> missing;
    preset::apply(preset::deserialize(text), chain, &missing);
    return preset::capture("", chain);
}

std::string error(auto convert)
{
    try { convert(); }
    catch (const std::exception& failure) { return failure.what(); }
    return {};
}

void testFactoryPresetRoundTrip()
{
    std::cout << "preset de fabrica com cenas vai e volta pela web\n";
    const auto text = read("presets/factory/08-quatro-cenas.ibifxpreset");
    const auto rig = presetbridge::toRig(text);
    check(rig.at("name") == "Quatro Cenas" && rig.at("format") == 4, "nome e formato de origem");
    std::vector<std::string> ids;
    for (const auto& item : rig.at("items")) ids.push_back(item.at("gearId"));
    check(ids == std::vector<std::string>{"stomp.green-screamer", "amp.american-clean", "cab.factory.brit-4x12",
                                          "rack.digital-delay", "rack.hall", "rack.output-limiter"},
          "itens do catalogo na ordem do arquivo");
    check(rig.at("items")[0].at("bypassed") == true && rig.at("items")[3].at("bypassed") == true,
          "bypass por equipamento");
    check(rig.at("scenes").size() == 4 && rig.at("scenes")[2].at("name") == "High Gain", "quatro cenas");
    check(rig.at("files").empty(), "gabinete de fabrica nao pede arquivo");
    checkClose(rig.at("outputDb").get<float>(), -3.0f, "saida do preset");

    const auto saved = presetbridge::toPreset(rig);
    check(saved.find("format 5\n") != std::string::npos, "grava no formato atual");
    check(saved.find("ir irs/Factory/Brit 4x12.wav") != std::string::npos, "gabinete de fabrica aponta para irs/Factory");
    check(sameModules(played(text), played(saved)), "o preset gravado toca os mesmos modulos e valores");
    const auto again = preset::deserialize(saved);
    const auto original = preset::deserialize(text);
    bool scenes = true;
    for (std::size_t i = 0; i < 4; ++i)
        scenes = scenes && again.scenes[i] && again.scenes[i]->name == original.scenes[i]->name
            && again.scenes[i]->midiProgram == original.scenes[i]->midiProgram
            && again.scenes[i]->slots.size() == original.scenes[i]->slots.size();
    check(scenes, "cenas preservadas");
    check(presetbridge::toPreset(presetbridge::toRig(saved)) == saved, "segunda volta e identica");
}

void testFactoryCabinetsRoundTrip()
{
    std::cout << "cada caixa de fabrica volta como ela mesma\n";
    for (const auto& cabinet : rigassembly::factoryCabinets())
    {
        const std::string name = cabinet.id;
        check(std::ifstream(std::string(IBIFX_SOURCE_DIR) + "/" + cabinet.file).good(), name + ": o arquivo existe");
        const Json rig = {{"name", "Caixa"}, {"items", Json::array({
            {{"instanceId", "c"}, {"gearId", name}, {"values", Json::object()}, {"bypassed", false}}})}};
        const auto text = presetbridge::toPreset(rig);
        check(text.find("ir " + std::string(cabinet.file)) != std::string::npos, name + ": aponta para irs/Factory");
        const auto back = presetbridge::toRig(text);
        check(back.at("items")[0].at("gearId") == name && back.at("files").empty(), name + ": reabre sem pedir arquivo");
    }
}

void testLoopRoundTrip()
{
    std::cout << "loop de efeitos no preset\n";
    const Json rig = {{"name", "Loop"}, {"items", Json::array({
        {{"instanceId", "a"}, {"gearId", "amp.brit-800"}, {"values", {{"1:gain", 3.5}}}, {"bypassed", false},
         {"loop", Json::array({{{"instanceId", "d"}, {"gearId", "rack.digital-delay"}, {"values", Json::object()},
                                {"bypassed", true}}})}},
        {{"instanceId", "c"}, {"gearId", "visual.studio-2x12"}, {"values", Json::object()}, {"bypassed", false},
         {"fileName", "Minha IR.wav"}}})}};
    const auto text = presetbridge::toPreset(rig);
    check(text.find("item amp.brit-800 7 loop 1\nitem rack.digital-delay 1\n") != std::string::npos,
          "amp grava o loop");
    check(text.find("ir Minha IR.wav") != std::string::npos, "IR escolhida entra pelo nome");
    const auto back = presetbridge::toRig(text);
    const auto& amp = back.at("items")[0];
    check(amp.at("loop").size() == 1 && amp.at("loop")[0].at("gearId") == "rack.digital-delay"
          && amp.at("loop")[0].at("bypassed") == true, "loop volta com o efeito e o bypass");
    check(back.at("files").size() == 1 && back.at("files")[0].at("name") == "Minha IR.wav"
          && back.at("files")[0].at("instanceId") == back.at("items")[1].at("instanceId"), "a IR e pedida de volta");

    // O motor monta do JSON os mesmos módulos que o preset descreve.
    ModuleChain engine;
    Json withFile = back;
    withFile["items"][1]["filePath"] = std::string(IBIFX_SOURCE_DIR) + "/irs/Factory/Open 1x12.wav";
    RigBindings bindings(engine, withFile);
    const auto fromEngine = preset::capture("", engine);
    const auto items = played(text);
    Preset middle;
    middle.modules.assign(fromEngine.modules.begin() + 2, fromEngine.modules.end() - 2);
    check(sameModules(middle, items), "motor e preset tocam os mesmos modulos");
}

void testDesktopPresets()
{
    std::cout << "presets do desktop com capturas e rig antigo\n";
    // Preset salvo pelo desktop com captura NAM e IR da biblioteca do usuario.
    // Fica no teste: os presets pessoais de presets/ nao vao para o git.
    const auto major = presetbridge::toRig("preset Captura 200W + 4x12 421\n"
                                           "rig amp amp.nam-file.captura-200w\n"
                                           "rig cab cab.captura-4x12.mic-421\n"
                                           "item amp.nam-file.captura-200w 1\n"
                                           "item cab.captura-4x12.mic-421 1\n"
                                           "item - 1\n"
                                           "module NamModel 0\n"
                                           "model models/Captura 200W.nam\n"
                                           "param input 0\n"
                                           "param output -9\n"
                                           "module Cabinet 0\n"
                                           "ir irs/Captura 4x12/Mic 421.wav\n"
                                           "param mix 1\n"
                                           "module Limiter 0\n"
                                           "param threshold 0.899999976\n");
    check(major.at("items")[0].at("gearId") == "amp.nam" && major.at("items")[1].at("gearId") == "visual.v30-4x12"
          && major.at("items")[2].at("gearId") == "rack.output-limiter", "NAM, IR e Limiter avulso viram itens da web");
    check(major.at("files").size() == 2 && major.at("files")[0].at("kind") == "nam"
          && major.at("files")[0].at("name") == "Captura 200W.nam", "a web pede o NAM e a IR pelo nome");
    check(major.at("notes").size() == 2, "as trocas de arte sao avisadas");

    const auto legacy = presetbridge::toRig("preset Antigo\nrig amp amp.brit-800\n" + [] {
        const auto rig = presetbridge::toPreset({{"items", Json::array({{{"instanceId", "a"}, {"gearId", "amp.brit-800"}}})}});
        return rig.substr(rig.find("module "));
    }() + "module Limiter 0\n");
    check(legacy.at("items").size() == 2 && legacy.at("items")[0].at("gearId") == "amp.brit-800",
          "preset antigo usa o rotulo rig");

    check(error([] { presetbridge::toRig("preset A\nformat 2\nitem - 1\nmodule Delay 0\n"); }).find("avulso") != std::string::npos,
          "modulo avulso e recusado com explicacao");
    check(error([] { presetbridge::toRig("preset A\nformat 2\nitem stomp.inexistente 1\nmodule Delay 0\n"); })
          == "Equipamento fora do catálogo da web: stomp.inexistente", "equipamento desconhecido e recusado");
    check(error([] { presetbridge::toRig("preset A\nformat 2\nitem rack.digital-delay 1\nmodule Reverb 0\n"); })
          .find("receita") != std::string::npos, "receita diferente e recusada");
    check(error([] { presetbridge::toRig("preset A\nformat 2\nitem route.split 1\nmodule Split 0\n"); })
          == "Trecho paralelo sem Merge", "rota que o motor nao monta e recusada");
}

void testEngineScenes()
{
    std::cout << "cenas do preset chegam ao motor e voltam\n";
    const auto rig = presetbridge::toRig(read("presets/factory/08-quatro-cenas.ibifxpreset"));
    ModuleChain chain;
    RigBindings bindings(chain, nativeFiles(rig));
    check(bindings.sceneMask() == 0xF, "as quatro cenas carregadas");
    const auto exported = bindings.scenesJson();
    check(exported.size() == 4 && exported[1].at("name") == "Crunch" && exported[1].at("slots").size() == 12,
          "cenas exportadas com os slots dos itens");
    Json resaved = rig;
    resaved["scenes"] = exported;
    check(presetbridge::toPreset(resaved) == presetbridge::toPreset(rig), "cenas do motor gravam o mesmo preset");
    check(bindings.setScene(2), "troca de cena aceita");

    Json wrong = rig;
    wrong["scenes"][0]["slots"].erase(0);
    ModuleChain other;
    check(error([&] { RigBindings rejected(other, nativeFiles(wrong)); }) == "Cena não corresponde ao rig", "cena desalinhada recusada");
}
}

int main()
{
    std::cout << "\n=== ponte de presets ===\n\n";
    testFactoryPresetRoundTrip();
    testFactoryCabinetsRoundTrip();
    testLoopRoundTrip();
    testDesktopPresets();
    testEngineScenes();
    return reportResults();
}
