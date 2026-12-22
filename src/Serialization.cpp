#include "Serialization.h"

#include "AmpToneNetwork.h"
#include "BakersfieldFuzz.h"
#include "BlackfacePreamp.h"
#include "CleanBoost.h"
#include "GearLibrary.h"
#include "Oversampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace
{
std::string trim(const std::string& text)
{
    const std::size_t begin = text.find_first_not_of(" \t\r");

    if (begin == std::string::npos)
        return "";

    const std::size_t end = text.find_last_not_of(" \t\r");
    return text.substr(begin, end - begin + 1);
}

float parameterOr(const Preset::ModuleState& module, const char* key, float fallback)
{
    for (const auto& [id, value] : module.parameters)
        if (id == key && std::isfinite(value)) return value;
    return fallback;
}

bool migrateBlackRodentAt(Preset& preset, std::size_t first)
{
    auto& modules = preset.modules;
    if (first > modules.size() || modules.size() - first < 5
        || modules[first].type != "HighPass" || modules[first + 1].type != "Gain"
        || modules[first + 2].type != "Clipper" || modules[first + 4].type != "Gain")
        return false;

    auto& filter = modules[first + 3];
    if (filter.type == "LowPass")
    {
        // Aproxima o corte salvo invertendo o mapeamento do filtro RC.
        constexpr double capacitance = 3.3e-9;
        constexpr double seriesResistance = 1500.0;
        constexpr double potResistance = 100000.0;
        const double hz = std::clamp(parameterOr(filter, "frequency", 2200.0f), 400.0f, 8000.0f);
        const double resistance = std::clamp(1.0 / (2.0 * 3.14159265358979323846 * hz * capacitance)
                                             - seriesResistance, 0.0, potResistance);
        const float position = static_cast<float>(std::log1p(80.0 * resistance / potResistance) / std::log(81.0));
        filter.type = "RodentFilter";
        filter.parameters = {{"position", position}};
    }
    if (filter.type != "RodentFilter") return false;

    // As faixas mudaram. Preserve a posição relativa de Distortion e Volume.
    const float drive = std::clamp((parameterOr(modules[first + 1], "gain", 4.0f) - 1.0f) / 7.0f, 0.0f, 1.0f);
    const float volume = std::clamp(parameterOr(modules[first + 4], "gain", 2.0f) / 4.0f, 0.0f, 1.0f);
    modules[first].type = "RodentDrive";
    modules[first].parameters = {{"distortion", drive}};
    modules[first + 4].parameters = {{"gain", volume}};
    modules.erase(modules.begin() + static_cast<std::ptrdiff_t>(first + 1),
                  modules.begin() + static_cast<std::ptrdiff_t>(first + 3));
    return true;
}

bool migrateOrangeTurboAt(Preset& preset, std::size_t first)
{
    auto& modules = preset.modules;
    if (first > modules.size() || modules.size() - first < 5
        || modules[first].type != "HighPass" || modules[first + 1].type != "Gain"
        || modules[first + 2].type != "Clipper" || modules[first + 3].type != "GraphicEQ"
        || modules[first + 4].type != "Gain")
        return false;

    const auto& eq = modules[first + 3];
    // Os ajustes padrão da receita anterior mapeiam para a regulagem padrão nova.
    const float dist = std::clamp(parameterOr(modules[first + 1], "gain", 6.0f), 1.0f, 8.0f);
    const float oldTone = std::clamp(parameterOr(eq, "band6400", -8.0f), -15.0f, 6.0f);
    const float level = std::clamp(parameterOr(modules[first + 4], "gain", 0.5f) * 0.5f, 0.0f, 1.0f);
    const float mode = parameterOr(eq, "band800", 10.0f) >= 5.0f ? 1.0f : 0.0f;
    const float distortion = dist <= 6.0f ? (dist - 1.0f) / 10.0f : 0.5f + (dist - 6.0f) / 4.0f;
    const float tone = oldTone <= -8.0f ? (oldTone + 15.0f) / 14.0f : 0.5f + (oldTone + 8.0f) / 28.0f;
    modules[first].type = "OrangeTurbo";
    modules[first].parameters = {{"distortion", distortion}, {"tone", tone}, {"level", level}, {"mode", mode}};
    modules.erase(modules.begin() + static_cast<std::ptrdiff_t>(first + 1),
                  modules.begin() + static_cast<std::ptrdiff_t>(first + 5));
    return true;
}

bool migrateYellowDriveAt(Preset& preset, std::size_t first)
{
    auto& modules = preset.modules;
    if (first > modules.size() || modules.size() - first < 2
        || modules[first].type != "SoftClipper" || modules[first + 1].type != "Gain")
        return false;

    const float drive = std::clamp((parameterOr(modules[first], "drive", 3.0f) - 0.5f) / 9.5f, 0.0f, 1.0f);
    const float level = std::clamp(parameterOr(modules[first + 1], "gain", 1.0f) / 2.5f, 0.0f, 1.0f);
    modules[first].type = "YellowDrive";
    modules[first].parameters = {{"drive", drive}, {"tone", 0.5f}};
    modules[first + 1].parameters = {{"gain", level}};
    return true;
}

void migrateCleanBoost(Preset::ModuleState& module)
{
    if (module.type != "Gain") return;
    const float oldGain = parameterOr(module, "gain", 2.0f);
    module.type = "CleanBoost";
    module.parameters = {{"gain", CleanBoost::positionForGain(oldGain)}};
}

bool migrateRoundFuzzAt(Preset& preset, std::size_t first)
{
    auto& modules = preset.modules;
    if (first > modules.size() || modules.size() - first < 2
        || modules[first].type != "Gain" || modules[first + 1].type != "AsymmetricClipper")
        return false;

    const auto& clipper = modules[first + 1];
    const bool early = parameterOr(clipper, "drive", 8.0f) > 8.0f;
    const float center = early ? 0.5f : 0.1f;
    const float maximum = early ? 0.9f : 0.15f;
    const float oldBias = std::clamp(parameterOr(clipper, "bias", center), 0.0f, maximum);
    const float bias = oldBias <= center ? oldBias / (2.0f * center)
                                        : 0.5f + (oldBias - center) / (2.0f * (maximum - center));
    const float fuzz = std::clamp((parameterOr(modules[first], "gain", 6.0f) - 1.0f) / 7.0f, 0.0f, 1.0f);
    modules[first].type = "RoundFuzz";
    modules[first].parameters = {{"fuzz", fuzz}, {"bias", bias}, {"level", 1.0f}};
    modules.erase(modules.begin() + static_cast<std::ptrdiff_t>(first + 1));
    return true;
}

bool migrateGreenSiberianAt(Preset& preset, std::size_t first)
{
    constexpr std::array<const char*, 6> legacy{
        "Gain", "SoftClipper", "GraphicEQ", "SoftClipper", "GraphicEQ", "Gain"
    };
    auto& modules = preset.modules;
    if (first > modules.size() || legacy.size() > modules.size() - first) return false;
    for (std::size_t i = 0; i < legacy.size(); ++i)
        if (modules[first + i].type != legacy[i]) return false;

    const float sustain = std::clamp((parameterOr(modules[first], "gain", 3.0f) - 1.0f) / 7.0f, 0.0f, 1.0f);
    const float oldTone = std::clamp(parameterOr(modules[first + 4], "band3200", -4.0f), -15.0f, 8.0f);
    const float tone = oldTone <= -4.0f ? (oldTone + 15.0f) / 22.0f : 0.5f + (oldTone + 4.0f) / 24.0f;
    const float volume = std::clamp(parameterOr(modules[first + 5], "gain", 0.3f) * 2.0f, 0.0f, 1.0f);
    modules[first].type = "GreenSiberian";
    modules[first].parameters = {{"sustain", sustain}, {"tone", tone}, {"volume", volume}};
    modules.erase(modules.begin() + static_cast<std::ptrdiff_t>(first + 1),
                  modules.begin() + static_cast<std::ptrdiff_t>(first + legacy.size()));
    return true;
}

bool migrateBakersfieldFuzzAt(Preset& preset, std::size_t first)
{
    constexpr std::array<const char*, 5> legacy{"HighPass", "Gain", "AsymmetricClipper", "GraphicEQ", "Gain"};
    auto& modules = preset.modules;
    if (first > modules.size() || legacy.size() > modules.size() - first) return false;
    for (std::size_t i = 0; i < legacy.size(); ++i)
        if (modules[first + i].type != legacy[i]) return false;

    const auto& clipper = modules[first + 2];
    const bool early = parameterOr(clipper, "bias", 0.04f) >= 0.15f;
    const float oldDefault = early ? 0.5f : 0.24f;
    const float oldMax = early ? 3.0f : 0.65f;
    const float oldVolume = std::clamp(parameterOr(modules[first + 4], "gain", oldDefault), 0.0f, oldMax);
    constexpr float defaultVolume = BakersfieldFuzz::kDefaultVolume;
    const float volume = oldVolume <= oldDefault ? (oldVolume / oldDefault) * defaultVolume
        : defaultVolume + (oldVolume - oldDefault) * (1.0f - defaultVolume) / (oldMax - oldDefault);
    const float depth = std::clamp((parameterOr(clipper, "drive", 8.0f) - 1.0f) / 29.0f, 0.0f, 1.0f);
    modules[first].type = "BakersfieldFuzz";
    modules[first].parameters = {{"depth", depth}, {"volume", volume}};
    modules.erase(modules.begin() + static_cast<std::ptrdiff_t>(first + 1),
                  modules.begin() + static_cast<std::ptrdiff_t>(first + legacy.size()));
    return true;
}

void storeParameter(Preset::ModuleState& module, const char* key, float value)
{
    for (auto& [id, current] : module.parameters)
    {
        if (id != key) continue;
        current = value;
        return;
    }
    module.parameters.emplace_back(key, value);
}

void migrateAmpToneStack(Preset& preset, std::size_t first, std::size_t count,
                         const GearLibrary::AmpToneRevision& revision)
{
    // Tweed e os dois Brit clássicos só receberam novos níveis de fábrica.
    if (revision.circuit < AmpToneNetwork::Major) return;
    const auto begin = preset.modules.begin() + static_cast<std::ptrdiff_t>(first);
    const auto end = begin + static_cast<std::ptrdiff_t>(count);
    const auto tone = std::find_if(begin, end, [](const auto& module) { return module.type == "ToneStack"; });
    if (tone == end || parameterOr(*tone, "circuit", 0.0f) >= static_cast<float>(AmpToneNetwork::Major)) return;
    storeParameter(*tone, "circuit", static_cast<float>(revision.circuit));

    // Preserve as posições de Output e as referências do Power Master.
    // O filtro passivo muda a perda de nível, e o Modern passa a excitar
    // menos a potência na regulagem de fábrica.
    if (end - tone < 4 || tone[1].type != "Gain" || tone[2].type != "PowerAmp" || (end - 1)->type != "Gain")
        return;
    auto& output = *(end - 1);
    storeParameter(output, "gain", (parameterOr(output, "gain", revision.previousOutput) / revision.previousOutput)
                                  * revision.output);
    const float center = revision.previousPowerMaster;
    if (center != revision.powerMaster)
    {
        const float saved = parameterOr(tone[1], "gain", center);
        if (saved >= 0.0f && saved <= 2.0f * center)
        {
            const float gain = saved <= center ? (saved / center) * revision.powerMaster
                : std::lerp(revision.powerMaster, 2.0f * center, (saved - center) / center);
            storeParameter(tone[1], "gain", gain);
        }
    }
}

bool migrateBlackfacePreamp(Preset& preset, std::size_t first)
{
    constexpr std::array<const char*, 4> legacy{"HighPass", "Gain", "Preamp", "ToneStack"};
    auto& modules = preset.modules;
    if (first > modules.size() || legacy.size() > modules.size() - first) return false;
    const auto start = modules.begin() + static_cast<std::ptrdiff_t>(first);
    const auto end = start + static_cast<std::ptrdiff_t>(legacy.size());
    if (!std::equal(start, end, legacy.begin(), [](const auto& module, const char* type) { return module.type == type; }))
        return false;

    const float drive = std::clamp(parameterOr(start[2], "drive", 0.8f), 0.1f, 5.0f);
    constexpr float center = BlackfacePreamp::kDefaultVolume;
    const float volume = drive <= 0.8f ? std::lerp(0.0f, center, (drive - 0.1f) / 0.7f)
                                      : std::lerp(center, 1.0f, (drive - 0.8f) / 4.2f);
    const auto& tone = start[3];
    start->parameters = {{"volume", volume}, {"bass", parameterOr(tone, "bass", 0.5f)},
                         {"mid", parameterOr(tone, "mid", 0.5f)}, {"treble", parameterOr(tone, "treble", 0.5f)}};
    start->type = "BlackfacePreamp";
    start->bypassed = std::all_of(start, end, [](const auto& module) { return module.bypassed; });
    modules.erase(start + 1, end);
    return true;
}

void migrateLegacyRig(Preset& preset)
{
    const auto needsOrderedMigration = [](const std::string& id) {
        return id == "stomp.clean-boost" || id == "stomp.round-fuzz" || id == "stomp.green-siberian"
            || id == "stomp.bakersfield-fuzz";
    };
    const auto* ampRevision = GearLibrary::ampToneRevision(preset.rig.amp);
    const bool migrateAmp = ampRevision && ampRevision->circuit >= AmpToneNetwork::Major;
    const bool migrateBlackface = preset.rig.amp == "amp.american-clean";
    if (!migrateAmp && !migrateBlackface && std::none_of(preset.rig.stomps.begin(), preset.rig.stomps.end(), needsOrderedMigration))
        return;

    // As receitas antigas usam módulos genéricos. Use a ordem do rig
    // para identificar só os pedais que precisam ser atualizados.
    const GearLibrary library;
    std::size_t first = 0;
    for (const std::string& id : preset.rig.stomps)
    {
        const auto* model = library.find(id);
        if (model == nullptr || model->category != GearCategory::Stomp
            || model->modules.size() > preset.modules.size() - first)
            return;

        if (id == "stomp.clean-boost") migrateCleanBoost(preset.modules[first]);
        if (id == "stomp.round-fuzz") migrateRoundFuzzAt(preset, first);
        if (id == "stomp.green-siberian") migrateGreenSiberianAt(preset, first);
        if (id == "stomp.bakersfield-fuzz") migrateBakersfieldFuzzAt(preset, first);
        for (std::size_t i = 0; i < model->modules.size(); ++i)
            if (preset.modules[first + i].type != model->modules[i].type)
                return;
        first += model->modules.size();
    }

    if (migrateBlackface) migrateBlackfacePreamp(preset, first);
    else if (migrateAmp)
    {
        const auto* model = library.find(preset.rig.amp);
        if (model && model->modules.size() <= preset.modules.size() - first)
            migrateAmpToneStack(preset, first, model->modules.size(), *ampRevision);
    }
}

void migrateEquipment(Preset& preset)
{
    if (!preset.chainItems.empty())
    {
        std::size_t first = 0;
        for (auto& item : preset.chainItems)
        {
            if (first > preset.modules.size() || item.moduleCount > preset.modules.size() - first)
                return;
            if (item.gearId == "stomp.black-rodent" && item.moduleCount == 5
                && migrateBlackRodentAt(preset, first))
                item.moduleCount = 3;
            if (item.gearId == "stomp.orange-turbo" && item.moduleCount == 5
                && migrateOrangeTurboAt(preset, first))
                item.moduleCount = 1;
            if (item.gearId == "stomp.yellow-drive" && item.moduleCount == 2)
                migrateYellowDriveAt(preset, first);
            if (item.gearId == "stomp.clean-boost" && item.moduleCount == 1)
                migrateCleanBoost(preset.modules[first]);
            if (item.gearId == "stomp.round-fuzz" && item.moduleCount == 2
                && migrateRoundFuzzAt(preset, first))
                item.moduleCount = 1;
            if (item.gearId == "stomp.green-siberian" && item.moduleCount == 6
                && migrateGreenSiberianAt(preset, first))
                item.moduleCount = 1;
            if (item.gearId == "stomp.bakersfield-fuzz" && item.moduleCount == 5
                && migrateBakersfieldFuzzAt(preset, first))
                item.moduleCount = 1;
            if (item.gearId == "amp.american-clean" && item.moduleCount >= 4
                && migrateBlackfacePreamp(preset, first))
                item.moduleCount -= 3;
            if (const auto* revision = GearLibrary::ampToneRevision(item.gearId))
                migrateAmpToneStack(preset, first, item.moduleCount, *revision);
            first += item.moduleCount;
        }
        return;
    }

    // Nos rigs antigos, converta até o número de pedais identificado no rig.
    auto rodents = std::count(preset.rig.stomps.begin(), preset.rig.stomps.end(), "stomp.black-rodent");
    auto turbos = std::count(preset.rig.stomps.begin(), preset.rig.stomps.end(), "stomp.orange-turbo");
    auto yellows = std::count(preset.rig.stomps.begin(), preset.rig.stomps.end(), "stomp.yellow-drive");
    for (std::size_t first = 0; first < preset.modules.size() && (rodents > 0 || turbos > 0 || yellows > 0);)
    {
        if (preset.modules[first].type == "RodentDrive" && rodents > 0)
            --rodents;
        else if (preset.modules[first].type == "OrangeTurbo" && turbos > 0)
            --turbos;
        else if (preset.modules[first].type == "YellowDrive" && yellows > 0)
            --yellows;
        else if (rodents > 0 && migrateBlackRodentAt(preset, first))
            --rodents;
        else if (turbos > 0 && migrateOrangeTurboAt(preset, first))
            --turbos;
        else if (yellows > 0 && migrateYellowDriveAt(preset, first))
            --yellows;
        ++first;
    }
    migrateLegacyRig(preset);
}
}

