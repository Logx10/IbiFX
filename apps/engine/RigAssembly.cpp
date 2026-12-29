#include "RigAssembly.h"

#include <array>
#include <cmath>
#include <set>
#include <stdexcept>

#include "Oversampler.h"

namespace rigassembly
{
const std::array<FactoryCabinet, 8>& factoryCabinets()
{
    static constexpr std::array<FactoryCabinet, 8> cabinets{{
        {"cab.factory.brit-4x12-closed", "Brit 4×12 Closed", "/brit-closed.wav", "irs/Factory/Brit 4x12 Closed.wav"},
        {"cab.factory.v30-4x12", "V30 4×12", "/v30.wav", "irs/Factory/V30 4x12.wav"},
        {"cab.factory.studio-2x12", "Studio 2×12", "/studio.wav", "irs/Factory/Studio 2x12.wav"},
        {"cab.factory.open-1x12-american", "Open 1×12 American", "/open-american.wav", "irs/Factory/Open 1x12 American.wav"},
        {"cab.factory.chime-2x12", "Chime 2×12", "/chime.wav", "irs/Factory/Chime 2x12.wav"},
        {"cab.factory.tweed-4x10", "Tweed 4×10", "/tweed.wav", "irs/Factory/Tweed 4x10.wav"},
        // As duas primeiras caixas do projeto: presets salvos apontam para elas.
        {"cab.factory.brit-4x12", "Brit 4×12 (antiga)", "/brit.wav", "irs/Factory/Brit 4x12.wav"},
        {"cab.factory.open-1x12", "Open 1×12 (antiga)", "/open.wav", "irs/Factory/Open 1x12.wav"}}};
    return cabinets;
}

const FactoryCabinet* findFactoryCabinet(const std::string& id)
{
    for (const auto& cabinet : factoryCabinets())
        if (id == cabinet.id) return &cabinet;
    return nullptr;
}

// O catálogo nativo continua sendo a fonte das receitas. As caixas só dão
// nomes estáveis aos arquivos que o frontend disponibiliza no FS. As duas
// "visual." são lugares para a IR do usuário.
const std::vector<GearModel>& models()
{
    static const auto result = [] {
        auto entries = GearLibrary().models();
        for (auto& model : entries)
            for (auto& module : model.modules)
                if (module.type == "NamModel") module.modelPath = "/model.nam";
        const auto addCabinet = [&entries](const char* id, const char* name, const char* path) {
            GearModel model;
            model.id = id;
            model.name = name;
            model.category = GearCategory::Cabinet;
            Preset::ModuleState module;
            module.type = "Cabinet";
            module.irPath = path;
            module.parameters = {{"mix", 1.0f}};
            model.modules = {module};
            model.controls = GearLibrary::cabinetControls();
            entries.push_back(std::move(model));
        };
        for (const auto& cabinet : factoryCabinets()) addCabinet(cabinet.id, cabinet.name, cabinet.webPath);
        addCabinet("visual.v30-4x12", "Sua IR 4×12", "/cabinet.wav");
        addCabinet("visual.studio-2x12", "Sua IR 2×12", "/cabinet.wav");
        return entries;
    }();
    return result;
}

const GearModel* findModel(const std::string& id)
{
    for (const auto& model : models())
        if (model.id == id) return &model;
    return nullptr;
}

const GearModel& requireModel(const std::string& id)
{
    if (const auto* model = findModel(id)) return *model;
    throw std::runtime_error("Equipamento desconhecido: " + id);
}

std::string controlKey(const GearControl& control)
{
    return std::to_string(control.moduleOffset) + ":" + control.parameterId;
}

// O ModuleChain tolera estruturas malformadas, mas o rig da sessão acrescenta
// saída e limitador no fim. Um trecho aberto engoliria esses dois módulos no
// último caminho, então só aceitamos Split, caminhos e Merge bem formados.
void validateRoutes(const Json& items)
{
    bool open = false;
    for (const auto& item : items)
    {
        const auto& id = item.at("gearId").get_ref<const std::string&>();
        if (id == "route.split")
        {
            if (open) throw std::runtime_error("Split dentro de outro trecho paralelo");
            open = true;
        }
        else if (id == "route.branch" && !open)
            throw std::runtime_error("Caminho sem Split aberto");
        else if (id == "route.merge")
        {
            if (!open) throw std::runtime_error("Merge sem Split aberto");
            open = false;
        }
    }
    if (open) throw std::runtime_error("Trecho paralelo sem Merge");
}

std::vector<Entry> assemble(const Json& items, std::vector<Preset::ModuleState>& modules)
{
    if (!items.is_array() || items.size() > maxItems)
        throw std::runtime_error("A cadeia deve ter no máximo 16 equipamentos");
    validateRoutes(items);

    std::vector<Entry> entries;
    std::set<std::string> instances;
    auto open = [&](const Json& item) {
        const auto instance = item.at("instanceId").get<std::string>();
        if (instance.empty() || instance.size() > 128 || !instances.insert(instance).second)
            throw std::runtime_error("Identidade de equipamento inválida ou repetida");
        const auto& model = requireModel(item.at("gearId").get<std::string>());
        entries.push_back({&item, &model, std::vector<std::size_t>(model.modules.size())});
        if (entries.size() > maxItems) throw std::runtime_error("A cadeia deve ter no máximo 16 equipamentos");
        return entries.size() - 1;
    };
    auto place = [&](std::size_t entry, std::size_t k) {
        const auto& item = *entries[entry].item;
        auto module = entries[entry].model->modules[k];
        if (item.contains("filePath"))
        {
            if (module.type == "Cabinet") module.irPath = item.at("filePath").get<std::string>();
            if (module.type == "NamModel") module.modelPath = item.at("filePath").get<std::string>();
        }
        // Segundo microfone: só num gabinete.
        if (item.contains("micBPath"))
        {
            if (entries[entry].model->category != GearCategory::Cabinet || !item.at("micBPath").is_string())
                throw std::runtime_error("Mic B só existe em gabinetes: " + entries[entry].model->id);
            if (module.type == "Cabinet") module.secondIrPath = item.at("micBPath").get<std::string>();
        }
        // Timbre do microfone, em série: também só num gabinete.
        if (item.contains("micColorPath"))
        {
            if (entries[entry].model->category != GearCategory::Cabinet || !item.at("micColorPath").is_string())
                throw std::runtime_error("IR de microfone só existe em gabinetes: " + entries[entry].model->id);
            if (module.type == "Cabinet") module.micIrPath = item.at("micColorPath").get<std::string>();
        }
        module.bypassed = item.value("bypassed", false);
        // O modo do item vale para todos os módulos dele que sobreamostram.
        if (item.contains("oversampling"))
        {
            const auto& factor = item.at("oversampling");
            if (!factor.is_number_integer() || !Oversampler::validFactor(factor.get<int>()))
                throw std::runtime_error("Oversampling deve ser 1, 2, 4 ou 8");
            if (preset::oversamples(module.type)) module.oversampling = factor.get<int>();
        }
        entries[entry].slots[k] = modules.size();
        modules.push_back(std::move(module));
    };
    for (const auto& item : items)
    {
        const auto amp = open(item);
        const auto count = entries[amp].model->modules.size();
        std::size_t point = count;
        if (item.contains("loop"))
        {
            const auto at = GearLibrary::loopPoint(*entries[amp].model);
            if (!at) throw std::runtime_error("Este equipamento não tem loop de efeitos: " + entries[amp].model->id);
            if (!item.at("loop").is_array()) throw std::runtime_error("Loop de efeitos inválido");
            point = *at;
        }
        for (std::size_t k = 0; k < point; ++k) place(amp, k);
        if (point < count)
            for (const auto& inner : item.at("loop"))
            {
                const auto effect = open(inner);
                if (!GearLibrary::loopable(*entries[effect].model) || inner.contains("loop") || inner.contains("filePath")
                    || inner.contains("micBPath") || inner.contains("micColorPath"))
                    throw std::runtime_error("Equipamento não permitido no loop: " + entries[effect].model->id);
                for (std::size_t k = 0; k < entries[effect].slots.size(); ++k) place(effect, k);
            }
        for (std::size_t k = point; k < count; ++k) place(amp, k);
    }
    return entries;
}

void applyValues(const Entry& entry, ModuleChain& chain)
{
    const auto& model = *entry.model;
    const auto values = entry.item->value("values", Json::object());
    if (!values.is_object()) throw std::runtime_error("Valores de controle inválidos");
    for (const auto& [key, raw] : values.items())
    {
        const auto colon = key.find(':');
        std::size_t k = 0;
        try
        {
            std::size_t used = 0;
            k = std::stoul(key.substr(0, colon), &used);
            if (colon == std::string::npos || used != colon || k >= entry.slots.size()) throw std::out_of_range(key);
        }
        catch (const std::exception&)
        {
            throw std::runtime_error("Controle desconhecido: " + key);
        }
        auto* parameter = chain.moduleAt(entry.slots[k]).findParameter(key.substr(colon + 1));
        if (!parameter || !raw.is_number()) throw std::runtime_error("Controle desconhecido: " + key);
        float low = parameter->minValue(), high = parameter->maxValue();
        for (const auto& control : model.controls)
            if (controlKey(control) == key) { low = control.minValue; high = control.maxValue; }
        const auto value = raw.get<float>();
        if (!std::isfinite(value) || value < low || value > high)
            throw std::runtime_error("Valor fora da faixa: " + model.id + "/" + key);
        parameter->setValue(value);
    }
}

std::vector<std::pair<std::size_t, std::size_t>> ranges(const Entry& entry)
{
    std::vector<std::pair<std::size_t, std::size_t>> result;
    for (std::size_t k = 0; k < entry.slots.size(); ++k)
    {
        if (k > 0 && entry.slots[k] == entry.slots[k - 1] + 1) ++result.back().second;
        else result.push_back({entry.slots[k], 1});
    }
    return result;
}
}
