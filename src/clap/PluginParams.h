#pragma once

#include <clap/clap.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "RigBindings.h"

// Os parâmetros que o DAW vê: todos os botões do rig atual.
//
// A cadeia muda, então a lista muda. O número de cada um sai do equipamento,
// da ocorrência dele na cadeia e do controle: reordenar os pedais não solta a
// automação já gravada, e um botão que saiu não vira outro.
struct PluginParam
{
    enum class Kind { Master, Scene, Bypass, Control };

    clap_id id = 0;
    Kind kind = Kind::Control;
    std::size_t item = 0, control = 0;
    std::string name, module;
    double minimum = 0, maximum = 1, initial = 0;
    std::vector<std::string> choices;
    // Só da thread de áudio: o host conhece este parâmetro e qual foi o
    // último valor de que ele soube.
    bool known = false;
    float reported = 0;

    bool stepped() const { return !choices.empty(); }
    // Mudou algo que o host só aceita com o plugin desativado?
    bool sameShape(const PluginParam& other) const
    {
        return id == other.id && minimum == other.minimum && maximum == other.maximum && choices == other.choices
            && name == other.name && module == other.module;
    }
};

inline constexpr clap_id kSceneParam = 4;

inline std::vector<PluginParam> pluginParams(const RigBindings::Json& layout)
{
    std::vector<PluginParam> list;
    const auto master = [&](clap_id id, const char* name, double low, double high, double initial) {
        PluginParam param;
        param.id = id;
        param.kind = PluginParam::Kind::Master;
        param.control = id - 1;
        param.name = name;
        param.minimum = low;
        param.maximum = high;
        param.initial = initial;
        list.push_back(std::move(param));
    };
    master(1, "Entrada (dB)", -24, 12, -12);
    master(2, "Corte de graves (Hz)", 20, 250, 100);
    master(3, "Saída (dB)", -24, 12, -6);
    PluginParam scene;
    scene.id = kSceneParam;
    scene.kind = PluginParam::Kind::Scene;
    scene.name = "Cena";
    scene.maximum = 4;
    scene.choices = {"—", "1", "2", "3", "4"};
    list.push_back(std::move(scene));

    const auto taken = [&](clap_id id) {
        return std::any_of(list.begin(), list.end(), [&](const auto& param) { return param.id == id; });
    };
    const auto number = [&](const std::string& text) {
        std::uint32_t hash = 2166136261u;
        for (const unsigned char byte : text) hash = (hash ^ byte) * 16777619u;
        clap_id id = (hash & 0x7fffffffu) | 0x1000u;
        while (taken(id)) ++id;
        return id;
    };

    for (std::size_t item = 0; item < layout.size(); ++item)
    {
        const auto& entry = layout[item];
        const auto gear = entry.at("gearId").get<std::string>();
        const auto base = gear + "/" + entry.at("instanceId").get<std::string>() + "/";
        // Dois equipamentos iguais: o segundo aparece como "Nome 2".
        std::size_t twin = 1;
        for (std::size_t before = 0; before < item; ++before) twin += layout[before].at("gearId") == gear;
        const auto module = entry.at("name").get<std::string>() + (twin > 1 ? " " + std::to_string(twin) : "");

        PluginParam bypass;
        bypass.id = number(base + "#bypass");
        bypass.kind = PluginParam::Kind::Bypass;
        bypass.item = item;
        bypass.name = "Bypass";
        bypass.module = module;
        bypass.choices = {"Ligado", "Bypass"};
        bypass.initial = entry.at("bypassed").get<bool>() ? 1 : 0;
        list.push_back(std::move(bypass));

        const auto& controls = entry.at("controls");
        for (std::size_t control = 0; control < controls.size(); ++control)
        {
            const auto& source = controls[control];
            PluginParam param;
            param.id = number(base + source.at("key").get<std::string>());
            param.item = item;
            param.control = control;
            param.name = source.at("label").get<std::string>();
            param.module = module;
            param.minimum = source.at("min").get<double>();
            param.maximum = source.at("max").get<double>();
            param.initial = std::clamp(source.at("value").get<double>(), param.minimum, param.maximum);
            param.choices = source.at("choices").get<std::vector<std::string>>();
            list.push_back(std::move(param));
        }
    }
    return list;
}
