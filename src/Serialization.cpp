#include "Serialization.h"

#include "AmpToneNetwork.h"
#include "BakersfieldFuzz.h"
#include "BlackfacePreamp.h"
#include "CleanBoost.h"
#include "GearLibrary.h"
#include "IronClamp.h"
#include "OrangeSqueeze.h"
#include "Oversampler.h"
#include "Preamp.h"
#include "ScreamerDrive.h"
#include "ScreamerTone.h"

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

// As variantes do Green Screamer viraram uma só receita: HighPass de DC,
// ScreamerDrive, ScreamerTone e Gain. Drive: o padrão antigo 4 vai ao
// padrão 0,25 e os extremos aos extremos. Tone: a posição em que o pedal
// inteiro, em sinal fraco, mantém o mesmo corte de 4 kHz contra 220 Hz.
// Level: compensa a diferença de RMS medida com a frase DI nos padrões
// (tools/screamer_merge_audit.cpp).
constexpr float kAsymmetricScreamerLevel = 0.1900f;
constexpr float kSymmetricScreamerLevel = 0.3910f;

bool isGreenScreamer(const std::string& id)
{
    return id == "stomp.green-screamer" || id == "stomp.green-screamer-symmetric"
        || id == "stomp.green-screamer-808" || id == "stomp.green-screamer-808-circuit";
}

// Diferença em dB entre 4 kHz e 220 Hz num filtro RC de um polo.
double onePoleTilt(double cutoff, bool highPass)
{
    const auto db = [&](double hz) {
        const double r = (hz / cutoff) * (hz / cutoff);
        return 10.0 * std::log10(highPass ? r / (1.0 + r) : 1.0 / (1.0 + r));
    };
    return db(4000.0) - db(220.0);
}

double driveTilt(double drive)
{
    return ScreamerDrive::smallSignalDb(drive, 4000.0) - ScreamerDrive::smallSignalDb(drive, 220.0);
}

bool migrateGreenScreamerAt(Preset& preset, std::size_t first)
{
    auto& modules = preset.modules;
    if (first > modules.size() || modules.size() - first < 4 || modules[first].type != "HighPass"
        || modules[first + 3].type != "Gain")
        return false;
    auto& lowCut = modules[first];
    auto& drive = modules[first + 1];
    auto& tone = modules[first + 2];
    auto& level = modules[first + 3];
    const bool clipper = drive.type == "AsymmetricClipper";
    if ((!clipper && drive.type != "ScreamerDrive") || (tone.type != "LowPass" && tone.type != "ScreamerTone"))
        return false;

    float position = parameterOr(drive, "drive", 0.25f);
    if (clipper)
    {
        const float old = std::clamp(parameterOr(drive, "drive", 4.0f), 0.5f, 12.0f);
        position = old <= 4.0f ? 0.25f * (old - 0.5f) / 3.5f : 0.25f + 0.75f * (old - 4.0f) / 8.0f;
    }
    if (tone.type == "LowPass")
    {
        constexpr float dcBlock = 20.0f;
        const double oldTilt = onePoleTilt(std::clamp(parameterOr(lowCut, "frequency", dcBlock), 20.0f, 900.0f), true)
                             + onePoleTilt(std::clamp(parameterOr(tone, "frequency", 3000.0f), 500.0f, 8000.0f), false)
                             + (clipper ? 0.0 : driveTilt(position));
        const double toneTilt = oldTilt - onePoleTilt(dcBlock, true) - driveTilt(position);
        tone.type = "ScreamerTone";
        tone.parameters = {{"tone", ScreamerTone::positionForTrebleCut(toneTilt)}};
        lowCut.parameters = {{"frequency", dcBlock}};
    }
    if (clipper)
    {
        const float scale = std::abs(parameterOr(drive, "bias", 0.15f)) > 0.075f ? kAsymmetricScreamerLevel
                                                                                 : kSymmetricScreamerLevel;
        drive.type = "ScreamerDrive";
        drive.parameters = {{"drive", position}};
        lowCut.parameters = {{"frequency", 20.0f}};
        level.parameters = {{"gain", std::clamp(parameterOr(level, "gain", 1.2f) * scale, 0.0f, 3.0f)}};
    }
    return true;
}