namespace
{
// Um loop cabe nos itens seguintes, não se aninha e só existe a partir do
// formato 2. A divisão dos módulos é conferida por quem conhece as receitas.
void validateLoops(const Preset& preset)
{
    const auto& items = preset.chainItems;
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        if (items[i].loopItems == 0) continue;
        if (preset.sourceFormat < 2) throw std::runtime_error("loop de efeitos exige o formato 2");
        if (items[i].loopItems > items.size() - i - 1) throw std::runtime_error("loop de efeitos maior que a cadeia");
        for (std::size_t k = 1; k <= items[i].loopItems; ++k)
            if (items[i + k].loopItems > 0) throw std::runtime_error("loop de efeitos dentro de outro loop");
        i += items[i].loopItems;
    }
}

void validateScenes(const Preset& preset)
{
    if (!scene::validOutput(preset.outputDb)) throw std::runtime_error("saida invalida");
    std::array<bool, 128> used{};
    for (const auto& entry : preset.scenes)
    {
        if (!entry) continue;
        if (!scene::validSettings(*entry) || entry->slots.size() != preset.modules.size())
            throw std::runtime_error("cena invalida");
        if (entry->midiProgram >= 0)
        {
            if (used[entry->midiProgram]) throw std::runtime_error("programa MIDI repetido");
            used[entry->midiProgram] = true;
        }
        for (std::size_t i = 0; i < entry->slots.size(); ++i)
        {
            const auto& slot = entry->slots[i];
            if (slot.type != preset.modules[i].type ||
                (slot.solo && slot.type != "Split" && slot.type != "Branch"))
                throw std::runtime_error("modulo incompatível na cena");
            for (const auto& [id, value] : slot.parameters)
                if (id.empty() || !std::isfinite(value)) throw std::runtime_error("parametro invalido na cena");
        }
    }
}
}

