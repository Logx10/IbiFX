#include <clap/clap.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "AudioSample.h"
#include "IbiFXPlugin.h"
#include "ModuleChain.h"
#include "PresetManager.h"

namespace
{
constexpr std::size_t kMaxFrames = 8192;
constexpr double kSampleRate = 48000.0;

const char* const kFeatures[] = {
    CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
    CLAP_PLUGIN_FEATURE_DISTORTION,
    CLAP_PLUGIN_FEATURE_STEREO,
    nullptr,
};

const clap_plugin_descriptor_t kDescriptors[] = {
    {CLAP_VERSION, "com.ibifx.guitar.major421", "IbiFX Major + 421", "IbiFX", "", "", "", "0.1.0",
     "Marshall Major NAM with JCM800 G12-65 cabinet", kFeatures},
    {CLAP_VERSION, "com.ibifx.guitar.jubilee421", "IbiFX Jubilee + 421", "IbiFX", "", "", "", "0.1.0",
     "Silver Jubilee NAM with JCM800 G12-65 cabinet", kFeatures},
    {CLAP_VERSION, "com.ibifx.guitar.dual421", "IbiFX Dual L/R + 421", "IbiFX", "", "", "", "0.1.0",
     "Major and Jubilee NAM amps with separate left/right cabinet paths", kFeatures},
};

const char* const kPresetNames[] = {
    "Marshall Major + JCM800 421.ibifxpreset",
    "Silver Jubilee + JCM800 421.ibifxpreset",
    "Marshall Dual L-R + JCM800 421.ibifxpreset",
};

std::filesystem::path gPluginPath;

std::filesystem::path findPreset(std::size_t variant)
{
    namespace fs = std::filesystem;
    if (const char* directory = std::getenv("IBIFX_PRESET_DIR"))
    {
        const fs::path candidate = fs::path(directory) / kPresetNames[variant];
        if (fs::is_regular_file(candidate)) return candidate;
    }

    fs::path directory = gPluginPath.parent_path();
    for (int depth = 0; depth < 6 && !directory.empty(); ++depth)
    {
        for (const char* location : {"presets", "examples/guitar"})
        {
            const fs::path candidate = directory / location / kPresetNames[variant];
            if (fs::is_regular_file(candidate)) return candidate;
        }
        if (directory == directory.root_path()) break;
        directory = directory.parent_path();
    }
    return {};
}

struct GuitarPlugin
{
    explicit GuitarPlugin(const clap_plugin_descriptor_t& descriptor, std::size_t presetVariant)
        : variant(presetVariant)
    {
        clap.desc = &descriptor;
        clap.plugin_data = this;
    }

    clap_plugin_t clap{};
    std::size_t variant;
    ModuleChain chain;
    std::vector<float> left;
    std::vector<float> right;
    bool ready = false;
    bool active = false;
};

GuitarPlugin* instance(const clap_plugin_t* plugin)
{
    return static_cast<GuitarPlugin*>(plugin->plugin_data);
}

bool pluginInit(const clap_plugin_t* plugin)
{
    GuitarPlugin* self = instance(plugin);
    try
    {
        const auto path = findPreset(self->variant);
        if (path.empty())
        {
            std::fprintf(stderr, "IbiFX CLAP: preset nao encontrado: %s\n", kPresetNames[self->variant]);
            return false;
        }
        const Preset saved = preset::load(path.string());
        const bool hasNam = std::any_of(saved.modules.begin(), saved.modules.end(),
                                        [](const auto& module) { return module.type == "NamModel"; });
        const bool hasCabinet = std::any_of(saved.modules.begin(), saved.modules.end(),
                                            [](const auto& module) { return module.type == "Cabinet"; });
        if (!hasNam || !hasCabinet)
        {
            std::fprintf(stderr, "IbiFX CLAP: o preset precisa de NAM e Cabinet\n");
            return false;
        }
        preset::apply(saved, self->chain);
        self->chain.prepare(kSampleRate, static_cast<int>(kMaxFrames));
        self->chain.reset();
        self->left.resize(kMaxFrames);
        self->right.resize(kMaxFrames);
        self->ready = true;
        return true;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "IbiFX CLAP: falha ao carregar preset: %s\n", error.what());
        return false;
    }
    catch (...)
    {
        std::fprintf(stderr, "IbiFX CLAP: falha desconhecida ao carregar preset\n");
        return false;
    }
}

void pluginDestroy(const clap_plugin_t* plugin)
{
    delete instance(plugin);
}

bool pluginActivate(const clap_plugin_t* plugin, double sampleRate, uint32_t, uint32_t maxFrames)
{
    GuitarPlugin* self = instance(plugin);
    // The local captures are trained at 48 kHz. Preparation and model prewarm
    // happened in init(), outside the audio callback.
    self->active = self->ready && std::abs(sampleRate - kSampleRate) < 0.5
                   && maxFrames > 0 && maxFrames <= kMaxFrames;
    return self->active;
}

void pluginDeactivate(const clap_plugin_t* plugin)
{
    instance(plugin)->active = false;
}

bool pluginStart(const clap_plugin_t* plugin)
{
    return instance(plugin)->active;
}

void pluginStop(const clap_plugin_t*) {}