// O Analog Echo trocou o Delay digital pelo AnalogEcho, com os mesmos
// parâmetros. O tempo fica na faixa de 20 a 600 ms.
void migrateAnalogEcho(Preset::ModuleState& module)
{
    if (module.type != "Delay") return;
    module.type = "AnalogEcho";
    for (auto& [id, value] : module.parameters)
        if (id == "time") value = std::clamp(value, 0.02f, 0.6f);
}

// O Chapel Reverb e o Spring Room deixaram o Reverb compartilhado com os
// racks: o primeiro virou o HallReverb e o segundo o SpringReverb, com os
// mesmos parâmetros.
void migrateStompReverb(Preset::ModuleState& module, const char* type)
{
    if (module.type == "Reverb") module.type = type;
}

void migrateCleanBoost(Preset::ModuleState& module)
{
    if (module.type != "Gain") return;
    const float oldGain = parameterOr(module, "gain", 2.0f);
    module.type = "CleanBoost";
    module.parameters = {{"gain", CleanBoost::positionForGain(oldGain)}};
}

bool migrateOrangeSqueezeAt(Preset& preset, std::size_t first)
{
    constexpr std::array<const char*, 3> legacy{"Gain", "Compressor", "Gain"};
    auto& modules = preset.modules;
    if (first > modules.size() || legacy.size() > modules.size() - first) return false;
    for (std::size_t i = 0; i < legacy.size(); ++i)
        if (modules[first + i].type != legacy[i]) return false;

    // Sensitivity: o padrão antigo 2 vai ao centro e os extremos 1 e 6 aos
    // extremos. Output: preserva o nível relativo ao padrão antigo 3.
    const float oldSensitivity = std::clamp(parameterOr(modules[first], "gain", 2.0f), 1.0f, 6.0f);
    const float sensitivity = oldSensitivity <= 2.0f ? (oldSensitivity - 1.0f) * 0.5f
                                                     : 0.5f + (oldSensitivity - 2.0f) / 8.0f;
    const float oldOutput = std::clamp(parameterOr(modules[first + 2], "gain", 3.0f), 0.0f, 8.0f);
    const float output = OrangeSqueeze::outputPositionForRatio(oldOutput / 3.0);
    modules[first].type = "OrangeSqueeze";
    modules[first].parameters = {{"sensitivity", sensitivity}, {"output", output}};
    modules.erase(modules.begin() + static_cast<std::ptrdiff_t>(first + 1),
                  modules.begin() + static_cast<std::ptrdiff_t>(first + legacy.size()));
    return true;
}