namespace preset
{
std::string serialize(const Preset& p)
{
    validateScenes(p);
    std::ostringstream out;

    // max_digits10 (9, para float) é o número de dígitos que garante ida e
    // volta exata — menos que isso arriscaria o preset carregar com um
    // parâmetro ligeiramente diferente do que foi salvo.
    out << std::setprecision(9);

    out << "preset " << p.name << '\n';
    out << "format " << kFormat << '\n';

    if (p.outputDb != 0) out << "output " << p.outputDb << '\n';

    // O rig vem antes dos módulos: é um rótulo sobre a cadeia inteira, não
    // sobre um módulo — ver Preset::rig.
    for (const std::string& id : p.rig.stomps)
        out << "rig stomp " << id << '\n';
    if (!p.rig.amp.empty())
        out << "rig amp " << p.rig.amp << '\n';
    if (!p.rig.cabinet.empty())
        out << "rig cab " << p.rig.cabinet << '\n';
    for (const std::string& id : p.rig.rack)
        out << "rig rack " << id << '\n';

    // gearId "-" representa um módulo cru, sem modelo no catálogo.
    for (const Preset::ChainItemState& item : p.chainItems)
    {
        out << "item " << (item.gearId.empty() ? "-" : item.gearId) << ' ' << item.moduleCount;
        if (item.loopItems > 0) out << " loop " << item.loopItems;
        out << '\n';
    }

    for (const Preset::ModuleState& state : p.modules)
    {
        out << "module " << state.type << ' ' << (state.bypassed ? 1 : 0) << '\n';

        if (state.solo) out << "solo\n";
        if (!state.irPath.empty())
            out << "ir " << state.irPath << '\n';
        if (!state.secondIrPath.empty())
            out << "ir2 " << state.secondIrPath << '\n';
        if (!state.modelPath.empty())
            out << "model " << state.modelPath << '\n';
        if (state.oversampling != 0)
            out << "oversampling " << state.oversampling << '\n';

        for (const auto& [id, value] : state.parameters)
            out << "param " << id << ' ' << value << '\n';
    }

    for (std::size_t i = 0; i < p.scenes.size(); ++i)
    {
        if (!p.scenes[i]) continue;
        const auto& scene = *p.scenes[i];
        out << "scene " << i << ' ' << scene.color << ' ' << scene.transitionMs << ' '
            << scene.midiProgram << ' ' << scene.outputDb << ' ' << std::quoted(scene.name) << '\n';
        for (const auto& slot : scene.slots)
        {
            out << "slot " << slot.type << ' ' << slot.bypassed << ' ' << slot.solo;
            for (const auto& [id, value] : slot.parameters) out << ' ' << id << ' ' << value;
            out << '\n';
        }
        out << "endScene\n";
    }
    return out.str();
}

Preset deserialize(const std::string& text)
{
    Preset result;
    std::istringstream in(text);
    std::string line;

    // Aponta para o último módulo acrescentado em result.modules, para que
    // as linhas "param"/"ir" seguintes saibam a quem pertencem. Só é lido
    // logo após um push_back, nunca atravessando um — por isso continua
    // válido mesmo com o vector realocando por baixo.
    Preset::ModuleState* current = nullptr;

    Scene* active = nullptr;
    int format = 0;
    while (std::getline(in, line))
    {
        const std::string trimmed = trim(line);

        if (trimmed.empty() || trimmed[0] == '#')
            continue;

        std::istringstream lineStream(trimmed);
        std::string keyword;
        lineStream >> keyword;

        if (active)
        {
            if (keyword == "endScene" && (lineStream >> std::ws).eof())
            {
                active = nullptr;
                continue;
            }
            Scene::Slot slot;
            if (keyword != "slot" || !(lineStream >> slot.type >> slot.bypassed >> slot.solo))
                throw std::runtime_error("slot de cena invalido");
            while (!(lineStream >> std::ws).eof())
            {
                std::string id;
                float value;
                if (!(lineStream >> id >> value)) throw std::runtime_error("parametro de cena invalido");
                slot.parameters.emplace_back(id, value);
            }
            active->slots.push_back(std::move(slot));
        }
        else if (keyword == "scene")
        {
            std::size_t index;
            Scene entry;
            if (!(lineStream >> index >> entry.color >> entry.transitionMs >> entry.midiProgram
                >> entry.outputDb >> std::quoted(entry.name)) || !(lineStream >> std::ws).eof()
                || index >= result.scenes.size() || result.scenes[index])
                throw std::runtime_error("cabecalho de cena invalido");
            active = &result.scenes[index].emplace(std::move(entry));
            current = nullptr;
        }
        else if (keyword == "format")
        {
            if (format != 0 || !(lineStream >> format) || !(lineStream >> std::ws).eof() || format < 1)
                throw std::runtime_error("preset malformado: versao de formato invalida");
            if (format > kFormat)
                throw std::runtime_error("preset no formato " + std::to_string(format)
                                         + ", mais novo que este IbiFX (formato " + std::to_string(kFormat)
                                         + "); atualize o IbiFX para abri-lo");
        }
        else if (keyword == "output")
        {
            if (!(lineStream >> result.outputDb) || !(lineStream >> std::ws).eof())
                throw std::runtime_error("saida invalida");
        }
        else if (keyword == "solo")
        {
            if (!current || (current->type != "Split" && current->type != "Branch")
                || !(lineStream >> std::ws).eof())
                throw std::runtime_error("solo fora do mixer");
            current->solo = true;
        }
        else if (keyword == "preset")
        {
            std::string rest;
            std::getline(lineStream, rest);
            result.name = trim(rest);
        }
        else if (keyword == "rig")
        {
            std::string slot;
            std::string id;

            if (!(lineStream >> slot >> id))
                throw std::runtime_error("preset malformado: 'rig' precisa de posicao e id");

            if (slot == "stomp")
                result.rig.stomps.push_back(id);
            else if (slot == "amp")
                result.rig.amp = id;
            else if (slot == "cab")
                result.rig.cabinet = id;
            else if (slot == "rack")
                result.rig.rack.push_back(id);
            else
                throw std::runtime_error("preset malformado: posicao de rig desconhecida '" + slot + "'");
        }
        else if (keyword == "module")
        {
            std::string type;
            int bypassed = 0;

            if (!(lineStream >> type >> bypassed))
                throw std::runtime_error("preset malformado: 'module' precisa de tipo e bypass (0/1)");

            Preset::ModuleState state;
            state.type = type;
            state.bypassed = (bypassed != 0);
            result.modules.push_back(std::move(state));
            current = &result.modules.back();
        }
        else if (keyword == "item")
        {
            std::string gearId;
            std::size_t moduleCount = 0;

            if (!(lineStream >> gearId >> moduleCount) || moduleCount == 0)
                throw std::runtime_error("preset malformado: 'item' precisa de id e quantidade positiva");

            Preset::ChainItemState item;
            item.gearId = gearId == "-" ? std::string{} : gearId;
            item.moduleCount = moduleCount;
            std::string word;
            if (lineStream >> word)
            {
                if (word != "loop" || !(lineStream >> item.loopItems) || item.loopItems == 0)
                    throw std::runtime_error("preset malformado: 'item' com loop invalido");
            }
            if (!(lineStream >> std::ws).eof())
                throw std::runtime_error("preset malformado: 'item' com campos a mais");
            result.chainItems.push_back(std::move(item));
        }
        else if (keyword == "ir")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'ir' antes de qualquer 'module'");

            std::string rest;
            std::getline(lineStream, rest);
            current->irPath = trim(rest);
        }
        else if (keyword == "ir2")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'ir2' antes de qualquer 'module'");

            std::string rest;
            std::getline(lineStream, rest);
            current->secondIrPath = trim(rest);
        }
        else if (keyword == "model")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'model' antes de qualquer 'module'");

