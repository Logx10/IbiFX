#include "Preset.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>

#include "ModuleChain.h"
#include "Oversampler.h"

#include "AsymmetricClipper.h"
#include "BlackfacePreamp.h"
#include "BritPreamp.h"
#include "JubileePreamp.h"
#include "ModernPreamp.h"
#include "Cabinet.h"
#include "Chorus.h"
#include "PitchShifter.h"
#include "StereoEffects.h"
#include "CleanBoost.h"
#include "Clipper.h"
#include "Compressor.h"
#include "Delay.h"
#include "Flanger.h"
#include "GainProcessor.h"
#include "GraphicEQ.h"
#include "HighPassFilter.h"
#include "IronheartPreamp.h"
#include "IronheartMaster.h"
#include "Limiter.h"
#include "LowPassFilter.h"
#include "NoiseGate.h"
#include "NamModel.h"
#include "AnalogEcho.h"
#include "IronClamp.h"
#include "OrangeSqueeze.h"
#include "OrangeTurbo.h"
#include "ParallelMarker.h"
#include "Phaser.h"
#include "Preamp.h"
#include "PowerAmp.h"
#include "Reverb.h"
#include "RodentDrive.h"
#include "RodentFilter.h"
#include "Rotovibe.h"
#include "RoundFuzz.h"
#include "GreenSiberian.h"
#include "BakersfieldFuzz.h"
#include "ScreamerDrive.h"
#include "ScreamerTone.h"
#include "HallReverb.h"
#include "SpringReverb.h"
#include "SoftClipper.h"
#include "TapeFinish.h"
#include "StudioEQ.h"
#include "StudioDynamics.h"
#include "PlateReverb.h"
#include "HarmonicEffects.h"
#include "ChannelStrip.h"
#include "ModulationEffects.h"
#include "FrequencyShifter.h"
#include "AutoPan.h"
#include "ToneStack.h"
#include "Wah.h"
#include "YellowDrive.h"

