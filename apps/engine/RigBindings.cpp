#include "RigBindings.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>
#include <cmath>
#include <set>
#include <stdexcept>

#include "GearLibrary.h"
#include "RigAssembly.h"
#include "Serialization.h"

#ifndef IBIFX_VERSION
#define IBIFX_VERSION "dev"
#endif

namespace
{
using Json = nlohmann::json;
using namespace rigassembly;

std::vector<std::size_t> identity(std::size_t count)
{
    std::vector<std::size_t> slots(count);
    for (std::size_t k = 0; k < count; ++k) slots[k] = k;
    return slots;
}

// slots[k] é a posição na cadeia do k-ésimo módulo da receita.
Json controlsJson(const GearModel& model, ModuleChain& chain, const std::vector<std::size_t>& slots)
{
    Json controls = Json::array();
    for (const auto& control : model.controls)
    {
        const auto* parameter = chain.moduleAt(slots.at(control.moduleOffset)).findParameter(control.parameterId);
        if (!parameter) throw std::runtime_error("Controle inexistente: " + model.id + "/" + controlKey(control));
        controls.push_back({{"key", controlKey(control)}, {"module", control.moduleOffset},
                            {"id", control.parameterId}, {"label", control.label},
                            {"min", control.minValue}, {"max", control.maxValue},
                            {"value", parameter->value()}, {"choices", control.choices}});
    }
    return controls;
}

// Os módulos de áudio do rig ficam entre HighPass e Gain de entrada, no
// começo, e Gain de saída e Limiter, no fim.
constexpr std::size_t kFront = 2, kBack = 2;
}

const std::string& RigBindings::catalog()
{
    static const std::string catalog = [] {
        Json result = Json::array();
        for (const auto& model : models())
        {
            Preset preset;
            preset.modules = model.modules;
            for (auto& module : preset.modules) { module.irPath.clear(); module.modelPath.clear(); }
            ModuleChain chain;
            preset::apply(preset, chain);
            const std::string required = model.id == "amp.nam" ? "nam" : model.id.starts_with("visual.") ? "ir" : "";
            bool oversampled = false, stereo = false;
            for (std::size_t i = 0; i < chain.size(); ++i)
            {
                oversampled = oversampled || chain.moduleAt(i).oversampling() != 0;
                stereo = stereo || chain.moduleAt(i).isStereo();
            }
            // category e family deixam a biblioteca mostrar o que ainda não
            // tem arte (delays, reverbs, EQs, transposição).
            result.push_back({{"id", model.id}, {"name", model.name}, {"category", gearCategoryName(model.category)},
                              {"family", model.character}, {"description", model.description},
                              {"requires", required}, {"loop", GearLibrary::loopPoint(model).has_value()},
                              {"loopable", GearLibrary::loopable(model)}, {"oversampling", oversampled}, {"stereo", stereo},
                              {"controls", controlsJson(model, chain, identity(model.modules.size()))}});
        }
        return result.dump();
    }();
    return catalog;
}

const RigBindings::Json& RigBindings::buildInfo()
{
    static const Json info = [] {
        // FNV-1a de 64 bits: igual em qualquer plataforma, sem dependência.
        std::uint64_t hash = 14695981039346656037ull;
        for (const unsigned char byte : catalog())
        {
            hash ^= byte;
            hash *= 1099511628211ull;
        }
        char text[17];
        std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(hash));
        return Json{{"engine", IBIFX_VERSION}, {"presetFormat", preset::kFormat}, {"catalogHash", text}};
    }();
    return info;
}