            std::string rest;
            std::getline(lineStream, rest);
            current->modelPath = trim(rest);
        }
        else if (keyword == "oversampling")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'oversampling' antes de qualquer 'module'");
            int factor = 0;
            if (!(lineStream >> factor) || !(lineStream >> std::ws).eof() || !Oversampler::validFactor(factor))
                throw std::runtime_error("preset malformado: 'oversampling' aceita 1, 2, 4 ou 8");
            current->oversampling = factor;
        }
        else if (keyword == "param")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'param' antes de qualquer 'module'");

            std::string id;
            float value = 0.0f;

            if (!(lineStream >> id >> value))
                throw std::runtime_error("preset malformado: 'param' precisa de id e valor");

            current->parameters.emplace_back(id, value);
        }
        else
        {
            throw std::runtime_error("preset malformado: linha desconhecida '" + trimmed + "'");
        }
    }

    if (active) throw std::runtime_error("cena sem fechamento");
    result.sourceFormat = format == 0 ? 1 : format;
    validateLoops(result);
    // As migrações deduzem receitas antigas pela estrutura. Um arquivo que já
    // declara o formato atual foi gravado com as receitas atuais.
    if (result.sourceFormat < 2) migrateEquipment(result);
    validateScenes(result);
    preset::completeScenes(result);
    return result;
}
}
