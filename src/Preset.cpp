#include "Preset.h"

#include <memory>
#include <stdexcept>

#include "ModuleChain.h"

#include "AsymmetricClipper.h"
#include "BlackfacePreamp.h"
#include "Cabinet.h"
#include "Chorus.h"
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
    if (type == "Rotovibe") return std::make_unique<Rotovibe>();
    if (type == "Wah") return std::make_unique<Wah>();
    if (type == "Phaser") return std::make_unique<Phaser>();
    if (type == "Flanger") return std::make_unique<Flanger>();
    if (type == "Split") return std::make_unique<ParallelMarker>(ParallelMarker::Kind::Split);
    if (type == "Branch") return std::make_unique<ParallelMarker>(ParallelMarker::Kind::Branch);
    if (type == "Merge") return std::make_unique<ParallelMarker>(ParallelMarker::Kind::Merge);
    if (type == "Preamp") return std::make_unique<Preamp>();
    if (type == "BlackfacePreamp") return std::make_unique<BlackfacePreamp>();
    if (type == "IronheartPreamp") return std::make_unique<IronheartPreamp>();
    if (type == "IronheartMaster") return std::make_unique<IronheartMaster>();
    if (type == "ToneStack") return std::make_unique<ToneStack>();
    if (type == "GraphicEQ") return std::make_unique<GraphicEQ>();
    if (type == "PowerAmp") return std::make_unique<PowerAmp>();
    if (type == "Cabinet") return std::make_unique<Cabinet>();
    if (type == "NamModel") return std::make_unique<NamModel>();
    if (type == "Limiter") return std::make_unique<Limiter>();

    throw std::runtime_error("preset cita um tipo de modulo desconhecido: " + type);
}
}

namespace preset
{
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
        if (!cabinet->irPath().empty())
            static_cast<Cabinet&>(*copy).loadImpulseResponseFile(cabinet->irPath());
    if (const auto* nam = dynamic_cast<const NamModel*>(&source))
        if (!nam->modelPath().empty())
            static_cast<NamModel&>(*copy).loadModel(nam->modelPath());
    return copy;
}

Preset capture(const std::string& name, const ModuleChain& chain)
{
    Preset result;
    result.name = name;

    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        const AudioModule& module = chain.moduleAt(i);

        Preset::ModuleState state;
        state.type = module.name();
        state.bypassed = chain.isBypassed(i);

        for (std::size_t p = 0; p < module.parameterCount(); ++p)
        {
            const Parameter& parameter = module.parameterAt(p);
            state.parameters.emplace_back(parameter.id(), parameter.value());
        }

        // Cabinet é o único módulo cujo estado relevante não é um
        // Parameter — ver o comentário em Preset.h.
        if (const auto* cabinet = dynamic_cast<const Cabinet*>(&module))
            state.irPath = cabinet->irPath();
        if (const auto* nam = dynamic_cast<const NamModel*>(&module))
            state.modelPath = nam->modelPath();

        result.modules.push_back(std::move(state));
    }

    return result;
}

void apply(const Preset& preset, ModuleChain& chain)
{
    chain.clear();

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
            cabinet->loadImpulseResponseFile(state.irPath);
        }
        if (auto* nam = dynamic_cast<NamModel*>(module.get());
            nam != nullptr && !state.modelPath.empty())
        {
            nam->loadModel(state.modelPath);
        }

        chain.add(std::move(module));
        chain.setBypassed(chain.size() - 1, state.bypassed);
    }
}
}