RigBindings::RigBindings(ModuleChain& target, const Json& config) : chain(target)
{
    Preset preset;
    Preset::ModuleState highPass, input, output, limiter;
    highPass.type = "HighPass";
    highPass.parameters = {{"frequency", 100.0f}};
    input.type = output.type = "Gain";
    input.parameters = {{"gain", std::pow(10.0f, -12.0f / 20.0f)}};
    output.parameters = {{"gain", std::pow(10.0f, -6.0f / 20.0f)}};
    limiter.type = "Limiter";
    preset.modules = {highPass, input};
    const auto entries = assemble(config.at("items"), preset.modules);
    const auto outputIndex = preset.modules.size();
    preset.modules.push_back(output);
    preset.modules.push_back(limiter);
    if (config.contains("controls"))
    {
        const auto& values = config.at("controls");
        auto initial = [&](const char* id, float low, float high) {
            const float v = values.at(id).get<float>();
            if (!std::isfinite(v) || v < low || v > high) throw std::runtime_error("Controle global inválido");
            return v;
        };
        preset.modules[0].parameters[0].second = initial("lowCut", 20, 250);
        preset.modules[1].parameters[0].second = std::pow(10.f, initial("gain", -24, 12) / 20);
        preset.modules[outputIndex].parameters[0].second = std::pow(10.f, initial("output", -24, 12) / 20);
    }
    // A saída do preset (e de cada cena) é a mesma do desktop: o ganho da
    // própria cadeia, separado do controle global de saída da sessão.
    preset.outputDb = config.value("outputDb", 0.0f);
    if (!scene::validOutput(preset.outputDb)) throw std::runtime_error("Saída do preset inválida");
    preset::apply(preset, chain);
    m_master = {1, 0, outputIndex};

    m_layout = Json::array();
    for (const auto& entry : entries)
    {
        const auto& model = *entry.model;
        applyValues(entry, chain);
        ItemBinding binding;
        binding.ranges = rigassembly::ranges(entry);
        for (const auto& control : model.controls)
        {
            const auto slot = entry.slots.at(control.moduleOffset);
            auto& module = chain.moduleAt(slot);
            auto* parameter = module.findParameter(control.parameterId);
            if (!parameter) throw std::runtime_error("Controle inexistente: " + controlKey(control));
            std::size_t at = 0;
            while (at < module.parameterCount() && &module.parameterAt(at) != parameter) ++at;
            if (at == module.parameterCount()) throw std::runtime_error("Parâmetro sem índice: " + controlKey(control));
            binding.controls.push_back({slot, at, control.minValue, control.maxValue});
        }
        bindings.push_back(std::move(binding));
        m_layout.push_back({{"instanceId", entry.item->at("instanceId")}, {"gearId", model.id}, {"name", model.name},
                            {"bypassed", entry.item->value("bypassed", false)},
                            {"controls", controlsJson(model, chain, entry.slots)}});
    }
    // Reserve os textos e vetores antes de iniciar o worklet.
    for (auto& scene : m_scenes) scene = scene::capture(chain);
    if (config.contains("scenes")) importScenes(config.at("scenes"));
}

// Cenas de um preset, com os slots dos módulos do rig. Os slots do motor
// mantêm a ordem de parâmetros da cadeia; só os valores vêm do preset.
void RigBindings::importScenes(const Json& scenes)
{
    if (!scenes.is_array()) throw std::runtime_error("Cenas inválidas");
    const std::size_t count = chain.size() - kFront - kBack;
    for (const auto& source : scenes)
    {
        const auto index = source.at("index").get<std::size_t>();
        if (index >= m_scenes.size() || (m_sceneMask & (1u << index)))
            throw std::runtime_error("Cena inválida");
        Scene scene = scene::capture(chain);
        scene.name = source.value("name", std::string{});
        scene.color = source.value("color", scene.color);
        scene.transitionMs = source.value("transitionMs", scene.transitionMs);
        scene.midiProgram = source.value("midiProgram", -1);
        scene.outputDb = source.value("outputDb", 0.0f);
        const auto& slots = source.at("slots");
        if (!slots.is_array() || slots.size() != count) throw std::runtime_error("Cena não corresponde ao rig");
        for (std::size_t i = 0; i < count; ++i)
        {
            auto& slot = scene.slots[kFront + i];
            const auto& saved = slots[i];
            if (saved.at("type").get<std::string>() != slot.type)
                throw std::runtime_error("Cena não corresponde ao rig");
            slot.bypassed = saved.value("bypassed", false);
            const auto parameters = saved.value("parameters", Json::object());
            for (const auto& [id, value] : parameters.items())
                for (auto& [current, target] : slot.parameters)
                    if (current == id && value.is_number() && std::isfinite(value.get<float>())) target = value.get<float>();
        }
        if (!scene::validSettings(scene) || !scene::compatible(scene, chain)) throw std::runtime_error("Cena inválida");
        *m_scenes[index] = std::move(scene);
        m_sceneMask |= 1u << index;
    }
}

RigBindings::Json RigBindings::scenesJson() const
{
    Json result = Json::array();
    for (std::size_t index = 0; index < m_scenes.size(); ++index)
    {
        if (!(m_sceneMask & (1u << index))) continue;
        const auto& scene = *m_scenes[index];
        Json slots = Json::array();
        for (std::size_t i = kFront; i + kBack < scene.slots.size(); ++i)
        {
            Json parameters = Json::object();
            for (const auto& [id, value] : scene.slots[i].parameters) parameters[id] = value;
            slots.push_back({{"type", scene.slots[i].type}, {"bypassed", scene.slots[i].bypassed},
                             {"parameters", parameters}});
        }
        result.push_back({{"index", index}, {"name", scene.name}, {"color", scene.color},
                          {"transitionMs", scene.transitionMs}, {"midiProgram", scene.midiProgram},
                          {"outputDb", scene.outputDb}, {"slots", slots}});
    }
    return result;
}

