#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "json.hpp"
#include "GearLibrary.h"
#include "ModuleChain.h"

namespace
{
using Json = nlohmann::json;
std::array<char, 512> lastError{};
constexpr std::size_t maxItems = 16;

std::string controlKey(const GearControl& control)
{
    return std::to_string(control.moduleOffset) + ":" + control.parameterId;
}

// O catálogo nativo continua sendo a fonte das receitas. As quatro entradas
// abaixo só dão nomes estáveis aos arquivos que o frontend disponibiliza no FS.
const std::vector<GearModel>& models()
{
    static const auto result = [] {
        auto entries = GearLibrary().models();
        for (auto& model : entries)
            for (auto& module : model.modules)
                if (module.type == "NamModel") module.modelPath = "/model.nam";
        for (const auto& [id, name, path] : std::array<std::array<const char*, 3>, 4>{{
                 {"cab.factory.brit-4x12", "Brit 4×12", "/brit.wav"},
                 {"cab.factory.open-1x12", "Open 1×12", "/open.wav"},
                 {"visual.v30-4x12", "V30 4×12", "/cabinet.wav"},
                 {"visual.studio-2x12", "Studio 2×12", "/cabinet.wav"}}})
        {
            GearModel model;
            model.id = id;
            model.name = name;
            model.category = GearCategory::Cabinet;
            Preset::ModuleState module;
            module.type = "Cabinet";
            module.irPath = path;
            module.parameters = {{"mix", 1.0f}};
            model.modules = {module};
            model.controls = {{"Mix", 0, "mix", 0.0f, 1.0f, {}}};
            entries.push_back(std::move(model));
        }
        return entries;
    }();
    return result;
}

const GearModel& requireModel(const std::string& id)
{
    for (const auto& model : models())
        if (model.id == id && model.category != GearCategory::Routing) return model;
    throw std::runtime_error("Equipamento desconhecido: " + id);
}

Json controlsJson(const GearModel& model, ModuleChain& chain, std::size_t first)
{
    Json controls = Json::array();
    for (const auto& control : model.controls)
    {
        const auto* parameter = chain.moduleAt(first + control.moduleOffset).findParameter(control.parameterId);
        if (!parameter) throw std::runtime_error("Controle inexistente: " + model.id + "/" + controlKey(control));
        controls.push_back({{"key", controlKey(control)}, {"module", control.moduleOffset},
                            {"id", control.parameterId}, {"label", control.label},
                            {"min", control.minValue}, {"max", control.maxValue},
                            {"value", parameter->value()}, {"choices", control.choices}});
    }
    return controls;
}

struct ParameterBinding
{
    Parameter* parameter;
    float minimum, maximum;
};

struct ItemBinding
{
    std::size_t first, count;
    std::vector<ParameterBinding> controls;
};

struct WebEngine
{
    WebEngine(double sampleRate, int maxFrames)
        : samples(static_cast<std::size_t>(maxFrames), 0.0f), capacity(maxFrames)
    {
        std::ifstream file("/rig.json");
        if (!file) throw std::runtime_error("Nenhuma cadeia foi fornecida");
        const Json config = Json::parse(file);
        const auto& items = config.at("items");
        if (!items.is_array() || items.size() > maxItems)
            throw std::runtime_error("A cadeia deve ter no máximo 16 equipamentos");

        Preset preset;
        Preset::ModuleState highPass, input, output, limiter;
        highPass.type = "HighPass";
        highPass.parameters = {{"frequency", 100.0f}};
        input.type = output.type = "Gain";
        input.parameters = {{"gain", std::pow(10.0f, -12.0f / 20.0f)}};
        output.parameters = {{"gain", std::pow(10.0f, -6.0f / 20.0f)}};
        limiter.type = "Limiter";
        preset.modules = {highPass, input};
        std::set<std::string> instances;
        for (const auto& item : items)
        {
            const auto instance = item.at("instanceId").get<std::string>();
            if (instance.empty() || instance.size() > 128 || !instances.insert(instance).second)
                throw std::runtime_error("Identidade de equipamento inválida ou repetida");
            const auto& model = requireModel(item.at("gearId").get<std::string>());
            bindings.push_back({preset.modules.size(), model.modules.size(), {}});
            for (auto module : model.modules)
            {
                if (item.contains("filePath"))
                {
                    if (module.type == "Cabinet") module.irPath = item.at("filePath").get<std::string>();
                    if (module.type == "NamModel") module.modelPath = item.at("filePath").get<std::string>();
                }
                module.bypassed = item.value("bypassed", false);
                preset.modules.push_back(std::move(module));
            }
        }
        const auto outputIndex = preset.modules.size();
        preset.modules.push_back(output);
        preset.modules.push_back(limiter);
        preset::apply(preset, chain);
        inputGain = chain.moduleAt(1).findParameter("gain");
        outputGain = chain.moduleAt(outputIndex).findParameter("gain");
        lowCut = chain.moduleAt(0).findParameter("frequency");

        Json snapshot = Json::array();
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            const auto& item = items[i];
            const auto& model = requireModel(item.at("gearId").get<std::string>());
            const auto values = item.value("values", Json::object());
            if (!values.is_object()) throw std::runtime_error("Valores de controle inválidos");
            std::set<std::string> allowed;
            for (const auto& control : model.controls)
            {
                const auto key = controlKey(control);
                allowed.insert(key);
                auto* parameter = chain.moduleAt(bindings[i].first + control.moduleOffset).findParameter(control.parameterId);
                if (!parameter) throw std::runtime_error("Controle inexistente: " + key);
                if (values.contains(key))
                {
                    const auto value = values.at(key).get<float>();
                    if (!std::isfinite(value) || value < control.minValue || value > control.maxValue)
                        throw std::runtime_error("Valor fora da faixa: " + model.id + "/" + key);
                    parameter->setValue(value);
                }
                bindings[i].controls.push_back({parameter, control.minValue, control.maxValue});
            }
            for (const auto& [key, value] : values.items())
                if (!allowed.contains(key)) throw std::runtime_error("Controle desconhecido: " + key);
            snapshot.push_back({{"instanceId", item.at("instanceId")}, {"gearId", model.id},
                                {"bypassed", item.value("bypassed", false)},
                                {"controls", controlsJson(model, chain, bindings[i].first)}});
        }
        snapshotJson = snapshot.dump();
        chain.prepare(sampleRate, maxFrames);
    }