namespace
{
// Reconstrói um módulo a partir do tipo salvo — o mesmo texto que name()
// devolve. É a única função do projeto que precisa conhecer todos os tipos
// concretos de uma vez, e por isso fica isolada aqui: um módulo novo exige
// mexer nesta lista, mas em nenhuma outra parte do preset.
std::unique_ptr<AudioModule> createModule(const std::string& type)
{
    if (type == "Gain") return std::make_unique<GainProcessor>();
    if (type == "Clipper") return std::make_unique<Clipper>();
    if (type == "SoftClipper") return std::make_unique<SoftClipper>();
    if (type == "TapeFinish") return std::make_unique<TapeFinish>();
    if (type == "ScreamerDrive") return std::make_unique<ScreamerDrive>();
    if (type == "ScreamerTone") return std::make_unique<ScreamerTone>();
    if (type == "HallReverb") return std::make_unique<HallReverb>();
    if (type == "SpringReverb") return std::make_unique<SpringReverb>();
    if (type == "RodentFilter") return std::make_unique<RodentFilter>();
    if (type == "RodentDrive") return std::make_unique<RodentDrive>();
    if (type == "OrangeTurbo") return std::make_unique<OrangeTurbo>();
    if (type == "YellowDrive") return std::make_unique<YellowDrive>();
    if (type == "CleanBoost") return std::make_unique<CleanBoost>();
    if (type == "RoundFuzz") return std::make_unique<RoundFuzz>();
    if (type == "GreenSiberian") return std::make_unique<GreenSiberian>();
    if (type == "BakersfieldFuzz") return std::make_unique<BakersfieldFuzz>();
    if (type == "AsymmetricClipper") return std::make_unique<AsymmetricClipper>();
    if (type == "NoiseGate") return std::make_unique<NoiseGate>();
    if (type == "Compressor") return std::make_unique<Compressor>();
    if (type == "OrangeSqueeze") return std::make_unique<OrangeSqueeze>();
    if (type == "IronClamp") return std::make_unique<IronClamp>();
    if (type == "AnalogEcho") return std::make_unique<AnalogEcho>();
    if (type == "HighPass") return std::make_unique<HighPassFilter>();
    if (type == "LowPass") return std::make_unique<LowPassFilter>();
    if (type == "Delay") return std::make_unique<Delay>();
    if (type == "Reverb") return std::make_unique<Reverb>();
    if (type == "Chorus") return std::make_unique<Chorus>();
    if (type == "PitchShifter") return std::make_unique<PitchShifter>();
    if (type == "StereoChorus") return std::make_unique<StereoChorus>();
    if (type == "PingPongDelay") return std::make_unique<PingPongDelay>();
    if (type == "StereoHall") return std::make_unique<StereoHall>();
    if (type == "Rotovibe") return std::make_unique<Rotovibe>();
    if (type == "Wah") return std::make_unique<Wah>();
    if (type == "Phaser") return std::make_unique<Phaser>();
    if (type == "Flanger") return std::make_unique<Flanger>();
    if (type == "Split") return std::make_unique<ParallelMarker>(ParallelMarker::Kind::Split);
    if (type == "Branch") return std::make_unique<ParallelMarker>(ParallelMarker::Kind::Branch);
    if (type == "Merge") return std::make_unique<ParallelMarker>(ParallelMarker::Kind::Merge);
    if (type == "Preamp") return std::make_unique<Preamp>();
    if (type == "BlackfacePreamp") return std::make_unique<BlackfacePreamp>();
    if (type == "BritPreamp") return std::make_unique<BritPreamp>();
    if (type == "JubileePreamp") return std::make_unique<JubileePreamp>();
    if (type == "ModernPreamp") return std::make_unique<ModernPreamp>();
    if (type == "IronheartPreamp") return std::make_unique<IronheartPreamp>();
    if (type == "IronheartMaster") return std::make_unique<IronheartMaster>();
    if (type == "ToneStack") return std::make_unique<ToneStack>();
    if (type == "GraphicEQ") return std::make_unique<GraphicEQ>();
    if (type == "StudioEQ") return std::make_unique<StudioEQ>();
    if (type == "StudioCompressor") return std::make_unique<StudioCompressor>();
    if (type == "Maximizer") return std::make_unique<Maximizer>();
    if (type == "PlateReverb") return std::make_unique<PlateReverb>();
    if (type == "Saturator") return std::make_unique<Saturator>();
    if (type == "BitCrusher") return std::make_unique<BitCrusher>();
    if (type == "ChannelStrip") return std::make_unique<ChannelStrip>();
    if (type == "RingModulator") return std::make_unique<RingModulator>();
    if (type == "FrequencyShifter") return std::make_unique<FrequencyShifter>();
    if (type == "AutoPan") return std::make_unique<AutoPan>();
    if (type == "PowerAmp") return std::make_unique<PowerAmp>();
    if (type == "Cabinet") return std::make_unique<Cabinet>();
    if (type == "NamModel") return std::make_unique<NamModel>();
    if (type == "Limiter") return std::make_unique<Limiter>();

    throw std::runtime_error("preset cita um tipo de modulo desconhecido: " + type);
}
}

namespace
{
void checkSceneSizes(const Preset& preset)
{
    for (const auto& entry : preset.scenes)
        if (entry && entry->slots.size() != preset.modules.size())
            throw std::invalid_argument("cena desalinhada com a cadeia");
}
}

void preset::completeScenes(Preset& preset)
{
    for (auto& entry : preset.scenes)
    {
        if (!entry) continue;
        for (std::size_t i = 0; i < entry->slots.size() && i < preset.modules.size(); ++i)
        {
            auto& slot = entry->slots[i];
            if (slot.type != preset.modules[i].type) continue;
            std::unique_ptr<AudioModule> module;
            try { module = createModule(slot.type); }
            catch (const std::runtime_error&) { continue; }
            for (const auto& [id, value] : preset.modules[i].parameters)
                if (auto* parameter = module->findParameter(id)) parameter->setValue(value);
            std::vector<std::pair<std::string, float>> parameters;
            for (std::size_t p = 0; p < module->parameterCount(); ++p)
            {
                const auto& parameter = module->parameterAt(p);
                const auto saved = std::find_if(slot.parameters.begin(), slot.parameters.end(),
                                                [&](const auto& pair) { return pair.first == parameter.id(); });
                parameters.emplace_back(parameter.id(), saved != slot.parameters.end() ? saved->second : parameter.value());
            }
            slot.parameters = std::move(parameters);
        }
    }
}

