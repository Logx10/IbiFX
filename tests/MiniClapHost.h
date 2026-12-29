#pragma once

// Um DAW de bolso: cria o plugin, manda blocos e eventos, guarda o que ele
// pede. Serve ao teste e à ferramenta que abre a tela do plugin.
#include <clap/clap.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "IbiFXPlugin.h"
#include "json.hpp"

struct MiniClapHost
{
    using Json = nlohmann::json;

    clap_host_t host{};
    const clap_plugin_t* plugin = nullptr;
    std::atomic<int> restarts{0}, callbacks{0}, flushes{0};
    int rescanAll = 0, rescanValues = 0, dirty = 0, latencyChanged = 0;
    std::vector<std::string> logs;
    bool active = false;

    // Eventos que o plugin contou ao host.
    std::map<clap_id, double> told;

    MiniClapHost(const clap_plugin_factory_t* factory, const char* id)
    {
        host.clap_version = CLAP_VERSION;
        host.host_data = this;
        host.name = "Mini";
        host.vendor = host.url = "";
        host.version = "1";
        host.request_restart = [](const clap_host_t* h) { ++self(h).restarts; };
        host.request_process = [](const clap_host_t*) {};
        host.request_callback = [](const clap_host_t* h) { ++self(h).callbacks; };
        host.get_extension = [](const clap_host_t*, const char* name) -> const void* {
            static const clap_host_params_t params{
                [](const clap_host_t* h, clap_param_rescan_flags flags) {
                    if (flags & CLAP_PARAM_RESCAN_ALL)
                    {
                        // Regra do CLAP: lista nova só com o plugin desativado.
                        if (self(h).active) throw std::logic_error("rescan ALL com o plugin ativo");
                        ++self(h).rescanAll;
                    }
                    if (flags & CLAP_PARAM_RESCAN_VALUES) ++self(h).rescanValues;
                },
                [](const clap_host_t*, clap_id, clap_param_clear_flags) {},
                [](const clap_host_t* h) { ++self(h).flushes; }};
            static const clap_host_state_t state{[](const clap_host_t* h) { ++self(h).dirty; }};
            static const clap_host_latency_t latency{[](const clap_host_t* h) { ++self(h).latencyChanged; }};
            static const clap_host_log_t log{[](const clap_host_t* h, clap_log_severity, const char* text) { self(h).logs.push_back(text); }};
            if (!std::strcmp(name, CLAP_EXT_PARAMS)) return &params;
            if (!std::strcmp(name, CLAP_EXT_STATE)) return &state;
            if (!std::strcmp(name, CLAP_EXT_LATENCY)) return &latency;
            if (!std::strcmp(name, CLAP_EXT_LOG)) return &log;
            return nullptr;
        };
        plugin = factory->create_plugin(factory, &host, id);
        if (!plugin || !plugin->init(plugin)) throw std::runtime_error("o plugin não abriu");
    }
    ~MiniClapHost()
    {
        stop();
        plugin->destroy(plugin);
    }
    MiniClapHost(const MiniClapHost&) = delete;
    MiniClapHost& operator=(const MiniClapHost&) = delete;

    static MiniClapHost& self(const clap_host_t* h) { return *static_cast<MiniClapHost*>(h->host_data); }

    template<class T>
    const T* extension(const char* id) const { return static_cast<const T*>(plugin->get_extension(plugin, id)); }
    const clap_plugin_params_t& params() const { return *extension<clap_plugin_params_t>(CLAP_EXT_PARAMS); }

    bool start(double rate, std::uint32_t maxFrames)
    {
        stop();
        active = plugin->activate(plugin, rate, 1, maxFrames);
        if (active) plugin->start_processing(plugin);
        return active;
    }
    void stop()
    {
        if (!active) return;
        plugin->stop_processing(plugin);
        active = false;
        plugin->deactivate(plugin);
    }

    struct Change { std::uint32_t time; clap_id id; double value; };
    struct Sound { std::vector<float> left, right; };