void pluginReset(const clap_plugin_t* plugin)
{
    instance(plugin)->chain.reset();
}

clap_process_status pluginProcess(const clap_plugin_t* plugin, const clap_process_t* process)
{
    GuitarPlugin* self = instance(plugin);
    if (!self->active || !process || process->frames_count > kMaxFrames
        || process->audio_inputs_count < 1 || process->audio_outputs_count < 1)
        return CLAP_PROCESS_ERROR;

    const clap_audio_buffer_t& input = process->audio_inputs[0];
    clap_audio_buffer_t& output = process->audio_outputs[0];
    if (input.channel_count < 1 || output.channel_count < 2 || !input.data32 || !output.data32
        || !input.data32[0] || !output.data32[0] || !output.data32[1])
        return CLAP_PROCESS_ERROR;

    const std::size_t frames = process->frames_count;
    try
    {
        self->left.resize(frames);
        self->right.resize(frames);
        std::transform(input.data32[0], input.data32[0] + frames, self->left.data(), cleanAudioSample);
        self->chain.processStereo(self->left, self->right);
        std::transform(self->left.begin(), self->left.end(), output.data32[0], cleanAudioSample);
        std::transform(self->right.begin(), self->right.end(), output.data32[1], cleanAudioSample);
        return CLAP_PROCESS_CONTINUE;
    }
    catch (...)
    {
        std::fill_n(output.data32[0], frames, 0.0f);
        std::fill_n(output.data32[1], frames, 0.0f);
        return CLAP_PROCESS_ERROR;
    }
}

uint32_t audioPortCount(const clap_plugin_t*, bool)
{
    return 1;
}

bool audioPortGet(const clap_plugin_t*, uint32_t index, bool isInput,
                  clap_audio_port_info_t* info)
{
    if (index != 0 || !info) return false;
    *info = {};
    info->id = 0;
    std::snprintf(info->name, sizeof(info->name), "%s", isInput ? "Guitar DI" : "Guitar amps");
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->channel_count = isInput ? 1 : 2;
    info->port_type = isInput ? CLAP_PORT_MONO : CLAP_PORT_STEREO;
    info->in_place_pair = CLAP_INVALID_ID;
    return true;
}

const clap_plugin_audio_ports_t kAudioPorts = {audioPortCount, audioPortGet};

// O atraso declarado da cadeia, para o host alinhar a trilha. Bypass não o
// muda (ver ModuleChain), então o valor só depende do preset carregado.
uint32_t pluginLatency(const clap_plugin_t* plugin)
{
    return static_cast<uint32_t>(instance(plugin)->chain.latencySamples());
}

const clap_plugin_latency_t kLatency = {pluginLatency};

const void* pluginExtension(const clap_plugin_t*, const char* id)
{
    if (id && std::strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &kAudioPorts;
    if (id && std::strcmp(id, CLAP_EXT_LATENCY) == 0) return &kLatency;
    return nullptr;
}

void pluginOnMainThread(const clap_plugin_t*) {}

uint32_t pluginCount(const clap_plugin_factory_t*)
{
    return 4;
}

const clap_plugin_descriptor_t* pluginDescriptor(const clap_plugin_factory_t*, uint32_t index)
{
    // O IbiFX completo primeiro; depois os três timbres fixos, que projetos
    // antigos já usam.
    if (index == 0) return &ibifxplugin::descriptor;
    return index < 4 ? &kDescriptors[index - 1] : nullptr;
}

const clap_plugin_t* createPlugin(const clap_plugin_factory_t*, const clap_host_t* host,
                                  const char* pluginId)
{
    if (!host || !pluginId || !clap_version_is_compatible(host->clap_version)) return nullptr;
    try
    {
        if (std::strcmp(pluginId, ibifxplugin::descriptor.id) == 0) return ibifxplugin::create(host, gPluginPath);
        for (std::size_t i = 0; i < 3; ++i)
        {
            if (std::strcmp(pluginId, kDescriptors[i].id) != 0) continue;
            auto self = std::make_unique<GuitarPlugin>(kDescriptors[i], i);
            self->clap.init = pluginInit;
            self->clap.destroy = pluginDestroy;
            self->clap.activate = pluginActivate;
            self->clap.deactivate = pluginDeactivate;
            self->clap.start_processing = pluginStart;
            self->clap.stop_processing = pluginStop;
            self->clap.reset = pluginReset;
            self->clap.process = pluginProcess;
            self->clap.get_extension = pluginExtension;
            self->clap.on_main_thread = pluginOnMainThread;
            return &self.release()->clap;
        }
    }
    catch (...) {}
    return nullptr;
}

const clap_plugin_factory_t kFactory = {pluginCount, pluginDescriptor, createPlugin};

bool entryInit(const char* pluginPath)
{
    try
    {
        gPluginPath = pluginPath ? std::filesystem::path(pluginPath) : std::filesystem::path{};
        return !gPluginPath.empty();
    }
    catch (...) { return false; }
}

void entryDeinit() {}

const void* entryFactory(const char* id)
{
    return id && std::strcmp(id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &kFactory : nullptr;
}
} // namespace

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
    CLAP_VERSION, entryInit, entryDeinit, entryFactory,
};