bool RigBindings::push(const Command& command, From from)
{
    return from == From::Audio ? chain.pushMidiCommand(command) : chain.pushCommand(command);
}

bool RigBindings::parameter(std::size_t item, std::size_t control, float v, From from)
{
    if (item >= bindings.size() || control >= bindings[item].controls.size() || !std::isfinite(v))
        return false;
    const auto& binding = bindings[item].controls[control];
    return push({Command::Type::SetParameter, binding.module, binding.parameter,
                 std::clamp(v, binding.minimum, binding.maximum)}, from);
}

float RigBindings::value(std::size_t item, std::size_t control) const
{
    if (item >= bindings.size() || control >= bindings[item].controls.size()) return 0;
    const auto& binding = bindings[item].controls[control];
    return chain.moduleAt(binding.module).parameterAt(binding.parameter).value();
}

bool RigBindings::bypass(std::size_t item, bool off, From from)
{
    if (item >= bindings.size()) return false;
    const auto& ranges = bindings[item].ranges;
    if (ranges.size() == 1)
        return push({Command::Type::SetBypass, ranges[0].first, 0, off ? 1.f : 0.f, ranges[0].second}, from);
    // Pré e potência mudam no mesmo bloco; o loop mantém o próprio estado.
    std::array<Command, 2> batch;
    for (std::size_t i = 0; i < batch.size(); ++i)
        batch[i] = {Command::Type::SetBypass, ranges[i].first, 0, off ? 1.f : 0.f, ranges[i].second};
    // Na thread de áudio os dois já caem no mesmo bloco: ela mesma consome.
    if (from == From::Audio) return push(batch[0], from) && push(batch[1], from);
    return chain.pushCommandBatch(batch);
}

bool RigBindings::solo(std::size_t item, bool on)
{
    if (item >= bindings.size()) return false;
    const auto& id = m_layout.at(item).at("gearId");
    if (id != "route.split" && id != "route.branch") return false;
    return chain.pushCommand({Command::Type::SetSolo, bindings[item].ranges.front().first, 0, on ? 1.f : 0.f});
}

bool RigBindings::soloed(std::size_t item) const
{
    return item < bindings.size() && chain.isSolo(bindings[item].ranges.front().first);
}

bool RigBindings::bypassed(std::size_t item) const
{
    return item < bindings.size() && chain.isBypassed(bindings[item].ranges.front().first);
}

bool RigBindings::policy(int mode, int seconds)
{
    if (mode < 0 || mode > 2 || seconds < 1 || seconds > 30) return false;
    chain.setBypassSettings({static_cast<BypassMode>(mode), false, static_cast<std::uint16_t>(seconds)});
    return true;
}

bool RigBindings::master(std::size_t index, float v, From from)
{
    if (index >= m_master.size() || !std::isfinite(v)) return false;
    const float target = index == 1 ? std::clamp(v, 20.f, 250.f)
                                    : std::pow(10.f, std::clamp(v, -24.f, 12.f) / 20.f);
    return push({Command::Type::SetParameter, m_master[index], 0, target}, from);
}

float RigBindings::masterValue(std::size_t index) const
{
    if (index >= m_master.size()) return 0;
    const float target = chain.moduleAt(m_master[index]).parameterAt(0).value();
    return index == 1 ? target : 20.f * std::log10(target);
}

bool RigBindings::saveScene(std::size_t index, int ms)
{
    if (index >= m_scenes.size() || ms < 0 || ms > 2000 || chain.pendingCommandCount()) return false;
    auto& snapshot = *m_scenes[index];
    snapshot.transitionMs = ms;
    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        auto& slot = snapshot.slots[i];
        slot.bypassed = chain.isBypassed(i);
        const auto& module = chain.moduleAt(i);
        for (std::size_t p = 0; p < slot.parameters.size(); ++p)
            slot.parameters[p].second = module.parameterAt(p).value();
    }
    m_sceneMask |= 1u << index;
    return true;
}

bool RigBindings::setScene(std::size_t index)
{
    return index < m_scenes.size() && (m_sceneMask & (1u << index)) && chain.pushScene(*m_scenes[index]);
}