    // Um bloco. midi: um Program Change no início, se >= 0.
    clap_process_status block(const float* in, float* left, float* right, std::uint32_t frames,
                              const std::vector<Change>& changes = {}, int program = -1)
    {
        std::vector<clap_event_param_value_t> values;
        for (const auto& change : changes)
        {
            clap_event_param_value_t event{};
            event.header = {sizeof event, change.time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
            event.param_id = change.id;
            event.value = change.value;
            values.push_back(event);
        }
        clap_event_midi_t midi{};
        midi.header = {sizeof midi, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0};
        midi.data[0] = 0xc0;
        midi.data[1] = static_cast<std::uint8_t>(std::max(program, 0));
        std::vector<const clap_event_header_t*> list;
        if (program >= 0) list.push_back(&midi.header);
        for (const auto& event : values) list.push_back(&event.header);
        const clap_input_events_t input{&list,
            [](const clap_input_events_t* l) { return static_cast<std::uint32_t>(items(l).size()); },
            [](const clap_input_events_t* l, std::uint32_t i) { return items(l)[i]; }};
        const auto output = this->output();

        float* inputs[1] = {const_cast<float*>(in)};
        float* outputs[2] = {left, right};
        clap_audio_buffer_t source{}, target{};
        source.data32 = inputs;
        source.channel_count = 1;
        target.data32 = outputs;
        target.channel_count = 2;
        clap_process_t process{};
        process.frames_count = frames;
        process.audio_inputs = &source;
        process.audio_outputs = &target;
        process.audio_inputs_count = process.audio_outputs_count = 1;
        process.in_events = &input;
        process.out_events = &output;
        return plugin->process(plugin, &process);
    }

    void flush()
    {
        const std::vector<const clap_event_header_t*> none;
        const clap_input_events_t input{const_cast<std::vector<const clap_event_header_t*>*>(&none),
            [](const clap_input_events_t*) -> std::uint32_t { return 0; },
            [](const clap_input_events_t*, std::uint32_t) -> const clap_event_header_t* { return nullptr; }};
        const auto out = output();
        params().flush(plugin, &input, &out);
    }

    Sound play(const std::vector<float>& in, std::uint32_t size, const std::vector<Change>& changes = {})
    {
        Sound sound{std::vector<float>(in.size()), std::vector<float>(in.size())};
        for (std::uint32_t at = 0; at < in.size(); at += size)
        {
            const auto frames = std::min<std::uint32_t>(size, static_cast<std::uint32_t>(in.size()) - at);
            std::vector<Change> here;
            for (const auto& change : changes)
                if (change.time >= at && change.time < at + frames) here.push_back({change.time - at, change.id, change.value});
            if (block(in.data() + at, sound.left.data() + at, sound.right.data() + at, frames, here) == CLAP_PROCESS_ERROR)
                throw std::runtime_error("process falhou");
        }
        return sound;
    }

    Json page(const Json& request)
    {
        const auto reply = Json::parse(extension<ibifxplugin::PageExtension>(ibifxplugin::kPageExtension)->request(plugin, request.dump().c_str()));
        if (reply.contains("error")) throw std::runtime_error(reply["error"].get<std::string>());
        return reply["result"];
    }

    std::string save() const
    {
        std::string text;
        // Aos pedacinhos, como um host pode fazer.
        const clap_ostream_t stream{&text, [](const clap_ostream_t* s, const void* data, std::uint64_t size) -> std::int64_t {
            const auto count = std::min<std::uint64_t>(size, 777);
            static_cast<std::string*>(s->ctx)->append(static_cast<const char*>(data), count);
            return static_cast<std::int64_t>(count);
        }};
        if (!extension<clap_plugin_state_t>(CLAP_EXT_STATE)->save(plugin, &stream)) throw std::runtime_error("save falhou");
        return text;
    }

    bool load(const std::string& text) const
    {
        struct Source { const std::string& text; std::size_t at; } source{text, 0};
        const clap_istream_t stream{&source, [](const clap_istream_t* s, void* data, std::uint64_t size) -> std::int64_t {
            auto& from = *static_cast<Source*>(s->ctx);
            const auto count = std::min<std::uint64_t>({size, 501, from.text.size() - from.at});
            std::memcpy(data, from.text.data() + from.at, count);
            from.at += count;
            return static_cast<std::int64_t>(count);
        }};
        return extension<clap_plugin_state_t>(CLAP_EXT_STATE)->load(plugin, &stream);
    }

    clap_id find(const std::string& module, const std::string& name) const
    {
        for (std::uint32_t i = 0; i < params().count(plugin); ++i)
        {
            clap_param_info_t info{};
            if (params().get_info(plugin, i, &info) && module == info.module && name == info.name) return info.id;
        }
        return CLAP_INVALID_ID;
    }
    double value(clap_id id) const
    {
        double out = std::nan("");
        params().get_value(plugin, id, &out);
        return out;
    }

private:
    static const std::vector<const clap_event_header_t*>& items(const clap_input_events_t* list)
    {
        return *static_cast<const std::vector<const clap_event_header_t*>*>(list->ctx);
    }
    clap_output_events_t output()
    {
        return {this, [](const clap_output_events_t* list, const clap_event_header_t* event) {
            if (event->type == CLAP_EVENT_PARAM_VALUE)
            {
                const auto* change = reinterpret_cast<const clap_event_param_value_t*>(event);
                static_cast<MiniClapHost*>(list->ctx)->told[change->param_id] = change->value;
            }
            return true;
        }};
    }
};