    ModuleChain chain;
    std::vector<float> samples;
    int capacity;
    Parameter *inputGain = nullptr, *outputGain = nullptr, *lowCut = nullptr;
    std::vector<ItemBinding> bindings;
    std::string snapshotJson;
};
}

// Construção, arquivos e JSON pertencem à inicialização. Durante o áudio os
// bindings já apontam para parâmetros estáveis. Mensagens e process() rodam
// serializados no mesmo AudioWorklet; nada reconstrói a cadeia em reprodução.
extern "C"
{
const char* ibifx_last_error() noexcept { return lastError.data(); }

const char* ibifx_catalog_json() noexcept
{
    try
    {
        static const std::string catalog = [] {
            Json result = Json::array();
            for (const auto& model : models())
            {
                if (model.category == GearCategory::Routing) continue;
                Preset preset;
                preset.modules = model.modules;
                for (auto& module : preset.modules) { module.irPath.clear(); module.modelPath.clear(); }
                ModuleChain chain;
                preset::apply(preset, chain);
                const std::string required = model.id == "amp.nam" ? "nam" : model.id.starts_with("visual.") ? "ir" : "";
                result.push_back({{"id", model.id}, {"requires", required}, {"controls", controlsJson(model, chain, 0)}});
            }
            return result.dump();
        }();
        return catalog.c_str();
    }
    catch (const std::exception& error)
    {
        std::snprintf(lastError.data(), lastError.size(), "%s", error.what());
        return nullptr;
    }
}

WebEngine* ibifx_create(double sampleRate, int maxFrames) noexcept
{
    lastError[0] = '\0';
    if (!std::isfinite(sampleRate) || sampleRate < 8000.0 || sampleRate > 192000.0 || maxFrames < 1 || maxFrames > 2048)
    {
        std::snprintf(lastError.data(), lastError.size(), "Taxa ou tamanho de bloco inválido");
        return nullptr;
    }
    try { return new WebEngine(sampleRate, maxFrames); }
    catch (const std::exception& error)
    {
        std::snprintf(lastError.data(), lastError.size(), "%s", error.what());
        return nullptr;
    }
}

const char* ibifx_snapshot_json(WebEngine* engine) noexcept { return engine ? engine->snapshotJson.c_str() : nullptr; }
void ibifx_destroy(WebEngine* engine) noexcept { delete engine; }
float* ibifx_buffer(WebEngine* engine) noexcept { return engine ? engine->samples.data() : nullptr; }

int ibifx_process(WebEngine* engine, int frames) noexcept
{
    if (!engine || frames < 1 || frames > engine->capacity) return 0;
    engine->samples.resize(static_cast<std::size_t>(frames)); // capacidade fixa
    engine->chain.process(engine->samples);
    return 1;
}

int ibifx_set_parameter(WebEngine* engine, int item, int control, float value) noexcept
{
    if (!engine || item < 0 || static_cast<std::size_t>(item) >= engine->bindings.size() || control < 0 || !std::isfinite(value)) return 0;
    const auto& controls = engine->bindings[item].controls;
    if (static_cast<std::size_t>(control) >= controls.size()) return 0;
    const auto& binding = controls[control];
    binding.parameter->setValue(std::clamp(value, binding.minimum, binding.maximum));
    return 1;
}

int ibifx_set_bypassed(WebEngine* engine, int item, int bypassed) noexcept
{
    if (!engine || item < 0 || static_cast<std::size_t>(item) >= engine->bindings.size()) return 0;
    const auto& binding = engine->bindings[item];
    for (std::size_t i = 0; i < binding.count; ++i) engine->chain.setBypassed(binding.first + i, bypassed != 0);
    return 1;
}

void ibifx_set_gain_db(WebEngine* engine, float value) noexcept
{
    if (engine && std::isfinite(value)) engine->inputGain->setValue(std::pow(10.0f, std::clamp(value, -24.0f, 12.0f) / 20.0f));
}
void ibifx_set_output_db(WebEngine* engine, float value) noexcept
{
    if (engine && std::isfinite(value)) engine->outputGain->setValue(std::pow(10.0f, std::clamp(value, -24.0f, 12.0f) / 20.0f));
}
void ibifx_set_low_cut_hz(WebEngine* engine, float value) noexcept
{
    if (engine && std::isfinite(value)) engine->lowCut->setValue(std::clamp(value, 20.0f, 250.0f));
}
}
