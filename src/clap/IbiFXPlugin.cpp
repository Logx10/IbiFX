#include "IbiFXPlugin.h"

#include "NativeHost.h"
#include "PluginParams.h"
#include "PluginWindow.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace
{
namespace fs = std::filesystem;
using Json = NativeHost::Json;

// O motor anda em pedaços de até 512 amostras, seja qual for o bloco do host.
// Uma mudança de automação parte o pedaço no lugar dela, com esta folga.
constexpr std::uint32_t kBlock = 512, kSlice = 32;
constexpr std::size_t kMaxState = 16 * 1024 * 1024;

const char* const kFeatures[] = {CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_DISTORTION,
                                 CLAP_PLUGIN_FEATURE_MULTI_EFFECTS, CLAP_PLUGIN_FEATURE_STEREO, nullptr};

fs::path home()
{
    if (const char* folder = std::getenv("HOME")) return folder;
    if (const char* folder = std::getenv("USERPROFILE")) return folder;
    return fs::temp_directory_path();
}

#if defined(IBIFX_CLAP_WINDOW)
// Os NAM e IR escolhidos na tela do plugin. O projeto do DAW aponta para
// eles, então não podem morar no cache, que o sistema apaga quando quer.
fs::path filesFolder()
{
    if (const char* folder = std::getenv("IBIFX_PLUGIN_FILES")) return folder;
#if defined(__APPLE__)
    return home() / "Library/Application Support/IbiFX/arquivos";
#elif defined(_WIN32)
    if (const char* local = std::getenv("LOCALAPPDATA")) return fs::path(local) / "IbiFX" / "plugin";
    return home() / "IbiFX" / "plugin";
#else
    return home() / ".local/share/IbiFX/arquivos";
#endif
}
#endif

// irs/Factory e web/: dentro do pacote .clap no macOS; na pasta do projeto,
// ao rodar direto do build.
fs::path resourcesFolder(const fs::path& plugin)
{
    if (const char* folder = std::getenv("IBIFX_RESOURCES")) return folder;
    if (fs::exists(plugin / "Contents/Resources/irs/Factory")) return plugin / "Contents/Resources";
    for (auto folder = plugin.parent_path(); !folder.empty(); folder = folder.parent_path())
    {
        if (fs::exists(folder / "irs/Factory")) return folder;
        if (folder == folder.root_path()) break;
    }
    return plugin.parent_path();
}

// O rig com que a tela do Studio abre.
Json firstRig()
{
    return {{"items", Json::array({{{"instanceId", "main-amp"}, {"gearId", "amp.brit-800"}, {"values", Json::object()}, {"bypassed", false}},
                                   {{"instanceId", "main-cab"}, {"gearId", "cab.factory.brit-4x12-closed"}, {"values", Json::object()}, {"bypassed", false}}})},
            {"controls", {{"gain", -12}, {"lowCut", 100}, {"output", -6}}}, {"outputDb", 0}, {"scenes", Json::array()}};
}

class Plugin
{
public:
    Plugin(const clap_host_t* owner, const fs::path& path)
        : m_clapHost(owner), m_resources(resourcesFolder(path)),
          m_engine(AudioDevice::Mode::Duplex, true, m_resources, home() / "Music" / "IbiFX")
    {
        clap.desc = &ibifxplugin::descriptor;
        clap.plugin_data = this;
        clap.init = [](const clap_plugin_t* p) { return self(p).init(); };
        clap.destroy = [](const clap_plugin_t* p) { delete &self(p); };
        clap.activate = [](const clap_plugin_t* p, double rate, uint32_t, uint32_t) { return self(p).activate(rate); };
        clap.deactivate = [](const clap_plugin_t* p) { self(p).deactivate(); };
        clap.start_processing = [](const clap_plugin_t* p) { return self(p).m_active; };
        clap.stop_processing = [](const clap_plugin_t*) {};
        clap.reset = [](const clap_plugin_t* p) { self(p).reset(); };
        clap.process = [](const clap_plugin_t* p, const clap_process_t* block) { return self(p).process(block); };
        clap.get_extension = [](const clap_plugin_t*, const char* id) { return extension(id); };
        clap.on_main_thread = [](const clap_plugin_t* p) { self(p).onMainThread(); };
    }

    clap_plugin_t clap{};

private:
    static Plugin& self(const clap_plugin_t* plugin) { return *static_cast<Plugin*>(plugin->plugin_data); }

    template<class T>
    const T* hostExtension(const char* id) const
    {
        return static_cast<const T*>(m_clapHost->get_extension(m_clapHost, id));
    }

    // Nada do C++ pode atravessar a fronteira do host.
    template<class Work>
    bool guarded(const char* what, Work work) noexcept
    {
        try { work(); return true; }
        catch (const std::exception& error) { report(what, error.what()); }
        catch (...) { report(what, "erro desconhecido"); }
        return false;
    }

    void report(const char* what, const char* detail) noexcept
    {
        char text[512];
        std::snprintf(text, sizeof text, "IbiFX: %s: %s", what, detail);
        if (m_log && m_log->log) m_log->log(m_clapHost, CLAP_LOG_ERROR, text);
        else std::fprintf(stderr, "%s\n", text);
    }

    // ------------------------------------------------------------- vida

    bool init()
    {
        m_log = hostExtension<clap_host_log_t>(CLAP_EXT_LOG);
        m_hostParams = hostExtension<clap_host_params_t>(CLAP_EXT_PARAMS);
        m_hostState = hostExtension<clap_host_state_t>(CLAP_EXT_STATE);
        m_hostLatency = hostExtension<clap_host_latency_t>(CLAP_EXT_LATENCY);
        return guarded("não foi possível abrir", [&] {
            prepare(48000.0);
            command("start", firstRig());
            m_published = m_live;
            markKnown();
        });
    }

    void prepare(double rate)
    {
        m_engine.setHosted(rate, static_cast<int>(kBlock), [this](RigBindings& rig) { rigReady(rig); });
    }

    bool activate(double rate)
    {
        m_active = guarded("não foi possível preparar o áudio", [&] {
            if (!(rate >= 8000 && rate <= 384000)) throw std::invalid_argument("taxa de amostragem não suportada");
            prepare(rate);
        });
        if (m_active)
        {
            const auto latency = m_engine.latencySamples();
            const bool changed = latency != m_latency;
            m_latency = latency;
            if (changed && m_hostLatency && m_hostLatency->changed) m_hostLatency->changed(m_clapHost);
        }
        return m_active;
    }

    void deactivate()
    {
        m_active = false;
        guarded("parâmetros", [&] { publish(); });
    }

    // Com a porta fechada: a thread de áudio não está vendo a tabela.
    void rigReady(const RigBindings& rig)
    {
        m_live = pluginParams(rig.layout());
        for (auto& param : m_live) param.reported = static_cast<float>(value(rig, param));
        markKnown();
    }

    // ------------------------------------------------------- parâmetros

    double value(const PluginParam& param) { return value(m_engine.rig(), param); }
    double value(const RigBindings& rig, const PluginParam& param) const
    {
        switch (param.kind)
        {
            case PluginParam::Kind::Master: return static_cast<double>(rig.masterValue(param.control));
            case PluginParam::Kind::Scene: return m_scene.load(std::memory_order_relaxed);
            case PluginParam::Kind::Bypass: return rig.bypassed(param.item) ? 1.0 : 0.0;
            case PluginParam::Kind::Control: break;
        }
        return static_cast<double>(rig.value(param.item, param.control));
    }

    static const PluginParam* find(const std::vector<PluginParam>& list, clap_id id)
    {
        for (const auto& param : list) if (param.id == id) return &param;
        return nullptr;
    }

    void markKnown()
    {
        for (auto& param : m_live) param.known = find(m_published, param.id) != nullptr;
    }

    bool sameShape() const
    {
        return m_live.size() == m_published.size()
            && std::equal(m_live.begin(), m_live.end(), m_published.begin(),
                          [](const auto& a, const auto& b) { return a.sameShape(b); });
    }

    // Lista nova só com o plugin desativado. Ativo, o host é avisado para
    // reiniciar; até lá, os botões que continuam no rig seguem valendo.
    void publish()
    {
        if (sameShape()) return;
        m_published = m_live;
        if (m_engine.gate().enter())
        {
            markKnown();
            m_engine.gate().leave();
        }
        if (m_hostParams && m_hostParams->rescan) m_hostParams->rescan(m_clapHost, CLAP_PARAM_RESCAN_ALL);
    }

    void rigChanged()
    {
        if (!sameShape() || m_engine.latencySamples() != m_latency)
        {
            if (m_active) m_clapHost->request_restart(m_clapHost);
            else publish();
        }
        if (m_hostParams && m_hostParams->rescan) m_hostParams->rescan(m_clapHost, CLAP_PARAM_RESCAN_VALUES);
    }

    void dirty()
    {
        if (m_hostState && m_hostState->mark_dirty) m_hostState->mark_dirty(m_clapHost);
    }

    // --- dono do bloco ---

    void apply(const clap_event_header_t* event)
    {
        if (event->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
        if (event->type == CLAP_EVENT_MIDI)
        {
            const auto* midi = reinterpret_cast<const clap_event_midi_t*>(event);
            // Program Change troca a cena, como no Studio.
            if ((midi->data[0] & 0xf0) != 0xc0) return;
            m_program.store(midi->data[1] & 0x7f, std::memory_order_relaxed);
            m_clapHost->request_callback(m_clapHost);
            return;
        }
        if (event->type != CLAP_EVENT_PARAM_VALUE) return;
        const auto* change = reinterpret_cast<const clap_event_param_value_t*>(event);
        if (!std::isfinite(change->value)) return;
        for (auto& param : m_live)
        {
            if (param.id != change->param_id) continue;
            const auto target = static_cast<float>(std::clamp(change->value, param.minimum, param.maximum));
            constexpr auto from = RigBindings::From::Audio;
            auto& rig = m_engine.rig();
            bool taken = true;
            switch (param.kind)
            {
                case PluginParam::Kind::Master: taken = rig.master(param.control, target, from); break;
                case PluginParam::Kind::Bypass: taken = rig.bypass(param.item, target >= 0.5f, from); break;
                case PluginParam::Kind::Control:
                    taken = rig.parameter(param.item, param.control, param.stepped() ? std::round(target) : target, from);
                    break;
                case PluginParam::Kind::Scene:
                    // A cena usa a fila do controle: quem a chama é a outra thread.
                    m_sceneWanted.store(static_cast<int>(target), std::memory_order_relaxed);
                    m_clapHost->request_callback(m_clapHost);
                    break;
            }
            if (taken) param.reported = target;
            return;
        }
    }

    // Conta ao host o que mudou por outro caminho: a tela, uma cena, MIDI.
    void tell(const clap_output_events_t* out)
    {
        if (!out || !m_engine.settled()) return;
        for (auto& param : m_live)
        {
            const auto now = static_cast<float>(value(param));
            // A folga cobre a conta de ida e volta entre dB e ganho.
            if (!param.known || std::abs(now - param.reported) <= 1e-4f * static_cast<float>(param.maximum - param.minimum)) continue;
            clap_event_param_value_t event{};
            event.header = {sizeof event, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
            event.param_id = param.id;
            event.note_id = event.port_index = event.channel = event.key = -1;
            event.value = std::clamp(static_cast<double>(now), param.minimum, param.maximum);
            if (!out->try_push(out, &event.header)) return;
            param.reported = now;
        }
    }

    clap_process_status process(const clap_process_t* block)
    {
        if (!m_active || !block || block->audio_inputs_count < 1 || block->audio_outputs_count < 1) return CLAP_PROCESS_ERROR;
        const auto& input = block->audio_inputs[0];
        auto& output = block->audio_outputs[0];
        if (input.channel_count < 1 || output.channel_count < 2 || !input.data32 || !output.data32
            || !input.data32[0] || !output.data32[0] || !output.data32[1])
            return CLAP_PROCESS_ERROR;
        const float* in = input.data32[0];
        float* left = output.data32[0];
        float* right = output.data32[1];
        const std::uint32_t frames = block->frames_count;
        output.constant_mask = 0;

        auto& gate = m_engine.gate();
        gate.beat();
        if (!gate.enter())
        {
            // O rig está sendo trocado agora; a rampa já desceu.
            std::fill_n(left, frames, 0.0f);
            std::fill_n(right, frames, 0.0f);
            return CLAP_PROCESS_CONTINUE;
        }
        const auto* events = block->in_events;
        const std::uint32_t count = events ? events->size(events) : 0;
        std::uint32_t next = 0;
        for (std::uint32_t at = 0; at < frames;)
        {
            std::uint32_t end = std::min(frames, at + kBlock);
            for (; next < count; ++next)
            {
                const auto* event = events->get(events, next);
                if (event && event->time > at)
                {
                    // Vale no próximo pedaço, que começa nele ou logo depois.
                    end = std::min(end, std::max(event->time, at + kSlice));
                    break;
                }
                if (event) apply(event);
            }
            m_engine.render(in + at, left + at, right + at, end - at);
            at = end;
        }
        for (; next < count; ++next)
            if (const auto* event = events->get(events, next)) apply(event);
        tell(block->out_events);
        gate.leave();
        return CLAP_PROCESS_CONTINUE;
    }

    void flush(const clap_input_events_t* in, const clap_output_events_t* out)
    {
        auto& gate = m_engine.gate();
        if (!gate.enter()) return;
        const std::uint32_t count = in ? in->size(in) : 0;
        for (std::uint32_t i = 0; i < count; ++i)
            if (const auto* event = in->get(in, i)) apply(event);
        // Com o host parado ninguém vai consumir a fila: um pedaço de silêncio.
        if (gate.idle() && !m_engine.settled())
        {
            std::array<float, kSlice> left{}, right{};
            m_engine.render(nullptr, left.data(), right.data(), kSlice);
        }
        tell(out);
        gate.leave();
    }

    void reset()
    {
        if (!m_engine.gate().enter()) return;
        m_engine.resetSound();
        m_engine.gate().leave();
    }

    // ------------------------------------------------- thread principal

    void onMainThread()
    {
        const int program = m_program.exchange(-1, std::memory_order_relaxed);
        const int wanted = m_sceneWanted.exchange(0, std::memory_order_relaxed);
        guarded("cena", [&] {
            if (program >= 0)
            {
                const auto index = command("midi", {{"program", program}});
                if (index.is_number_integer()) sceneChanged(index.get<int>());
            }
            // Uma cena que não existe no preset é ignorada, como no pedal.
            if (wanted > 0 && command("setScene", {{"index", wanted - 1}}).get<bool>()) sceneChanged(wanted - 1);
        });
    }

    void sceneChanged(int index)
    {
        m_scene.store(index + 1, std::memory_order_relaxed);
        if (m_window) m_window->notify("ibifx-scene", index);
    }

    // Um pedido ao motor; o erro dele vira exceção.
    Json command(const char* type, Json request)
    {
        request["type"] = type;
        auto reply = Json::parse(m_engine.handleLine(request.dump()));
        if (reply.contains("error")) throw std::runtime_error(reply.at("error").get<std::string>());
        return reply.at("result");
    }

    // O que a tela pede. O motor é o do Studio; o que muda é que aqui a
    // sessão é do plugin: a tela entra e sai, e o som continua.
    std::string page(const std::string& line)
    {
        Json request;
        try
        {
            request = Json::parse(line);
            const auto type = request.at("type").get<std::string>();
            if (type == "stop") return R"({"result":true})";
            if (type == "rig")
            {
                auto rig = m_engine.snapshot();
                rig["name"] = m_name;
                rig["problem"] = m_problem;
                rig["sampleRate"] = m_engine.sampleRate();
                return Json{{"result", rig}}.dump();
            }
            if (type == "name")
            {
                const auto name = request.at("name").get<std::string>().substr(0, 256);
                if (name != m_name) { m_name = name; dirty(); }
                return R"({"result":true})";
            }
            const bool structure = type == "start" || type == "rebuild";
            if (structure) request["type"] = "rebuild";
            auto reply = m_engine.handleLine(structure ? request.dump() : line);
            const bool ok = !reply.starts_with("{\"error\"");
            if (structure && ok)
            {
                if (request.contains("name")) m_name = request.at("name").get<std::string>();
                m_unreadable.clear();
                m_problem.clear();
                rigChanged();
                dirty();
            }
            else if (type == "setScene" && ok)
                m_scene.store(request.at("index").get<int>() + 1, std::memory_order_relaxed);
            else if (type == "saveScene" && ok) dirty();
            // Um botão mexido com o host parado: aplica já e conta a ele.
            if (type == "parameter" || type == "bypass" || type == "control" || type == "setScene" || type == "solo")
            {
                m_engine.applyWhileIdle();
                if (m_hostParams && m_hostParams->request_flush) m_hostParams->request_flush(m_clapHost);
            }
            return reply;
        }
        catch (const std::exception& error)
        {
            return Json{{"error", error.what()}}.dump(-1, ' ', false, Json::error_handler_t::replace);
        }
    }

    // ----------------------------------------------------------- estado

    std::string save() const
    {
        // Um projeto cujo NAM sumiu do disco não abre; salvar de novo não
        // pode trocar o rig da pessoa pelo de fábrica.
        if (!m_unreadable.empty()) return m_unreadable;
        return Json{{"ibifx", 1}, {"name", m_name}, {"rig", m_engine.snapshot()}}
            .dump(-1, ' ', false, Json::error_handler_t::replace);
    }

    bool load(const std::string& text)
    {
        const bool ok = guarded("o rig do projeto não abriu", [&] {
            try
            {
                const auto state = Json::parse(text);
                if (state.at("ibifx").get<int>() != 1) throw std::runtime_error("feito por uma versão mais nova do IbiFX");
                const auto& rig = state.at("rig");
                command("rebuild", {{"items", rig.at("items")}, {"controls", rig.at("controls")},
                                    {"outputDb", rig.at("outputDb")}, {"scenes", rig.at("scenes")}});
                m_name = state.value("name", std::string("Meu rig"));
                m_unreadable.clear();
                m_problem.clear();
            }
            catch (const std::exception& error)
            {
                m_unreadable = text;
                m_problem = error.what();
                throw;
            }
        });
        m_scene.store(0, std::memory_order_relaxed);
        rigChanged();
        if (m_window) m_window->notify("ibifx-rig", 0);
        return ok;
    }

    // --------------------------------------------------------- extensões

    static const void* extension(const char* id)
    {
        const std::string_view name = id ? id : "";
        if (name == CLAP_EXT_AUDIO_PORTS) return &kAudioPorts;
        if (name == CLAP_EXT_NOTE_PORTS) return &kNotePorts;
        if (name == CLAP_EXT_LATENCY) return &kLatency;
        if (name == CLAP_EXT_PARAMS) return &kParams;
        if (name == CLAP_EXT_STATE) return &kState;
#if defined(IBIFX_CLAP_WINDOW)
        if (name == CLAP_EXT_GUI) return &kGui;
#endif
        if (name == ibifxplugin::kPageExtension) return &kPage;
        return nullptr;
    }

    static void copy(char* target, std::size_t size, const std::string& text)
    {
        std::snprintf(target, size, "%s", text.c_str());
    }

    static const clap_plugin_audio_ports_t kAudioPorts;
    static const clap_plugin_note_ports_t kNotePorts;
    static const clap_plugin_latency_t kLatency;
    static const clap_plugin_params_t kParams;
    static const clap_plugin_state_t kState;
#if defined(IBIFX_CLAP_WINDOW)
    static const clap_plugin_gui_t kGui;
#endif
    static const ibifxplugin::PageExtension kPage;

    const clap_host_t* m_clapHost;
    const clap_host_log_t* m_log = nullptr;
    const clap_host_params_t* m_hostParams = nullptr;
    const clap_host_state_t* m_hostState = nullptr;
    const clap_host_latency_t* m_hostLatency = nullptr;

    fs::path m_resources;
    NativeHost m_engine;
    bool m_active = false;
    std::size_t m_latency = 0;
    std::string m_name = "Meu rig", m_unreadable, m_problem, m_reply;

    std::vector<PluginParam> m_live;       // o rig de agora; a porta protege
    std::vector<PluginParam> m_published;  // o que o host conhece
    std::atomic<int> m_program{-1}, m_sceneWanted{0}, m_scene{0};

    // Por último: a janela fala com tudo acima.
    std::unique_ptr<PluginWindow> m_window;
#if defined(IBIFX_CLAP_WINDOW)
    std::uint32_t m_width = PluginWindow::kWidth, m_height = PluginWindow::kHeight;
#endif
};

const clap_plugin_audio_ports_t Plugin::kAudioPorts = {
    [](const clap_plugin_t*, bool) -> uint32_t { return 1; },
    [](const clap_plugin_t*, uint32_t index, bool isInput, clap_audio_port_info_t* info) {
        if (index != 0 || !info) return false;
        *info = {};
        copy(info->name, sizeof info->name, isInput ? "Guitarra" : "IbiFX");
        info->flags = CLAP_AUDIO_PORT_IS_MAIN;
        info->channel_count = isInput ? 1 : 2;
        info->port_type = isInput ? CLAP_PORT_MONO : CLAP_PORT_STEREO;
        info->in_place_pair = CLAP_INVALID_ID;
        return true;
    }};

// Só para o Program Change das cenas.
const clap_plugin_note_ports_t Plugin::kNotePorts = {
    [](const clap_plugin_t*, bool isInput) -> uint32_t { return isInput ? 1 : 0; },
    [](const clap_plugin_t*, uint32_t index, bool isInput, clap_note_port_info_t* info) {
        if (index != 0 || !isInput || !info) return false;
        *info = {};
        info->supported_dialects = info->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;
        copy(info->name, sizeof info->name, "Cenas (Program Change)");
        return true;
    }};

const clap_plugin_latency_t Plugin::kLatency = {
    [](const clap_plugin_t* plugin) { return static_cast<uint32_t>(self(plugin).m_latency); }};

const clap_plugin_params_t Plugin::kParams = {
    [](const clap_plugin_t* plugin) { return static_cast<uint32_t>(self(plugin).m_published.size()); },
    [](const clap_plugin_t* plugin, uint32_t index, clap_param_info_t* info) {
        const auto& list = self(plugin).m_published;
        if (index >= list.size() || !info) return false;
        const auto& param = list[index];
        *info = {};
        info->id = param.id;
        info->flags = CLAP_PARAM_IS_AUTOMATABLE;
        if (param.stepped()) info->flags |= CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM;
        copy(info->name, sizeof info->name, param.name);
        copy(info->module, sizeof info->module, param.module);
        info->min_value = param.minimum;
        info->max_value = param.maximum;
        info->default_value = param.initial;
        return true;
    },
    [](const clap_plugin_t* plugin, clap_id id, double* out) {
        auto& owner = self(plugin);
        if (!out) return false;
        if (const auto* live = find(owner.m_live, id)) *out = std::clamp(owner.value(*live), live->minimum, live->maximum);
        // Um botão que saiu do rig, até o host reler a lista, vale o inicial.
        else if (const auto* gone = find(owner.m_published, id)) *out = gone->initial;
        else return false;
        return true;
    },
    [](const clap_plugin_t* plugin, clap_id id, double value, char* out, uint32_t size) {
        const auto* param = find(self(plugin).m_published, id);
        if (!param || !out || size == 0) return false;
        if (param->stepped())
        {
            const auto last = static_cast<double>(param->choices.size() - 1);
            copy(out, size, param->choices[static_cast<std::size_t>(std::clamp(std::round(value - param->minimum), 0.0, last))]);
        }
        else std::snprintf(out, size, param->maximum - param->minimum >= 50 ? "%.0f" : "%.2f", value);
        return true;
    },
    [](const clap_plugin_t* plugin, clap_id id, const char* text, double* out) {
        const auto* param = find(self(plugin).m_published, id);
        if (!param || !text || !out) return false;
        for (std::size_t i = 0; i < param->choices.size(); ++i)
            if (param->choices[i] == text) { *out = param->minimum + static_cast<double>(i); return true; }
        char* end = nullptr;
        const double value = std::strtod(text, &end);
        if (end == text || !std::isfinite(value)) return false;
        *out = std::clamp(value, param->minimum, param->maximum);
        return true;
    },
    [](const clap_plugin_t* plugin, const clap_input_events_t* in, const clap_output_events_t* out) { self(plugin).flush(in, out); }};

const clap_plugin_state_t Plugin::kState = {
    [](const clap_plugin_t* plugin, const clap_ostream_t* stream) {
        auto& owner = self(plugin);
        bool written = false;
        owner.guarded("não foi possível guardar o rig", [&] {
            const auto text = owner.save();
            std::size_t at = 0;
            while (at < text.size())
            {
                const auto count = stream->write(stream, text.data() + at, text.size() - at);
                if (count <= 0) return;
                at += static_cast<std::size_t>(count);
            }
            written = true;
        });
        return written;
    },
    [](const clap_plugin_t* plugin, const clap_istream_t* stream) {
        auto& owner = self(plugin);
        std::string text;
        const bool read = owner.guarded("não foi possível ler o rig", [&] {
            std::array<char, 4096> part{};
            for (;;)
            {
                const auto count = stream->read(stream, part.data(), part.size());
                if (count < 0) throw std::runtime_error("leitura interrompida");
                if (count == 0) return;
                text.append(part.data(), static_cast<std::size_t>(count));
                if (text.size() > kMaxState) throw std::runtime_error("estado grande demais");
            }
        });
        return read && owner.load(text);
    }};

#if defined(IBIFX_CLAP_WINDOW)
const clap_plugin_gui_t Plugin::kGui = {
    [](const clap_plugin_t*, const char* api, bool floating) { return !floating && api && std::strcmp(api, CLAP_WINDOW_API_COCOA) == 0; },
    [](const clap_plugin_t*, const char** api, bool* floating) {
        *api = CLAP_WINDOW_API_COCOA;
        *floating = false;
        return true;
    },
    [](const clap_plugin_t* plugin, const char* api, bool floating) {
        auto& owner = self(plugin);
        if (owner.m_window || floating || !api || std::strcmp(api, CLAP_WINDOW_API_COCOA) != 0) return false;
        owner.guarded("a tela não abriu", [&] {
            auto web = owner.m_resources / "web";
            if (!fs::exists(web / "index.html")) web = owner.m_resources / "apps/web/dist";
            owner.m_window = PluginWindow::open({web, filesFolder(), home() / "Music/IbiFX/Presets",
                                                 [&owner](const std::string& line) { return owner.page(line); }});
        });
        return owner.m_window != nullptr;
    },
    [](const clap_plugin_t* plugin) { self(plugin).m_window.reset(); },
    [](const clap_plugin_t*, double) { return false; },  // Cocoa trabalha em pontos
    [](const clap_plugin_t* plugin, uint32_t* width, uint32_t* height) {
        *width = self(plugin).m_width;
        *height = self(plugin).m_height;
        return true;
    },
    [](const clap_plugin_t*) { return true; },
    [](const clap_plugin_t*, clap_gui_resize_hints_t* hints) {
        *hints = {true, true, false, 0, 0};
        return true;
    },
    [](const clap_plugin_t*, uint32_t* width, uint32_t* height) {
        *width = std::max(*width, PluginWindow::kMinWidth);
        *height = std::max(*height, PluginWindow::kMinHeight);
        return true;
    },
    [](const clap_plugin_t* plugin, uint32_t width, uint32_t height) {
        auto& owner = self(plugin);
        owner.m_width = width;
        owner.m_height = height;
        if (owner.m_window) owner.m_window->resize(width, height);
        return true;
    },
    [](const clap_plugin_t* plugin, const clap_window_t* window) {
        auto& owner = self(plugin);
        return owner.m_window && window && window->cocoa && owner.m_window->attach(window->cocoa);
    },
    [](const clap_plugin_t*, const clap_window_t*) { return false; },
    [](const clap_plugin_t*, const char*) {},
    [](const clap_plugin_t* plugin) { if (auto& window = self(plugin).m_window) window->show(true); return true; },
    [](const clap_plugin_t* plugin) { if (auto& window = self(plugin).m_window) window->show(false); return true; }};
#endif

const ibifxplugin::PageExtension Plugin::kPage = {[](const clap_plugin_t* plugin, const char* line) {
    auto& owner = self(plugin);
    owner.m_reply = owner.page(line ? line : "");
    return owner.m_reply.c_str();
}};
}

namespace ibifxplugin
{
const clap_plugin_descriptor_t descriptor = {
    CLAP_VERSION, "com.ibifx.studio", "IbiFX", "IbiFX", "https://github.com/Logx10/IbiFX", "", "", IBIFX_VERSION,
    "Pedais, amplificadores e caixas de guitarra", kFeatures};

const clap_plugin_t* create(const clap_host_t* host, const std::filesystem::path& pluginPath)
{
    return &(new Plugin(host, pluginPath))->clap;
}
}