void Preset::insertModules(std::size_t first, const std::vector<ModuleState>& added)
{
    if (first > modules.size()) throw std::out_of_range("insercao fora da cadeia");
    checkSceneSizes(*this);
    if (std::any_of(scenes.begin(), scenes.end(), [](const auto& entry) { return entry.has_value(); }))
    {
        // Receitas podem omitir controles. Complete com os valores de
        // fábrica sem abrir arquivos de NAM ou IR para cada cena.
        std::vector<Scene::Slot> slots;
        for (const auto& state : added)
        {
            auto module = createModule(state.type);
            for (const auto& [id, value] : state.parameters)
                if (auto* parameter = module->findParameter(id)) parameter->setValue(value);
            Scene::Slot slot{state.type, state.bypassed, state.solo, {}};
            for (std::size_t p = 0; p < module->parameterCount(); ++p)
            {
                const auto& parameter = module->parameterAt(p);
                slot.parameters.emplace_back(parameter.id(), parameter.value());
            }
            slots.push_back(std::move(slot));
        }
        for (auto& entry : scenes)
            if (entry) entry->slots.insert(entry->slots.begin() + first, slots.begin(), slots.end());
    }
    modules.insert(modules.begin() + first, added.begin(), added.end());
}

void Preset::eraseModules(std::size_t first, std::size_t count)
{
    if (first > modules.size() || count > modules.size() - first)
        throw std::out_of_range("remocao fora da cadeia");
    checkSceneSizes(*this);
    auto erase = [=](auto& items) {
        items.erase(items.begin() + first, items.begin() + first + count);
    };
    erase(modules);
    for (auto& snapshot : scenes)
        if (snapshot) erase(snapshot->slots);
}

void Preset::moveModules(std::size_t first, std::size_t count, std::size_t destination)
{
    if (first > modules.size() || count > modules.size() - first || destination > modules.size() - count)
        throw std::out_of_range("movimento fora da cadeia");
    checkSceneSizes(*this);
    auto move = [=](auto& items) {
        auto from = items.begin() + first;
        auto to = items.begin() + destination;
        if (first < destination) std::rotate(from, from + count, to + count);
        else if (first > destination) std::rotate(to, from, from + count);
    };
    move(modules);
    for (auto& snapshot : scenes)
        if (snapshot) move(snapshot->slots);
}

namespace preset
{
bool oversamples(const std::string& type)
{
    // Cada tipo é construído uma vez, no domínio de controle, e a resposta
    // fica guardada.
    static std::mutex mutex;
    static std::map<std::string, bool> known;
    const std::lock_guard<std::mutex> lock(mutex);
    if (const auto found = known.find(type); found != known.end()) return found->second;
    const bool result = createModule(type)->oversampling() != 0;
    known.emplace(type, result);
    return result;
}

std::unique_ptr<AudioModule> cloneModule(const AudioModule& source)
{
    auto copy = createModule(source.name());
    for (std::size_t p = 0; p < source.parameterCount(); ++p)
    {
        const Parameter& parameter = source.parameterAt(p);
        if (Parameter* destination = copy->findParameter(parameter.id()))
            destination->setValue(parameter.value());
    }
    if (const auto* cabinet = dynamic_cast<const Cabinet*>(&source))
    {
        if (cabinet->impulseResponseMissing())
            static_cast<Cabinet&>(*copy).markImpulseResponseMissing(cabinet->irPath());
        else if (!cabinet->irPath().empty())
            static_cast<Cabinet&>(*copy).loadImpulseResponseFile(cabinet->irPath());
        if (cabinet->secondImpulseResponseMissing())
            static_cast<Cabinet&>(*copy).markSecondImpulseResponseMissing(cabinet->secondIrPath());
        else if (!cabinet->secondIrPath().empty())
            static_cast<Cabinet&>(*copy).loadSecondImpulseResponseFile(cabinet->secondIrPath());
        if (cabinet->micImpulseResponseMissing())
            static_cast<Cabinet&>(*copy).markMicImpulseResponseMissing(cabinet->micIrPath());
        else if (!cabinet->micIrPath().empty())
            static_cast<Cabinet&>(*copy).loadMicImpulseResponseFile(cabinet->micIrPath());
    }
    if (const auto* nam = dynamic_cast<const NamModel*>(&source))
    {
        if (nam->modelMissing())
            static_cast<NamModel&>(*copy).markModelMissing(nam->modelPath());
        else if (!nam->modelPath().empty())
            static_cast<NamModel&>(*copy).loadModel(nam->modelPath());
    }
    if (source.oversampling() != 0)
        copy->setOversampling(source.oversampling());
    return copy;
}

Preset capture(const std::string& name, const ModuleChain& chain)
{
    Preset result;
    result.name = name;
    result.outputDb = chain.outputDb();

    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        const AudioModule& module = chain.moduleAt(i);

        Preset::ModuleState state;
        state.type = module.name();
        state.solo = chain.isSolo(i);
        state.bypassed = chain.isBypassed(i);

        for (std::size_t p = 0; p < module.parameterCount(); ++p)
        {
            const Parameter& parameter = module.parameterAt(p);
            state.parameters.emplace_back(parameter.id(), parameter.value());
        }

        // Cabinet é o único módulo cujo estado relevante não é um
        // Parameter — ver o comentário em Preset.h.
        if (const auto* cabinet = dynamic_cast<const Cabinet*>(&module))
        {
            state.irPath = cabinet->irPath();
            state.secondIrPath = cabinet->secondIrPath();
            state.micIrPath = cabinet->micIrPath();
        }
        if (const auto* nam = dynamic_cast<const NamModel*>(&module))
            state.modelPath = nam->modelPath();
        if (module.oversampling() != 0 && module.oversampling() != Oversampler::kDefaultFactor)
            state.oversampling = module.oversampling();

        result.modules.push_back(std::move(state));
    }

