#include "ChainArgs.h"

#include <utility>
#include <stdexcept>

#include "PresetManager.h"

namespace
{
// Lê o valor de uma opção que recebe texto (caminho ou id), não número.
const std::string& textValue(const std::vector<std::string>& args, std::size_t& i, const char* what)
{
    if (i + 1 >= args.size())
        throw std::runtime_error("a opcao " + args[i] + " precisa de " + what);
    return args[++i];
}

// "brit-800" -> "amp.brit-800", se o curto não existir e o completo sim.
std::string resolveId(const GearLibrary& library, const std::string& id, const char* prefix)
{
    if (library.find(id) != nullptr)
        return id;

    const std::string full = std::string(prefix) + "." + id;
    if (library.find(full) != nullptr)
        return full;

    throw std::runtime_error("equipamento desconhecido: " + id + " (veja ibifx --list-gear)");
}

bool isClassicChainOption(const std::string& option)
{
    return option == "--no-gate" || option == "--no-compressor"
        || option == "--no-highpass" || option == "--no-drive"
        || option == "--no-delay" || option == "--no-reverb"
        || option == "--asymmetric" || option == "--preamp"
        || option == "--tonestack" || option == "--poweramp"
        || option == "--cabinet" || option == "--bias"
        || option == "--preamp-drive" || option == "--tone-bass"
        || option == "--tone-mid" || option == "--tone-treble"
        || option == "--gate-threshold" || option == "--gate-release"
        || option == "--comp-threshold" || option == "--comp-ratio"
        || option == "--comp-attack" || option == "--comp-release"
        || option == "--highpass" || option == "--gain"
        || option == "--drive" || option == "--time"
        || option == "--feedback" || option == "--mix"
        || option == "--reverb-decay" || option == "--reverb-damping"
        || option == "--reverb-mix" || option == "--poweramp-drive"
        || option == "--poweramp-sag" || option == "--cabinet-mix";
}
}

bool CliOptions::usesRig() const
{
    return !rig.stomps.empty() || !rig.amp.empty() || !rig.cabinet.empty() || !rig.rack.empty();
}

