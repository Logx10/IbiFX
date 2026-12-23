#include "PresetBridge.h"

#include <algorithm>
#include <filesystem>
#include <stdexcept>

#include "ModuleChain.h"
#include "Oversampler.h"
#include "RigAssembly.h"
#include "Serialization.h"

namespace presetbridge
{
namespace
{
using namespace rigassembly;

// Os gabinetes de fábrica da web são os mesmos arquivos do desktop.
const char* factoryIr(const std::string& id)
{
    if (id == "cab.factory.brit-4x12") return "irs/Factory/Brit 4x12.wav";
    if (id == "cab.factory.open-1x12") return "irs/Factory/Open 1x12.wav";
    return nullptr;
}

// Gabinete do desktop que a web não desenha: aparece como um gabinete que
// pede a IR, e a nota avisa a troca de arte.
constexpr const char* kGenericCabinet = "visual.v30-4x12";

struct Layout
{
    std::string gearId;
    std::size_t first = 0, count = 0, loopItems = 0;
};

// Itens do preset na ordem do arquivo. Presets antigos, sem "item", usam o
// rótulo "rig"; um Limiter avulso no fim vira o Output Limiter do rack.
std::vector<Preset::ChainItemState> itemsOf(const Preset& preset)
{
    if (!preset.chainItems.empty()) return preset.chainItems;
    std::vector<Preset::ChainItemState> items;
    std::vector<std::string> ids = preset.rig.stomps;
    if (!preset.rig.amp.empty()) ids.push_back(preset.rig.amp);
    if (!preset.rig.cabinet.empty()) ids.push_back(preset.rig.cabinet);
    ids.insert(ids.end(), preset.rig.rack.begin(), preset.rig.rack.end());
    std::size_t covered = 0;
    for (const auto& id : ids)
    {
        const auto* model = findModel(id);
        const std::size_t count = model ? model->modules.size() : 1;
        items.push_back({id, count, 0});
        covered += count;
    }
    for (; covered < preset.modules.size(); ++covered) items.push_back({"", 1, 0});
    return items;
}

const GearModel& modelFor(Preset::ChainItemState& item, const Preset& preset, std::size_t first, Json& notes)
{
    if (item.gearId.empty())
    {
        if (item.moduleCount == 1 && first < preset.modules.size() && preset.modules[first].type == "Limiter")
        {
            item.gearId = "rack.output-limiter";
            return requireModel(item.gearId);
        }
        const auto type = first < preset.modules.size() ? preset.modules[first].type : std::string("?");
        throw std::runtime_error("O preset tem um módulo avulso que a web não monta: " + type
                                 + ". Abra-o no desktop e salve com equipamentos do catálogo.");
    }
    if (const auto* model = findModel(item.gearId)) return *model;
    // Gabinetes e capturas escaneados do disco no desktop viram os modelos
    // genéricos da web, que pedem o arquivo.
    const auto single = item.moduleCount == 1 && first < preset.modules.size() ? preset.modules[first].type : "";
    if (single == "Cabinet" || single == "NamModel")
    {
        const auto& generic = requireModel(single == "Cabinet" ? kGenericCabinet : "amp.nam");
        notes.push_back(item.gearId + " aparece como " + generic.name + " e pede o arquivo do preset.");
        item.gearId = generic.id;
        return generic;
    }
    throw std::runtime_error("Equipamento fora do catálogo da web: " + item.gearId);
}

Json sceneJson(const Scene& scene, std::size_t index)
{
    Json slots = Json::array();
    for (const auto& slot : scene.slots)
    {
        Json parameters = Json::object();
        for (const auto& [id, value] : slot.parameters) parameters[id] = value;
        slots.push_back({{"type", slot.type}, {"bypassed", slot.bypassed}, {"parameters", parameters}});
    }
    return {{"index", index}, {"name", scene.name}, {"color", scene.color}, {"transitionMs", scene.transitionMs},
            {"midiProgram", scene.midiProgram}, {"outputDb", scene.outputDb}, {"slots", slots}};
}
}

Json toRig(const std::string& text)
{
    Preset preset = preset::deserialize(text);
    auto layout = itemsOf(preset);
    Json notes = Json::array();

    // Os módulos de cada item na ordem do arquivo. Num amp com loop, o pré
    // vem antes dos efeitos do loop e a potência depois.
    std::vector<std::vector<std::size_t>> slots(layout.size());
    std::vector<const GearModel*> models(layout.size());
    std::size_t at = 0;
    for (std::size_t i = 0; i < layout.size(); ++i)
    {
        auto& item = layout[i];
        const auto& model = modelFor(item, preset, at, notes);
        models[i] = &model;
        if (item.moduleCount != model.modules.size())
            throw std::runtime_error("A receita de " + model.id + " mudou e o preset não corresponde a ela");
        std::size_t point = model.modules.size();
        if (item.loopItems > 0)
        {
            const auto loop = GearLibrary::loopPoint(model);
            if (!loop) throw std::runtime_error("Este equipamento não tem loop de efeitos: " + model.id);
            point = *loop;
        }
        for (std::size_t k = 0; k < point; ++k) slots[i].push_back(at++);
        for (std::size_t j = 1; j <= item.loopItems; ++j)
        {
            auto& inner = layout[i + j];
            const auto& effect = modelFor(inner, preset, at, notes);
            models[i + j] = &effect;
            if (inner.moduleCount != effect.modules.size())
                throw std::runtime_error("A receita de " + effect.id + " mudou e o preset não corresponde a ela");
            for (std::size_t k = 0; k < effect.modules.size(); ++k) slots[i + j].push_back(at++);
        }
        for (std::size_t k = point; k < model.modules.size(); ++k) slots[i].push_back(at++);
        i += item.loopItems;
    }
    if (at != preset.modules.size()) throw std::runtime_error("Os itens do preset não cobrem a cadeia inteira");
    for (std::size_t i = 0; i < layout.size(); ++i)
        for (std::size_t k = 0; k < slots[i].size(); ++k)
            if (preset.modules[slots[i][k]].type != models[i]->modules[k].type)
                throw std::runtime_error("A receita de " + models[i]->id + " mudou e o preset não corresponde a ela");

    // A cadeia do próprio preset dá os valores efetivos de todos os
    // parâmetros, inclusive os que o painel não mostra.
    ModuleChain chain;
    std::vector<std::string> missing;
    preset::apply(preset, chain, &missing);

    Json files = Json::array();
    auto itemJson = [&](std::size_t i) {
        const auto& model = *models[i];
        const auto instance = "p" + std::to_string(i + 1);
        Json values = Json::object();
        bool all = true, any = false;
        int oversampling = 0;
        for (std::size_t k = 0; k < slots[i].size(); ++k)
        {
            const auto slot = slots[i][k];
            const auto& module = chain.moduleAt(slot);
            if (module.oversampling() != 0)
            {
                if (oversampling != 0 && module.oversampling() != oversampling)
                    notes.push_back(model.name + ": modos de oversampling diferentes viraram o do primeiro módulo.");
                else
                    oversampling = module.oversampling();
            }
            for (std::size_t p = 0; p < module.parameterCount(); ++p)
            {
                const auto& parameter = module.parameterAt(p);
                const auto key = std::to_string(k) + ":" + parameter.id();
                float value = parameter.value();
                for (const auto& control : model.controls)
                    if (controlKey(control) == key && (value < control.minValue || value > control.maxValue))
                    {
                        value = std::clamp(value, control.minValue, control.maxValue);
                        notes.push_back(model.name + ": " + control.label + " ajustado à faixa do painel.");
                    }
                values[key] = value;
            }
            all = all && chain.isBypassed(slot);
            any = any || chain.isBypassed(slot);
            if (chain.isSolo(slot)) notes.push_back("O solo de caminhos só existe no desktop e foi ignorado.");
            const auto& state = preset.modules[slot];
            const auto& path = !state.irPath.empty() ? state.irPath : state.modelPath;
            if (!path.empty() && !factoryIr(model.id))
                files.push_back({{"instanceId", instance}, {"kind", state.type == "NamModel" ? "nam" : "ir"},
                                 {"name", std::filesystem::path(path).filename().string()}, {"path", path}});
            if (!state.secondIrPath.empty())
                files.push_back({{"instanceId", instance}, {"kind", "ir"}, {"mic", "b"},
                                 {"name", std::filesystem::path(state.secondIrPath).filename().string()},
                                 {"path", state.secondIrPath}});
            if (!state.micIrPath.empty())
                files.push_back({{"instanceId", instance}, {"kind", "ir"}, {"mic", "color"},
                                 {"name", std::filesystem::path(state.micIrPath).filename().string()},
                                 {"path", state.micIrPath}});
        }
        if (any && !all) notes.push_back(model.name + ": bypass parcial do desktop virou o estado do primeiro módulo.");
        Json result{{"instanceId", instance}, {"gearId", model.id}, {"values", values},
                    {"bypassed", all || (any && chain.isBypassed(slots[i].front()))}};
        if (oversampling != 0 && oversampling != Oversampler::kDefaultFactor) result["oversampling"] = oversampling;
        return result;
    };
    Json items = Json::array();
    for (std::size_t i = 0; i < layout.size(); ++i)
    {
        auto item = itemJson(i);
        if (layout[i].loopItems > 0)
        {
            item["loop"] = Json::array();
            for (std::size_t j = 1; j <= layout[i].loopItems; ++j) item["loop"].push_back(itemJson(i + j));
        }
        items.push_back(std::move(item));
        i += layout[i].loopItems;
    }

    // A mesma montagem do motor confere rotas, limite e loop.
    std::vector<Preset::ModuleState> check;
    assemble(items, check);

    Json scenes = Json::array();
    for (std::size_t index = 0; index < preset.scenes.size(); ++index)
        if (preset.scenes[index]) scenes.push_back(sceneJson(*preset.scenes[index], index));

    return {{"name", preset.name}, {"outputDb", preset.outputDb}, {"items", items}, {"scenes", scenes},
            {"files", files}, {"notes", notes}, {"format", preset.sourceFormat}};
}

std::string toPreset(const Json& rig)
{
    Json items = rig.at("items");
    if (!items.is_array()) throw std::runtime_error("Itens do rig inválidos");
    for (auto& item : items)
    {
        const auto id = item.at("gearId").get<std::string>();
        item.erase("filePath");
        if (const char* path = factoryIr(id)) item["filePath"] = path;
        else if (id == "amp.nam" || id.starts_with("visual."))
            item["filePath"] = item.value("fileName", std::string{});
        item.erase("fileName");
        // O navegador só conhece o nome do arquivo do mic B.
        item.erase("micBPath");
        if (item.contains("micBName") && item.at("micBName").is_string() && !item.at("micBName").get<std::string>().empty())
            item["micBPath"] = item.at("micBName");
        item.erase("micBName");
        item.erase("micColorPath");
        if (item.contains("micColorName") && item.at("micColorName").is_string()
            && !item.at("micColorName").get<std::string>().empty())
            item["micColorPath"] = item.at("micColorName");
        item.erase("micColorName");
        if (item.contains("loop") && item.at("loop").is_array())
            for (auto& inner : item.at("loop"))
                for (const char* key : {"fileName", "filePath", "micBName", "micBPath", "micColorName", "micColorPath"})
                    inner.erase(key);
    }

    Preset assembled;
    const auto entries = assemble(items, assembled.modules);
    ModuleChain chain;
    std::vector<std::string> missing;
    preset::apply(assembled, chain, &missing);
    for (const auto& entry : entries) applyValues(entry, chain);

    Preset result = preset::capture(rig.value("name", std::string("Preset")), chain);
    result.outputDb = rig.value("outputDb", 0.0f);
    for (const auto& item : items)
    {
        const auto& model = requireModel(item.at("gearId").get<std::string>());
        const std::size_t loop = item.contains("loop") ? item.at("loop").size() : 0;
        result.chainItems.push_back({.gearId = model.id, .moduleCount = model.modules.size(), .loopItems = loop});
        for (std::size_t j = 0; j < loop; ++j)
        {
            const auto& effect = requireModel(item.at("loop")[j].at("gearId").get<std::string>());
            result.chainItems.push_back({.gearId = effect.id, .moduleCount = effect.modules.size()});
        }
    }

    // Cenas: os slots seguem os módulos do preset. Valores ausentes ficam
    // com os do rig atual.
    const auto scenes = rig.value("scenes", Json::array());
    for (const auto& source : scenes)
    {
        const auto index = source.at("index").get<std::size_t>();
        if (index >= result.scenes.size() || result.scenes[index]) throw std::runtime_error("Cena inválida");
        Scene scene = scene::capture(chain);
        scene.name = source.value("name", std::string{});
        scene.color = source.value("color", scene.color);
        scene.transitionMs = source.value("transitionMs", scene.transitionMs);
        scene.midiProgram = source.value("midiProgram", -1);
        scene.outputDb = source.value("outputDb", 0.0f);
        const auto& slots = source.at("slots");
        if (!slots.is_array() || slots.size() != scene.slots.size())
            throw std::runtime_error("Cena não corresponde ao rig");
        for (std::size_t i = 0; i < slots.size(); ++i)
        {
            auto& slot = scene.slots[i];
            if (slots[i].at("type").get<std::string>() != slot.type)
                throw std::runtime_error("Cena não corresponde ao rig");
            slot.bypassed = slots[i].value("bypassed", false);
            slot.solo = false;
            const auto parameters = slots[i].value("parameters", Json::object());
            for (const auto& [id, value] : parameters.items())
                for (auto& [current, target] : slot.parameters)
                    if (current == id && value.is_number()) target = value.get<float>();
        }
        result.scenes[index] = std::move(scene);
    }
    return preset::serialize(result);
}
}