    return result;
}

void apply(const Preset& preset, ModuleChain& chain, std::vector<std::string>* missing)
{
    // Só um arquivo que não existe é tolerado. Um arquivo presente e
    // inválido continua sendo erro de carga.
    const auto absent = [&](const std::string& path) {
        std::error_code error;
        if (missing == nullptr || path.empty() || std::filesystem::exists(path, error)) return false;
        if (std::find(missing->begin(), missing->end(), path) == missing->end()) missing->push_back(path);
        return true;
    };

    chain.clear();
    chain.setInitialOutput(preset.outputDb);

    for (const Preset::ModuleState& state : preset.modules)
    {
        auto module = createModule(state.type);

        for (const auto& [id, value] : state.parameters)
        {
            Parameter* parameter = module->findParameter(id);

            // Um parâmetro salvo que o módulo atual não reconhece é
            // ignorado, não é erro: é o mesmo espírito de Parameter::
            // setValue() ajustar pra borda em vez de rejeitar — preset
            // antigo lido por um módulo que ganhou ou perdeu parâmetros não
            // deveria impedir o resto de carregar.
            if (parameter != nullptr)
                parameter->setValue(value);
        }

        if (auto* cabinet = dynamic_cast<Cabinet*>(module.get());
            cabinet != nullptr && !state.irPath.empty())
        {
            if (absent(state.irPath)) cabinet->markImpulseResponseMissing(state.irPath);
            else cabinet->loadImpulseResponseFile(state.irPath);
        }
        if (auto* cabinet = dynamic_cast<Cabinet*>(module.get());
            cabinet != nullptr && !state.secondIrPath.empty())
        {
            if (absent(state.secondIrPath)) cabinet->markSecondImpulseResponseMissing(state.secondIrPath);
            else cabinet->loadSecondImpulseResponseFile(state.secondIrPath);
        }
        if (auto* cabinet = dynamic_cast<Cabinet*>(module.get());
            cabinet != nullptr && !state.micIrPath.empty())
        {
            if (absent(state.micIrPath)) cabinet->markMicImpulseResponseMissing(state.micIrPath);
            else cabinet->loadMicImpulseResponseFile(state.micIrPath);
        }
        if (auto* nam = dynamic_cast<NamModel*>(module.get());
            nam != nullptr && !state.modelPath.empty())
        {
            if (absent(state.modelPath)) nam->markModelMissing(state.modelPath);
            else nam->loadModel(state.modelPath);
        }

        // Antes de add(): uma cadeia já preparada prepara o módulo ao
        // recebê-lo, e a taxa interna depende do fator.
        if (state.oversampling != 0 && !module->setOversampling(state.oversampling))
            throw std::runtime_error("o modulo " + state.type + " nao aceita oversampling de "
                                     + std::to_string(state.oversampling) + "x");

        if (state.solo)
        {
            auto* marker = dynamic_cast<ParallelMarker*>(module.get());
            if (!marker || marker->kind() == ParallelMarker::Kind::Merge)
                throw std::runtime_error("solo fora do mixer");
            marker->setSolo(true);
        }
        chain.add(std::move(module));
        chain.setBypassed(chain.size() - 1, state.bypassed);
    }
    for (const auto& snapshot : preset.scenes)
        if (snapshot && !scene::compatible(*snapshot, chain))
            throw std::runtime_error("cena incompativel com a cadeia");
}
}