CliOptions parseSettings(const std::vector<std::string>& args)
{
    CliOptions settings;
    bool ampSpecified = false;
    bool namSpecified = false;

    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const std::string& option = args[i];

        if (isClassicChainOption(option))
            settings.hasExplicitClassicChain = true;

        if (option == "--no-gate")
        {
            settings.chain.useGate = false;
            continue;
        }

        if (option == "--no-compressor")
        {
            settings.chain.useCompressor = false;
            continue;
        }

        if (option == "--no-highpass")
        {
            settings.chain.useHighPass = false;
            continue;
        }

        if (option == "--no-drive")
        {
            settings.chain.useDrive = false;
            continue;
        }

        if (option == "--no-delay")
        {
            settings.chain.useDelay = false;
            continue;
        }

        if (option == "--no-reverb")
        {
            settings.chain.useReverb = false;
            continue;
        }

        if (option == "--asymmetric")
        {
            settings.chain.useAsymmetric = true;
            continue;
        }

        if (option == "--preamp")
        {
            settings.chain.usePreamp = true;
            continue;
        }

        if (option == "--tonestack")
        {
            settings.chain.useToneStack = true;
            continue;
        }

        if (option == "--poweramp")
        {
            settings.chain.usePowerAmp = true;
            continue;
        }

        // --cabinet recebe um CAMINHO DE ARQUIVO, nao um numero — precisa
        // ser tratado antes do laco generico abaixo, que tenta ler todo
        // valor seguinte como float.
        if (option == "--cabinet")
        {
            if (i + 1 >= args.size())
            {
                throw std::runtime_error("a opcao --cabinet precisa do caminho de um arquivo .wav");
            }

            settings.chain.cabinetIRPath = args[++i];
            continue;
        }

        // --preset e --save-preset recebem um CAMINHO DE ARQUIVO, pelo
        // mesmo motivo do --cabinet acima: precisam ser tratados antes do
        // laco generico, que tenta ler todo valor seguinte como float.
        if (option == "--preset")
        {
            if (i + 1 >= args.size())
            {
                throw std::runtime_error("a opcao --preset precisa do caminho de um arquivo de preset");
            }

            settings.loadPresetPath = args[++i];
            continue;
        }

        if (option == "--save-preset")
        {
            if (i + 1 >= args.size())
            {
                throw std::runtime_error("a opcao --save-preset precisa do caminho de um arquivo de preset");
            }

            settings.savePresetPath = args[++i];
            continue;
        }

        // As opções de rig (GearLibrary) recebem um id, não um número.
        // --stomp e --rack podem se repetir: a ordem na linha de comando é
        // a ordem na cadeia.
        if (option == "--stomp")
        {
            settings.rig.stomps.push_back(textValue(args, i, "o id de um pedal"));
            continue;
        }

        if (option == "--amp")
        {
            ampSpecified = true;
            settings.rig.amp = textValue(args, i, "o id de um ampli");
            continue;
        }

        if (option == "--nam")
        {
            namSpecified = true;
            settings.namModelPath = textValue(args, i, "o caminho de um arquivo .nam");
            settings.rig.amp = "amp.nam";
            continue;
        }

        if (option == "--cab")
        {
            settings.rig.cabinet = textValue(args, i, "o id de um cabinet");
            continue;
        }

        if (option == "--rack")
        {
            settings.rig.rack.push_back(textValue(args, i, "o id de um efeito de rack"));
            continue;
        }

        if (option == "--irs")
        {
            settings.irsDirectory = textValue(args, i, "o caminho de uma pasta");
            continue;
        }

        if (i + 1 >= args.size())
        {
            throw std::runtime_error("a opcao " + option + " precisa de um valor");
        }

        const std::string raw = args[++i];
        float value = 0.0f;

        try
        {
            value = std::stof(raw);
        }
        catch (const std::exception&)
        {
            throw std::runtime_error("valor invalido para " + option + ": '" + raw + "'");
        }

        ChainSettings& chain = settings.chain;

        if (option == "--bias")              chain.bias = value;
        else if (option == "--preamp-drive")   chain.preampDrive = value;
        else if (option == "--tone-bass")      chain.toneBass = value;
        else if (option == "--tone-mid")       chain.toneMid = value;
        else if (option == "--tone-treble")    chain.toneTreble = value;
        else if (option == "--gate-threshold") chain.gateThreshold = value;
        else if (option == "--gate-release") chain.gateRelease = value;
        else if (option == "--comp-threshold") chain.compThreshold = value;
        else if (option == "--comp-ratio")     chain.compRatio = value;
        else if (option == "--comp-attack")    chain.compAttack = value;
        else if (option == "--comp-release")   chain.compRelease = value;
        else if (option == "--highpass")     chain.highPass = value;
        else if (option == "--gain")         chain.gain = value;
        else if (option == "--drive")        chain.drive = value;
        else if (option == "--time")         chain.delayTime = value;
        else if (option == "--feedback")     chain.feedback = value;
        else if (option == "--mix")          chain.mix = value;
        else if (option == "--reverb-decay")    chain.reverbDecay = value;
        else if (option == "--reverb-damping")  chain.reverbDamping = value;
        else if (option == "--reverb-mix")      chain.reverbMix = value;
        else if (option == "--poweramp-drive")  chain.powerAmpDrive = value;
        else if (option == "--poweramp-sag")    chain.powerAmpSag = value;
        else if (option == "--cabinet-mix")     chain.cabinetMix = value;
        else throw std::runtime_error("opcao desconhecida: " + option);
    }

    if (ampSpecified && namSpecified)
        throw std::runtime_error("use --amp ou --nam, nao os dois");

    return settings;
}

// Atalho para quando as opções já vêm do argv original, sem filtragem
// prévia — o caso do processamento de arquivo.
CliOptions parseSettings(int argc, char** argv, int first)
{
    std::vector<std::string> args;

    for (int i = first; i < argc; ++i)
        args.push_back(argv[i]);

    return parseSettings(args);
}

Rig resolveRig(const CliOptions& options, const GearLibrary& library)
{
    Rig resolved;

    for (const std::string& id : options.rig.stomps)
        resolved.stomps.push_back(resolveId(library, id, "stomp"));

    if (!options.rig.amp.empty())
        resolved.amp = resolveId(library, options.rig.amp, "amp");

    if (!options.rig.cabinet.empty())
        resolved.cabinet = resolveId(library, options.rig.cabinet, "cab");

    for (const std::string& id : options.rig.rack)
        resolved.rack.push_back(resolveId(library, id, "rack"));

    return resolved;
}

std::string buildChainFromOptions(const CliOptions& options, ModuleChain& chain,
                                  Preset* sourcePreset)
{
    if (!options.loadPresetPath.empty())
    {
        Preset loaded = preset::load(options.loadPresetPath);
        preset::apply(loaded, chain);
        auto message = "preset carregado de " + options.loadPresetPath + " (\"" + loaded.name + "\")";
        if (sourcePreset) *sourcePreset = std::move(loaded);
        return message;
    }
    if (sourcePreset) *sourcePreset = {};

    if (options.usesRig())
    {
        GearLibrary library;
        library.scanImpulseResponses(options.irsDirectory);
        library.scanNamModels("models");

        Preset rig = library.buildPreset(resolveRig(options, library), "Rig");
        if (!options.namModelPath.empty())
        {
            for (Preset::ModuleState& module : rig.modules)
            {
                if (module.type == "NamModel")
                    module.modelPath = options.namModelPath;
            }
        }
        preset::apply(rig, chain);
        return "rig montado com a GearLibrary";
    }

    buildChain(chain, options.chain);
    return "cadeia montada pelas flags";
}