bool migrateIronClampAt(Preset& preset, std::size_t first)
{
    constexpr std::array<const char*, 3> legacy{"Gain", "Compressor", "Gain"};
    auto& modules = preset.modules;
    if (first > modules.size() || legacy.size() > modules.size() - first) return false;
    for (std::size_t i = 0; i < legacy.size(); ++i)
        if (modules[first + i].type != legacy[i]) return false;

    const auto positions = IronClamp::fromLegacy(parameterOr(modules[first], "gain", 2.0f),
                                                 parameterOr(modules[first + 1], "mix", 0.9f),
                                                 parameterOr(modules[first + 2], "gain", 3.0f));
    modules[first].type = "IronClamp";
    modules[first].parameters = {{"sensitivity", positions.sensitivity}, {"blend", positions.blend},
                                 {"output", positions.output}};
    modules.erase(modules.begin() + static_cast<std::ptrdiff_t>(first + 1),
                  modules.begin() + static_cast<std::ptrdiff_t>(first + legacy.size()));
    return true;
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

// O Wah trocou o Q (resonance) pelo Depth do WH-10. O Q antigo padrão 3
// vai ao Depth padrão, e os extremos 1,5 e 10 aos extremos de 6 e 12 dB.
void migrateWahModules(Preset& preset)
{
    for (auto& module : preset.modules)
    {
        if (module.type != "Wah") continue;
        const bool legacy = std::any_of(module.parameters.begin(), module.parameters.end(),
                                        [](const auto& p) { return p.first == "resonance"; });
        if (!legacy) continue;
        const float q = std::clamp(parameterOr(module, "resonance", 3.0f), 1.5f, 10.0f);
        const float depth = q <= 3.0f ? 6.0f + 3.0f * (q - 1.5f) / 1.5f : 9.0f + 3.0f * (q - 3.0f) / 7.0f;
        module.parameters = {{"position", parameterOr(module, "position", 0.5f)}, {"depth", depth}, {"range", 0.0f}};
    }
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
            || id == "stomp.bakersfield-fuzz" || id == "stomp.orange-squeeze"
            || id == "stomp.iron-clamp" || id == "stomp.analog-echo" || isGreenScreamer(id)
            || id == "stomp.chapel-reverb" || id == "stomp.spring-room";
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
    for (std::string& id : preset.rig.stomps)
    {
        if (isGreenScreamer(id) && migrateGreenScreamerAt(preset, first)) id = "stomp.green-screamer";
        const auto* model = library.find(id);
        if (model == nullptr || model->category != GearCategory::Stomp
            || model->modules.size() > preset.modules.size() - first)
            return;

        if (id == "stomp.clean-boost") migrateCleanBoost(preset.modules[first]);
        if (id == "stomp.round-fuzz") migrateRoundFuzzAt(preset, first);
        if (id == "stomp.green-siberian") migrateGreenSiberianAt(preset, first);
        if (id == "stomp.bakersfield-fuzz") migrateBakersfieldFuzzAt(preset, first);
        if (id == "stomp.orange-squeeze") migrateOrangeSqueezeAt(preset, first);
        if (id == "stomp.iron-clamp") migrateIronClampAt(preset, first);
        if (id == "stomp.analog-echo") migrateAnalogEcho(preset.modules[first]);
        if (id == "stomp.chapel-reverb") migrateStompReverb(preset.modules[first], "HallReverb");
        if (id == "stomp.spring-room") migrateStompReverb(preset.modules[first], "SpringReverb");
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

using Parameters = std::vector<std::pair<std::string, float>>;

float valueIn(const Parameters& parameters, const std::string& key, float fallback)
{
    for (const auto& [id, value] : parameters)
        if (id == key && std::isfinite(value)) return value;
    return fallback;
}

void storeIn(Parameters& parameters, const std::string& key, float value)
{
    for (auto& [id, current] : parameters)
        if (id == key) { current = value; return; }
    parameters.emplace_back(key, value);
}

// O Drive antigo multiplicava os três estágios. O knob novo atenua só antes
// do segundo: a posição convertida é a que dá o mesmo ganho total. Fora do
// ajuste de fábrica, muda um pouco em qual estágio a saturação acontece.
void migrateGain(Parameters& parameters, const Parameters& module, const GearLibrary::AmpFeel& feel)
{
    const auto saved = [&](const char* id) { return valueIn(parameters, id, valueIn(module, id, 1.0f)); };
    const auto total = [](float drive, float stage2, float stage3) { return drive * drive * drive * stage2 * stage3; };
    const float before = total(saved("drive"), saved("stage2"), saved("stage3"));
    storeIn(parameters, "gain", Preamp::gainPosition(before / total(feel.drive, feel.stage2, feel.stage3)));
    storeIn(parameters, "drive", feel.drive);
    storeIn(parameters, "stage2", feel.stage2);
    storeIn(parameters, "stage3", feel.stage3);
}

// O Sag de fábrica antigo vira o novo; acima e abaixo dele, na proporção.
void migrateSag(Parameters& parameters, const Parameters& module, const GearLibrary::AmpFeel& feel)
{
    const float sag = std::clamp(valueIn(parameters, "sag", valueIn(module, "sag", 0.3f)), 0.0f, 1.0f);
    const float center = feel.previousSag;
    storeIn(parameters, "sag", sag <= center ? feel.sag * sag / center
                                             : std::lerp(feel.sag, 1.0f, (sag - center) / (1.0f - center)));
    storeIn(parameters, "sagLoad", feel.sagLoad);
    storeIn(parameters, "sagTime", feel.sagTimeMs);
}

// Um módulo do amp e a posição dele em cada cena guardada.
void migrateFeelAt(Preset& preset, std::size_t index, const GearLibrary::AmpFeel& feel)
{
    if (index >= preset.modules.size()) return;
    auto& module = preset.modules[index];
    const bool gain = module.type == "Preamp" && feel.drive > 0.0f;
    if (!gain && module.type != "PowerAmp") return;
    // Já convertido: um arquivo montado à mão com os parâmetros novos.
    if (valueIn(module.parameters, gain ? "gain" : "sagLoad", -1.0f) >= 0.0f) return;

    const Parameters before = module.parameters;
    const auto convert = [&](Parameters& parameters) {
        if (gain) migrateGain(parameters, before, feel);
        else migrateSag(parameters, before, feel);
    };
    const auto everywhere = [&preset](std::size_t at, const auto& change) {
        change(preset.modules[at].parameters);
        for (auto& entry : preset.scenes)
            if (entry && at < entry->slots.size() && entry->slots[at].type == preset.modules[at].type)
                change(entry->slots[at].parameters);
    };
    everywhere(index, convert);
    if (gain) return;

    // O Output é o primeiro Gain depois da potência.
    for (std::size_t at = index + 1; at < preset.modules.size() && at <= index + 2; ++at)
    {
        if (preset.modules[at].type != "Gain") continue;
        const Parameters output = preset.modules[at].parameters;
        everywhere(at, [&](Parameters& parameters) {
            storeIn(parameters, "gain", valueIn(parameters, "gain", valueIn(output, "gain", 1.0f)) * feel.level);
        });
        return;
    }
}

// Chama visit(id do amp, primeiro módulo, quantos módulos) para cada amp do
// preset. Módulos soltos, sem um amp do catálogo que os identifique, ficam
// como estão.
template <typename Visit>
void forEachAmp(Preset& preset, Visit&& visit)
{
    if (preset.chainItems.empty())
    {
        // Um rig antigo tem um amp só, e nenhum pedal usa os módulos dele.
        visit(preset.rig.amp, std::size_t{0}, preset.modules.size());
        return;
    }
    const auto& items = preset.chainItems;
    std::size_t first = 0;
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        // Os efeitos do loop ficam entre o pré e a potência do amp.
        std::size_t count = items[i].moduleCount;
        const std::size_t loop = std::min(items[i].loopItems, items.size() - i - 1);
        for (std::size_t k = 1; k <= loop; ++k) count += items[i + k].moduleCount;
        visit(items[i].gearId, first, std::min(count, preset.modules.size() - std::min(first, preset.modules.size())));
        first += count;
        i += loop;
    }
}

// Presets até o formato 4: Gain e Sag.
void migrateAmpFeel(Preset& preset)
{
    forEachAmp(preset, [&preset](const std::string& id, std::size_t first, std::size_t count) {
        if (const auto* feel = GearLibrary::ampFeel(id))
            for (std::size_t m = 0; m < count; ++m) migrateFeelAt(preset, first + m, *feel);
    });
}

// makeupDb nas posições abaixo, como ganho.
float makeupAt(const std::array<float, 5>& makeupDb, float gain)
{
    constexpr std::array<float, 5> positions{0.1f, 0.25f, 0.5f, 0.75f, 1.0f};
    std::size_t k = 0;
    while (k + 2 < positions.size() && gain > positions[k + 1]) ++k;
    const float t = std::clamp((gain - positions[k]) / (positions[k + 1] - positions[k]), 0.0f, 1.0f);
    return std::pow(10.0f, std::lerp(makeupDb[k], makeupDb[k + 1], t) / 20.0f);
}

// Posição do Gain novo com a sujeira do antigo: 0 e 1 não mudam.
float circuitGain(float gainAtHalf, float gain)
{
    return gain <= 0.5f ? 2.0f * gain * gainAtHalf : std::lerp(gainAtHalf, 1.0f, 2.0f * gain - 1.0f);
}

// Plexi, 800, Brit 200, Chime 30 e Tweed com o Preamp genérico passam ao
// BritPreamp, e o Modern ao ModernPreamp, no canal que soa como o antigo.
// Os outros knobs ficam na mesma proporção do valor de fábrica.
void migrateBritPreamp(Preset& preset)
{
    forEachAmp(preset, [&preset](const std::string& id, std::size_t first, std::size_t count) {
        const auto* voice = GearLibrary::britVoicing(id);
        if (!voice) return;
        auto& modules = preset.modules;
        std::size_t pre = first;
        while (pre < first + count && modules[pre].type != "Preamp") ++pre;
        std::size_t power = pre;
        while (power < first + count && modules[power].type != "PowerAmp") ++power;
        // No Chime 30, o High Cut fica entre a potência e o Output.
        std::size_t out = power + 1;
        if (out < modules.size() && modules[out].type == "LowPass") ++out;
        if (power >= first + count || pre < first + 2 || modules[pre - 1].type != "Gain"
            || modules[pre - 2].type != "HighPass" || modules[power - 1].type != "Gain"
            || out >= modules.size() || modules[out].type != "Gain")
            return;

        const auto scale = [&](std::size_t at, const char* key, float previous, float now) {
            const float saved = valueIn(modules[at].parameters, key, previous);
            const auto change = [&](Parameters& parameters) {
                storeIn(parameters, key, valueIn(parameters, key, saved) * now / previous);
            };
            change(modules[at].parameters);
            for (auto& entry : preset.scenes)
                if (entry && at < entry->slots.size()) change(entry->slots[at].parameters);
        };
        scale(pre - 2, "frequency", voice->previousHighPass, GearLibrary::kBritHighPass);
        scale(pre - 1, "gain", voice->previousInput, voice->input);
        scale(power - 1, "gain", voice->previousPowerMaster, voice->powerMaster);
        scale(power, "drive", voice->previousPowerDrive, voice->powerDrive);
        const float gain = valueIn(modules[pre].parameters, "gain", 0.5f);
        const float savedOutput = valueIn(modules[out].parameters, "gain", voice->previousOutput);
        const auto level = [&](Parameters& output, const Parameters& preamp) {
            storeIn(output, "gain", valueIn(output, "gain", savedOutput) * voice->output / voice->previousOutput
                                        * makeupAt(voice->makeupDb, valueIn(preamp, "gain", gain)));
        };
        level(modules[out].parameters, modules[pre].parameters);
        for (auto& entry : preset.scenes)
            if (entry && out < entry->slots.size())
                level(entry->slots[out].parameters, entry->slots[pre].parameters);

        const auto replace = [&](std::string& type, Parameters& parameters) {
            const bool modern = id == "amp.modern-hi-gain";
            parameters = {{"gain", circuitGain(voice->gainAtHalf, valueIn(parameters, "gain", gain))},
                          {modern ? "channel" : "circuit", voice->circuit}};
            type = modern ? "ModernPreamp" : "BritPreamp";
        };
        for (auto& entry : preset.scenes)
            if (entry && pre < entry->slots.size()) replace(entry->slots[pre].type, entry->slots[pre].parameters);
        replace(modules[pre].type, modules[pre].parameters);
    });
}

// O Brit Silver de um canal só passa ao JubileePreamp no Lead, com o Gain na
// posição de sujeira parecida e o Output compensado. Quem mexeu à mão num módulo
// sem botão fica como está.
void migrateJubileePreamp(Preset& preset)
{
    forEachAmp(preset, [&preset](const std::string& id, std::size_t first, std::size_t count) {
        auto& modules = preset.modules;
        const auto typeAt = [&](std::size_t at, const char* type) { return modules[at].type == type; };
        if (id != "amp.brit-silver") return;
        std::size_t pre = first;
        while (pre < first + count && !typeAt(pre, "Preamp")) ++pre;
        if (pre < first + 2 || pre + 1 >= first + count || !typeAt(pre - 2, "HighPass") || !typeAt(pre - 1, "Gain")
            || !typeAt(pre + 1, "AsymmetricClipper"))
            return;

        const auto& feel = *GearLibrary::ampFeel(id);
        struct Fixed { std::size_t at; const char* key; float value; };
        const std::array<Fixed, 8> factory{{{pre - 2, "frequency", 100.0f}, {pre - 1, "gain", 2.0f},
                                            {pre, "drive", feel.drive}, {pre, "stage2", feel.stage2},
                                            {pre, "stage3", feel.stage3}, {pre, "interstage", 8000.0f},
                                            {pre + 1, "drive", 3.0f}, {pre + 1, "bias", 0.25f}}};
        const auto same = [&](std::size_t at, const Parameters& parameters) {
            return std::all_of(factory.begin(), factory.end(), [&](const Fixed& fixed) {
                return fixed.at != at || std::fabs(valueIn(parameters, fixed.key, fixed.value) - fixed.value)
                                             <= 1e-3f * fixed.value;
            });
        };
        for (std::size_t at = pre - 2; at <= pre + 1; ++at)
        {
            if (!same(at, modules[at].parameters)) return;
            for (const auto& entry : preset.scenes)
                if (entry && at < entry->slots.size() && !same(at, entry->slots[at].parameters)) return;
        }

        // Mesma sujeira e mesmo volume percebido do pré antigo, por medição.
        constexpr float kGainAtHalf = 0.25f;
        constexpr std::array<float, 5> kMakeupDb{-6.2f, -2.4f, -0.1f, 0.5f, 1.5f};
        const float gain = valueIn(modules[pre].parameters, "gain", 0.5f);
        std::size_t out = pre;
        while (out < first + count && !typeAt(out, "PowerAmp")) ++out;
        if (++out >= first + count || !typeAt(out, "Gain")) return;
        const float savedOutput = valueIn(modules[out].parameters, "gain", 1.0f);
        const auto level = [&](Parameters& output, const Parameters& preamp) {
            storeIn(output, "gain", valueIn(output, "gain", savedOutput)
                                        * makeupAt(kMakeupDb, valueIn(preamp, "gain", gain)));
        };
        level(modules[out].parameters, modules[pre].parameters);
        for (auto& entry : preset.scenes)
            if (entry && out < entry->slots.size()) level(entry->slots[out].parameters, entry->slots[pre].parameters);

        const auto replace = [&](std::size_t at, std::string& type, Parameters& parameters) {
            type = at == pre ? "JubileePreamp" : "Gain";
            if (at == pre) parameters = {{"gain", circuitGain(kGainAtHalf, valueIn(parameters, "gain", gain))},
                                          {"channel", 0.0f}, {"lead", 0.5f}};
            else parameters = {{"gain", 1.0f}};
        };
        for (std::size_t at = pre - 2; at <= pre + 1; ++at)
        {
            for (auto& entry : preset.scenes)
                if (entry && at < entry->slots.size()) replace(at, entry->slots[at].type, entry->slots[at].parameters);
            replace(at, modules[at].type, modules[at].parameters);
        }
    });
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
            if (isGreenScreamer(item.gearId) && item.moduleCount == 4 && migrateGreenScreamerAt(preset, first))
                item.gearId = "stomp.green-screamer";
            if (item.gearId == "stomp.yellow-drive" && item.moduleCount == 2)
                migrateYellowDriveAt(preset, first);
            if (item.gearId == "stomp.clean-boost" && item.moduleCount == 1)
                migrateCleanBoost(preset.modules[first]);
            if (item.gearId == "stomp.analog-echo" && item.moduleCount == 1)
                migrateAnalogEcho(preset.modules[first]);
            if (item.gearId == "stomp.chapel-reverb" && item.moduleCount == 1)
                migrateStompReverb(preset.modules[first], "HallReverb");
            if (item.gearId == "stomp.spring-room" && item.moduleCount == 1)
                migrateStompReverb(preset.modules[first], "SpringReverb");
            if (item.gearId == "stomp.round-fuzz" && item.moduleCount == 2
                && migrateRoundFuzzAt(preset, first))
                item.moduleCount = 1;
            if (item.gearId == "stomp.green-siberian" && item.moduleCount == 6
                && migrateGreenSiberianAt(preset, first))
                item.moduleCount = 1;
            if (item.gearId == "stomp.bakersfield-fuzz" && item.moduleCount == 5
                && migrateBakersfieldFuzzAt(preset, first))
                item.moduleCount = 1;
            if (item.gearId == "stomp.orange-squeeze" && item.moduleCount == 3
                && migrateOrangeSqueezeAt(preset, first))
                item.moduleCount = 1;
            if (item.gearId == "stomp.iron-clamp" && item.moduleCount == 3
                && migrateIronClampAt(preset, first))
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

    // gearId "-" representa um módulo cru, sem modelo no catálogo. Os
    // grupos do item vão como letras no fim ("item ... 5 AC"); sem grupo,
    // a linha fica igual à de antes dos grupos existirem.
    for (const Preset::ChainItemState& item : p.chainItems)
    {
        out << "item " << (item.gearId.empty() ? "-" : item.gearId) << ' ' << item.moduleCount;
        if (item.loopItems > 0) out << " loop " << item.loopItems;
        if (item.groups != 0) out << ' ' << pedal_groups::toLetters(item.groups);
        out << '\n';
    }

    for (std::size_t g = 0; g < pedal_groups::kCount; ++g)
    {
        if (!p.groupKeys[g].empty())
            out << "groupkey " << pedal_groups::kLetters[g] << ' ' << p.groupKeys[g] << '\n';
    }

    for (const Preset::ModuleState& state : p.modules)
    {
        out << "module " << state.type << ' ' << (state.bypassed ? 1 : 0) << '\n';

        if (state.solo) out << "solo\n";
        if (!state.irPath.empty())
            out << "ir " << state.irPath << '\n';
        if (!state.secondIrPath.empty())
            out << "ir2 " << state.secondIrPath << '\n';
        if (!state.micIrPath.empty())
            out << "irmic " << state.micIrPath << '\n';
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
            // Opcionais, nesta ordem: "loop N" e as letras dos grupos.
            std::string word;
            if ((lineStream >> word) && word == "loop")
            {
                if (!(lineStream >> item.loopItems) || item.loopItems == 0)
                    throw std::runtime_error("preset malformado: 'item' com loop invalido");
                word.clear();
                lineStream >> word;
            }
            if (!word.empty() && !pedal_groups::fromLetters(word, item.groups))
                throw std::runtime_error("preset malformado: grupo desconhecido '" + word + "' em 'item'");
            if (!(lineStream >> std::ws).eof())
                throw std::runtime_error("preset malformado: 'item' com campos a mais");
            result.chainItems.push_back(std::move(item));
        }
        else if (keyword == "groupkey")
        {
            std::string letter;
            std::string key;

            if (!(lineStream >> letter >> key) || letter.size() != 1
                || pedal_groups::indexOf(letter[0]) == pedal_groups::kCount)
                throw std::runtime_error("preset malformado: 'groupkey' precisa de grupo (A/B/C) e tecla");

            result.groupKeys[pedal_groups::indexOf(letter[0])] = key;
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
        else if (keyword == "irmic")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'irmic' antes de qualquer 'module'");

            std::string rest;
            std::getline(lineStream, rest);
            current->micIrPath = trim(rest);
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
    if (result.sourceFormat < 5) migrateAmpFeel(result);
    migrateBritPreamp(result);  // reconhece o pré antigo pelo tipo do módulo
    migrateJubileePreamp(result);
    // O Wah antigo se reconhece pelo parâmetro resonance, em qualquer formato.
    migrateWahModules(result);
    validateScenes(result);
    preset::completeScenes(result);
    return result;
}
}
