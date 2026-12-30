#include <array>
#include "StudioDynamics.h"
#include "NativeHost.h"

#include "GuitarTrack.h"
#include "LiveEngine.h"
#include "RigAssembly.h"
#include "TempoDetector.h"
#include "TrackReader.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{
namespace fs = std::filesystem;

using Json = NativeHost::Json;

// Um compasso de contagem antes de a música entrar.
constexpr int kCountInBeats = 4;

int integer(const Json& value, int maximum)
{
    if (!value.is_number_integer() || value < 0 || value > maximum)
        throw std::invalid_argument("Índice ou duração inválida");
    return value.get<int>();
}

std::size_t findIndex(const Json& list, const char* key, const std::string& id)
{
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i].at(key) == id) return i;
    throw std::invalid_argument("Controle ou equipamento inexistente");
}

void checkFile(const Json& value, bool nam)
{
    if (!value.is_string()) throw std::invalid_argument("Arquivo local inválido para este equipamento");
    const fs::path path(value.get<std::string>());
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extension != (nam ? ".nam" : ".wav") || !fs::is_regular_file(path)
        || fs::file_size(path) > (nam ? 32u : 4u) * 1024u * 1024u)
        throw std::invalid_argument("Arquivo local inválido para este equipamento");
}

}

// O host local resolve seleções de arquivos. Não há servidor de rede,
// leitura de stdin no callback ou transporte de amostras nesta ponte.
void NativeHost::resolveFiles(Json& config) const
{
    for (auto& item : config.at("items"))
    {
        const auto id = item.at("gearId").get<std::string>();
        if (!item.contains("filePath"))
        {
            if (const auto* cabinet = rigassembly::findFactoryCabinet(id)) item["filePath"] = (m_resources / cabinet->file).string();
            else if (id == "amp.nam" || id.starts_with("visual."))
                throw std::invalid_argument("Selecione o arquivo de NAM ou IR");
            else continue;
        }
        const bool nam = id == "amp.nam";
        if (!nam && !id.starts_with("cab.") && !id.starts_with("visual."))
            throw std::invalid_argument("Arquivo local inválido para este equipamento");
        checkFile(item.at("filePath"), nam);
        // O segundo microfone segue a mesma regra de uma IR.
        if (item.contains("micBPath"))
        {
            if (nam) throw std::invalid_argument("Arquivo local inválido para este equipamento");
            checkFile(item.at("micBPath"), false);
        }
        if (item.contains("micColorPath"))
        {
            if (nam) throw std::invalid_argument("Arquivo local inválido para este equipamento");
            checkFile(item.at("micColorPath"), false);
        }
    }
}

namespace
{
constexpr int kBlock = 128;
// Dez segundos a 48 kHz: o bastante para comparar motores sem inchar a
// linha de JSON.
constexpr std::size_t kMaxRender = 480000;

// Nome de arquivo pela hora local: 2026-12-22 15-40-03.
std::string timestamp()
{
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%d %H-%M-%S", &local);
    return text;
}

double number(const Json& request, const char* key, double minimum, double maximum)
{
    const auto& value = request.at(key);
    if (!value.is_number() || !std::isfinite(value.get<double>()) || value < minimum || value > maximum)
        throw std::invalid_argument(std::string("Valor inválido: ") + key);
    return value.get<double>();
}

const char* diState(DiLooper::State state)
{
    switch (state)
    {
        case DiLooper::State::Recording: return "recording";
        case DiLooper::State::Ready: return "ready";
        case DiLooper::State::Playing: return "playing";
        default: return "empty";
    }
}
}

struct NativeHost::Session
{
    LiveEngine live;
    std::unique_ptr<RigBindings> rig;
    AudioDevice::Mode mode;
    bool offline = false;
    fs::path recordings;
    // Estado que o motor não devolve: nome da faixa e volumes escolhidos.
    std::string trackName;
    TempoEstimate trackTempo;  // na velocidade normal da faixa
    int trackId = 0;           // muda a cada faixa aberta: a tela sabe quando pedir a onda
    bool countIn = false;
    double trackVolume = 0.8, metronomeVolume = 0.5;
    std::chrono::steady_clock::time_point recordingSince{};
    Json lastFiles = Json::array();
    // Configuração do rig atual, para voltar a ela se uma troca falhar.
    Json previous;
    // Por último: ao fechar, sai antes do motor que ele usa.
    std::unique_ptr<GuitarTrack> guitar;

    // host: de quem vêm a taxa, o bloco e a porta quando não há dispositivo.
    NativeHost& host;
    std::vector<float> hostedIn, hostedOut;

    // offline: sem dispositivo; o áudio só anda por "render" ou pelo DAW.
    Session(const Json& config, NativeHost& owner)
        : rig(std::make_unique<RigBindings>(live.chain(), config)), mode(owner.m_mode), offline(owner.m_offline),
          recordings(owner.m_recordings), host(owner)
    {
        previous = config;
        guitar = std::make_unique<GuitarTrack>(live, this->recordings);
        live.practiceSession().setMetronomeEnabled(false);
        live.practiceSession().setBackingTrackVolume(static_cast<float>(trackVolume));
        live.practiceSession().setMetronomeVolume(static_cast<float>(metronomeVolume));
        if (!run()) throw std::runtime_error(live.lastError());
    }

    ~Session()
    {
        // Uma gravação que não coube no disco não pode derrubar o programa.
        try { stopRecordings(); }
        catch (const std::exception&) {}
    }

    bool run()
    {
        if (!(offline ? live.prepareOffline(host.m_rate, host.m_block) : live.start(mode, 48000, kBlock))) return false;
        guitar->refresh();
        if (host.m_hosted)
        {
            hostedIn.assign(2 * static_cast<std::size_t>(host.m_block), 0.0f);
            hostedOut.assign(hostedIn.size(), 0.0f);
            if (host.m_rigReady) host.m_rigReady(*rig);
            host.m_gate.open();
        }
        return true;
    }

    // Antes de mexer na cadeia. run() devolve o som.
    void silence()
    {
        if (host.m_hosted) host.m_gate.close();
        live.stop();
    }

    // Troca o rig sem fechar a sessão: afinador, faixa, metrônomo e loop de
    // DI continuam. O áudio para só durante a remontagem, como ao abrir uma
    // faixa. Gravações em curso são fechadas antes.
    void rebuild(const Json& config)
    {
        stopRecordings();
        silence();
        std::string error;
        try
        {
            auto next = std::make_unique<RigBindings>(live.chain(), config);
            rig = std::move(next);
        }
        catch (const std::exception& cause)
        {
            error = cause.what();
        }
        if (!error.empty())
        {
            // A cadeia pode ter sido desmontada no meio: remonta a anterior.
            rig = std::make_unique<RigBindings>(live.chain(), previous);
            if (!run()) throw std::runtime_error(live.lastError());
            throw std::runtime_error(error);
        }
        previous = config;
        if (!run()) throw std::runtime_error(live.lastError());
    }

    void stopRecordings()
    {
        if (live.reampRecorder().isRecording()) live.reampRecorder().stop();
        if (live.practiceSession().isRecording()) live.practiceSession().stopRecording();
        guitar->finish();
    }

    // Sem dispositivo, vale a taxa pedida.
    double rate() const { return offline ? host.m_rate : live.sampleRate(); }
    double seconds(std::uint64_t samples) const { return static_cast<double>(samples) / rate(); }
    std::uint64_t samples(double seconds) const
    {
        return static_cast<std::uint64_t>(std::llround(seconds * rate()));
    }

    Json tuner() const
    {
        const auto& tuner = live.tuner();
        const bool valid = live.isTunerEnabled() && tuner.isValid();
        return {{"enabled", live.isTunerEnabled()}, {"muted", live.isTunerMuted()}, {"valid", valid},
                {"note", valid ? tuner.noteName() : ""}, {"hz", valid ? tuner.frequencyHz() : 0.f},
                {"cents", valid ? tuner.centsOff() : 0.f}};
    }

    Json practice()
    {
        auto& session = live.practiceSession();
        auto& looper = live.diLooper();
        const bool recordingTake = live.reampRecorder().isRecording();
        const bool recordingSession = session.isRecording();
        // Antes do resto: pode fechar uma gravação que encheu.
        const Json guitarState = guitar->state();
        const double elapsed = recordingTake || recordingSession
            ? std::chrono::duration<double>(std::chrono::steady_clock::now() - recordingSince).count() : 0.0;
        Json track = nullptr;
        if (session.hasBackingTrack())
        {
            Json tempo = nullptr;
            if (trackTempo.found()) tempo = {{"bpm", trackTempo.bpm}, {"steady", trackTempo.steady}, {"confidence", trackTempo.confidence}};
            track = {{"id", trackId}, {"name", trackName}, {"seconds", seconds(session.backingTrackLengthSamples())}, {"tempo", tempo}};
        }
        return {{"track", track}, {"playing", session.isPlaying()},
                {"countIn", {{"enabled", countIn}, {"left", session.countInBeatsLeft()}}}, {"position", seconds(session.positionSamples())},
                {"volume", trackVolume}, {"speed", session.trackSpeed()},
                {"loop", {{"start", seconds(session.loopStartSamples())}, {"end", seconds(session.loopEndSamples())},
                          {"enabled", session.isLoopEnabled()}}},
                {"bpm", session.bpm()}, {"firstBeat", session.firstBeatSeconds()}, {"metronome", session.isMetronomeEnabled()},
                {"metronomeVolume", metronomeVolume},
                {"drums", {{"enabled", session.isDrumsEnabled()}, {"style", session.drumStyle()},
                           {"volume", session.drumVolume()}, {"styles", drumStyles()}}},
                {"recording", {{"take", recordingTake}, {"session", recordingSession}, {"seconds", elapsed},
                               {"folder", recordings.string()}, {"files", lastFiles}}},
                {"guitar", guitarState},
                {"diLoop", {{"state", diState(looper.state())}, {"take", looper.takeSeconds()},
                            {"recorded", looper.recordedSeconds()}, {"playhead", looper.playheadSeconds()},
                            {"loop", looper.loop()}}},
                {"pickup", static_cast<int>(live.pickupMode())},
                {"pickupTone", live.pickupToneDb()}, {"pickupLevel", live.pickupLevelDb()}, {"profiling", live.moduleProfiling()}};
    }

    static Json drumStyles()
    {
        Json names = Json::array();
        for (int style = 0; style < DrumMachine::styleCount(); ++style) names.push_back(DrumMachine::styleName(style));
        return names;
    }

    // Faixa de prática. Ler o arquivo, achar o BPM e converter a taxa rodam
    // com o som ligado; o dispositivo só para para a troca do vetor. O rig
    // continua o mesmo.
    void loadTrack(const Json& request)
    {
        const fs::path path(request.at("path").get<std::string>());
        if (!trackreader::isSupported(path) || !fs::is_regular_file(path) || fs::file_size(path) > 1024ull * 1024u * 1024u)
            throw std::invalid_argument("Escolha uma faixa .wav, .mp3 ou .flac de até 1 GB");
        auto& session = live.practiceSession();
        BackingTrackPlayer::Prepared track;
        TempoEstimate tempo;
        try
        {
            auto source = trackreader::read(path);
            tempo = detectTempo(source.samples, source.sampleRate);
            track = session.prepareTrack(std::move(source));
        }
        catch (const std::exception& cause)
        {
            throw std::runtime_error(std::string("Não foi possível abrir a faixa: ") + cause.what());
        }

        stopRecordings();
        silence();
        session.adoptTrack(std::move(track), tempo);
        session.stop();
        session.seek(0);
        session.setLoopEnabled(false);
        session.setLoop(0, 0);
        const auto& source = session.backingTrackSource();
        const double songSeconds = static_cast<double>(source.samples.size()) / source.sampleRate;
        trackName = request.contains("name") ? request.at("name").get<std::string>() : path.filename().string();
        trackTempo = std::move(tempo);
        ++trackId;
        guitar->openSong(trackName, songSeconds);
        if (!run()) throw std::runtime_error(live.lastError());
    }

    // Desenho da faixa: de cada 10 ms, o pico (o maior dos dois lados) e o
    // nível médio (RMS), de 0 a 255. Numa música muito comprimida o pico é
    // quase uma linha reta; é o nível que mostra as partes. É da faixa original; na tela, vale a fração do comprimento, que
    // não muda com a velocidade.
    Json waveform()
    {
        const auto& source = live.practiceSession().backingTrackSource();
        if (source.samples.empty()) return {{"peaks", Json::array()}, {"levels", Json::array()}};
        const auto count = static_cast<std::size_t>(std::ceil(static_cast<double>(source.samples.size()) / source.sampleRate * 100.0));
        std::vector<int> peaks(std::max<std::size_t>(count, 1), 0), levels(peaks.size(), 0);
        const auto byte = [](double level) { return static_cast<int>(std::lround(std::min(level, 1.0) * 255.0)); };
        for (std::size_t bin = 0; bin < peaks.size(); ++bin)
        {
            const std::size_t from = source.samples.size() * bin / peaks.size(), to = source.samples.size() * (bin + 1) / peaks.size();
            float peak = 0.0f;
            double energy = 0.0;
            for (std::size_t i = from; i < to; ++i)
            {
                const float side = source.difference.empty() ? 0.0f : 0.5f * std::abs(source.difference[i]);
                peak = std::max(peak, std::abs(source.samples[i]) + side);
                // Média das potências dos dois lados: centro² + (diferença/2)².
                energy += static_cast<double>(source.samples[i] * source.samples[i] + side * side);
            }
            peaks[bin] = byte(static_cast<double>(peak));
            levels[bin] = byte(std::sqrt(energy / static_cast<double>(std::max<std::size_t>(to - from, 1))));
        }
        return {{"peaks", peaks}, {"levels", levels}};
    }

    // Velocidade de estudo: a faixa inteira é recalculada (TimeStretch.h),
    // então vale a mesma regra da troca de faixa: o dispositivo reinicia.
    void changeSpeed(double speed)
    {
        auto& session = live.practiceSession();
        speed = BackingTrackPlayer::clampSpeed(speed);
        if (std::abs(speed - session.trackSpeed()) < 1e-9) return;
        // Com a faixa vazia não há o que recalcular nem por que parar o som.
        if (!session.hasBackingTrack()) { session.setTrackSpeed(speed); return; }
        // O cálculo (cerca de 1,5 s para 4 minutos) roda com o som ligado;
        // o dispositivo só para para a troca do vetor.
        auto rendered = session.renderTrackAtSpeed(speed);
        stopRecordings();
        silence();
        std::string error;
        try
        {
            session.adoptTrackSpeed(speed, std::move(rendered));
        }
        catch (const std::exception& cause)
        {
            error = cause.what();
        }
        if (!run()) throw std::runtime_error(live.lastError());
        if (!error.empty()) throw std::runtime_error("Não foi possível mudar a velocidade: " + error);
    }

    Json record(const Json& request)
    {
        const auto kind = request.at("kind").get<std::string>();
        const bool on = request.at("on").get<bool>();
        auto& session = live.practiceSession();
        auto& recorder = live.reampRecorder();
        if (kind != "take" && kind != "session") throw std::invalid_argument("Gravação inválida");
        const bool active = kind == "take" ? recorder.isRecording() : session.isRecording();
        if (on == active) return lastFiles;
        if (!on)
        {
            // stop() espera o disco terminar: um engasgo curto aqui, nunca no áudio.
            if (kind == "take") recorder.stop();
            else session.stopRecording();
            return lastFiles;
        }
        fs::create_directories(recordings);
        const auto base = recordings / timestamp();
        if (kind == "take")
        {
            const auto dry = base.string() + " DI.wav", wet = base.string() + " processado.wav";
            recorder.start(dry, wet);
            lastFiles = Json::array({dry, wet});
        }
        else
        {
            const auto mix = base.string() + " sessao.wav";
            session.startRecording(mix);
            lastFiles = Json::array({mix});
        }
        recordingSince = std::chrono::steady_clock::now();
        return lastFiles;
    }

    // A guitarra gravada por cima da música (GuitarTrack.h).
    Json guitarCommand(const Json& request)
    {
        const auto command = request.at("command").get<std::string>();
        if (command == "record")
        {
            fs::create_directories(recordings);
            guitar->record(countIn ? kCountInBeats : 0, recordings / timestamp());
        }
        else if (command == "stop") guitar->finish();
        else if (command == "wave") return guitar->wave(request.at("id").get<int>());
        else if (command == "export")
        {
            const auto kind = request.at("kind").get<std::string>();
            if (kind != "mix" && kind != "guitar") throw std::invalid_argument("Exportação inválida");
            guitar->startExport(previous, kind == "mix", recordings / timestamp());
        }
        else guitar->command(command, request);
        return true;
    }

    // Ferramentas do app: afinador, prática, gravação, loop de DI, captador
    // e medição por módulo. Todas rodam aqui, na thread de controle.
    Json tool(const Json& request)
    {
        const auto action = request.at("action").get<std::string>();
        auto& session = live.practiceSession();
        auto& looper = live.diLooper();
        // Pausar fecha a gravação da guitarra. Mudar o lugar da música no meio
        // dela deixaria a tomada fora do tempo.
        if (guitar->isRecording())
        {
            if (action == "pause") { guitar->finish(); return true; }
            if (action == "seek" || action == "loop" || action == "play")
                throw std::logic_error("Pare a gravação da guitarra antes");
        }
        if (action == "tuner")
        {
            live.setTunerEnabled(request.at("enabled").get<bool>());
            live.setTunerMuted(request.at("muted").get<bool>());
        }
        else if (action == "pickup")
        {
            constexpr double trim = PickupSimulator::kTrimDb;
            const int mode = static_cast<int>(number(request, "mode", 0, PickupSimulator::kModes - 1));
            const double tone = request.contains("tone") ? number(request, "tone", -trim, trim) : live.pickupToneDb();
            const double level = request.contains("level") ? number(request, "level", -trim, trim) : live.pickupLevelDb();
            live.setPickupMode(static_cast<PickupSimulator::Mode>(mode));
            live.setPickupTrim(tone, level);
        }
        else if (action == "profile") live.setModuleProfiling(request.at("enabled").get<bool>());
        else if (action == "load") loadTrack(request);
        else if (action == "speed") changeSpeed(number(request, "speed", 0.5, 1.25));
        else if (action == "play") session.play(countIn ? kCountInBeats : 0);
        else if (action == "countIn") countIn = request.at("enabled").get<bool>();
        else if (action == "waveform") return waveform();
        else if (action == "pause") session.stop();
        else if (action == "seek")
        {
            const double end = session.hasBackingTrack() ? seconds(session.backingTrackLengthSamples()) : 24 * 3600.0;
            session.seek(samples(number(request, "seconds", 0, end)));
        }
        else if (action == "loop")
        {
            const double start = number(request, "start", 0, 24 * 3600.0), end = number(request, "end", 0, 24 * 3600.0);
            if (end < start) throw std::invalid_argument("O fim do trecho precisa vir depois do início");
            // Início igual ao fim apaga o trecho.
            session.setLoopEnabled(end > start && request.at("enabled").get<bool>());
            session.setLoop(end > start ? samples(start) : 0, end > start ? samples(end) : 0);
        }
        else if (action == "bpm") session.setBpm(static_cast<float>(number(request, "bpm", 30, 300)));
        // Com andamento achado, a grade já está no lugar: só muda qual batida é o 1.
        else if (action == "downbeat") session.markDownbeat(session.hasBackingTrack() && trackTempo.found());
        else if (action == "metronome")
        {
            metronomeVolume = number(request, "volume", 0, 1);
            session.setMetronomeVolume(static_cast<float>(metronomeVolume));
            session.setMetronomeEnabled(request.at("enabled").get<bool>());
        }
        else if (action == "drums")
        {
            session.setDrumStyle(static_cast<int>(number(request, "style", 0, DrumMachine::styleCount() - 1)));
            session.setDrumVolume(static_cast<float>(number(request, "volume", 0, 1)));
            session.setDrumsEnabled(request.at("enabled").get<bool>());
        }
        else if (action == "volume")
        {
            trackVolume = number(request, "volume", 0, 1);
            session.setBackingTrackVolume(static_cast<float>(trackVolume));
        }
        else if (action == "record") return record(request);
        else if (action == "guitar") return guitarCommand(request);
        else if (action == "diLoop")
        {
            const auto command = request.at("command").get<std::string>();
            if (command == "record") looper.startRecording();
            else if (command == "stopRecord") looper.stopRecording();
            else if (command == "play") looper.play();
            else if (command == "stop") looper.stop();
            else if (command == "clear") looper.clear();
            else if (command == "loop") looper.setLoop(request.at("loop").get<bool>());
            else throw std::invalid_argument("Comando do loop de DI inválido");
        }
        else throw std::invalid_argument("Ferramenta inválida");
        return true;
    }

    // Mesmo caminho do callback, bloco a bloco, com saída estéreo.
    Json render(const Json& request)
    {
        if (!offline) throw std::logic_error("render só existe no modo --offline");
        const auto& input = request.at("input");
        if (!input.is_array() || input.size() > kMaxRender) throw std::invalid_argument("Entrada inválida");
        Json left = Json::array(), right = Json::array();
        std::vector<float> in(2 * kBlock), out(2 * kBlock);
        for (std::size_t at = 0; at < input.size(); at += kBlock)
        {
            const auto frames = std::min<std::size_t>(kBlock, input.size() - at);
            for (std::size_t i = 0; i < frames; ++i)
            {
                if (!input[at + i].is_number()) throw std::invalid_argument("Entrada inválida");
                in[2 * i] = input[at + i].get<float>();
                in[2 * i + 1] = 0.0f;
            }
            if (!live.renderOffline(in.data(), out.data(), frames, 2)) throw std::runtime_error("Falha ao processar");
            for (std::size_t i = 0; i < frames; ++i)
            {
                left.push_back(out[2 * i]);
                right.push_back(out[2 * i + 1]);
            }
        }
        return {{"left", left}, {"right", right}};
    }

    Json state() const
    {
        const auto pending = live.chain().pendingCommandCount();
        Json items = Json::array();
        for (std::size_t i = 0; i < rig->layout().size(); ++i)
        {
            const auto& item = rig->layout()[i];
            Json values = Json::object();
            const auto& controls = item.at("controls");
            for (std::size_t p = 0; p < controls.size(); ++p)
                values[controls[p].at("key").get<std::string>()] = rig->value(i, p);
            items.push_back({{"instanceId", item.at("instanceId")}, {"gearId", item.at("gearId")},
                             {"values", values}, {"bypassed", rig->bypassed(i)}, {"solo", rig->soloed(i)}});
        }
        return {{"pending", pending}, {"sceneMask", rig->sceneMask()}, {"items", items},
                {"controls", {{"gain", rig->masterValue(0)}, {"lowCut", rig->masterValue(1)},
                              {"output", rig->masterValue(2)}}}};
    }

    // O rig que está tocando: os itens de `previous` com os valores de agora.
    Json snapshot() const
    {
        Json config = {{"items", previous.at("items")}, {"scenes", rig->scenesJson()}, {"outputDb", live.chain().outputDb()}};
        // O ganho vai e volta de dB para linear; arredondar evita sair da faixa.
        const auto master = [&](std::size_t index, double low, double high) {
            return std::clamp(std::round(static_cast<double>(rig->masterValue(index)) * 1e4) / 1e4, low, high);
        };
        config["controls"] = {{"gain", master(0, -24, 12)}, {"lowCut", master(1, 20, 250)}, {"output", master(2, -24, 12)}};
        const auto update = [&](Json& item) {
            const auto index = findIndex(rig->layout(), "instanceId", item.at("instanceId").get<std::string>());
            const auto& controls = rig->layout()[index].at("controls");
            for (std::size_t p = 0; p < controls.size(); ++p)
                item["values"][controls[p].at("key").get<std::string>()] =
                    std::clamp(rig->value(index, p), controls[p].at("min").get<float>(), controls[p].at("max").get<float>());
            item["bypassed"] = rig->bypassed(index);
        };
        for (auto& item : config["items"])
        {
            update(item);
            if (item.contains("loop")) for (auto& entry : item["loop"]) update(entry);
        }
        return config;
    }

    // Um pedaço de áudio do DAW, até o tamanho preparado.
    void renderHosted(const float* input, float* left, float* right, std::size_t frames)
    {
        for (std::size_t i = 0; i < frames; ++i) hostedIn[2 * i] = hostedIn[2 * i + 1] = input ? input[i] : 0.0f;
        const bool ok = live.renderOffline(hostedIn.data(), hostedOut.data(), frames, 2);
        for (std::size_t i = 0; i < frames; ++i)
        {
            left[i] = ok ? hostedOut[2 * i] : 0.0f;
            right[i] = ok ? hostedOut[2 * i + 1] : 0.0f;
        }
        host.m_gate.fade(left, right, frames, host.m_rate);
    }

    Json handle(const std::string& type, const Json& request)
    {
        if (type == "state") return state();
        if (type == "render") return render(request);
        if (type == "tuner") return tuner();
        if (type == "practice") return practice();
        if (type == "tool") return tool(request);
        if (type == "midi")
        {
            // Program Change vindo do host: aplica a cena ligada a ele e diz qual.
            const auto index = rig->sceneForProgram(integer(request.at("program"), 127));
            if (!index || !rig->setScene(*index)) return nullptr;
            return *index;
        }
        if (type == "meters")
        {
            const auto loud = live.analyzer().loudness();
            // Redução de ganho dos compressores e limitadores de estúdio, por item.
            Json reduction = Json::object();
            for (std::size_t i = 0; i < rig->layout().size(); ++i)
            {
                float most = -1.0f;
                for (const auto& [first, count] : rig->moduleRanges(i))
                    for (std::size_t m = first; m < first + count; ++m)
                        most = std::max(most, takeGainReductionDb(live.chain().moduleAt(m)));
                if (most >= 0) reduction[rig->layout()[i].at("instanceId").get<std::string>()] = most;
            }
            return {{"input", std::min(100.f, live.inputPeak() * 100)},
                    {"output", std::min(100.f, live.outputPeak() * 100)},
                    {"reduction", reduction},
                    {"loudness", {{"momentary", loud.momentary}, {"shortTerm", loud.shortTerm},
                                  {"integrated", loud.integrated}, {"truePeak", loud.truePeakDb}}}};
        }
        if (type == "spectrum")
        {
            std::array<float, OutputAnalyzer::kBands> bands{};
            if (!live.analyzer().spectrum(bands)) return nullptr;
            return Json(std::vector<float>(bands.begin(), bands.end()));
        }
        if (type == "resetLoudness")
        {
            live.analyzer().requestReset();
            return true;
        }
        if (type == "stats")
        {
            const auto stats = live.callbackStats();
            auto ms = [](double value) { return value > 0 ? Json(value) : Json(nullptr); };
            // Custo de cada item, somando os módulos dele (amp com loop: as
            // duas faixas). Só com a medição ligada.
            Json modules = nullptr;
            if (live.moduleProfiling())
            {
                modules = Json::array();
                for (std::size_t i = 0; i < rig->layout().size(); ++i)
                {
                    double micros = 0;
                    for (const auto& [first, count] : rig->moduleRanges(i))
                        for (std::size_t m = first; m < first + count; ++m) micros += live.moduleMicros(m);
                    modules.push_back({{"instanceId", rig->layout()[i].at("instanceId")}, {"ms", micros / 1000.0}});
                }
            }
            return {{"modules", modules},{"blocks", stats.blocks}, {"frames", stats.frames}, {"failedBlocks", nullptr},
                    {"budgetMs", ms(stats.budgetMs)}, {"latencySamples", live.chain().latencySamples()},
                    {"inputMs", ms(stats.inputBufferMs)}, {"baseMs", nullptr},
                    {"outputMs", ms(stats.outputBufferMs)}, {"overBudget", stats.overBudget},
                    {"averageMs", stats.averageMs}, {"p95Ms", stats.p95Ms}, {"p99Ms", stats.p99Ms}};
        }
        if (type == "saveScene")
            return rig->saveScene(integer(request.at("index"), 3), integer(request.at("transitionMs"), 2000));
        if (type == "setScene") return rig->setScene(integer(request.at("index"), 3));
        if (type == "scenes") return rig->scenesJson();

        bool accepted = false;
        if (type == "control")
        {
            const auto& id = request.at("id");
            accepted = rig->master(id == "gain" ? 0 : id == "lowCut" ? 1 : id == "output" ? 2 : 3,
                                  request.at("value").get<float>());
        }
        else if (type == "bypassPolicy")
            accepted = rig->policy(integer(request.at("mode"), 2), integer(request.at("seconds"), 30));
        else if (type == "solo")
            accepted = rig->solo(findIndex(rig->layout(), "instanceId", request.at("instanceId").get<std::string>()),
                                request.at("solo").get<bool>());
        else if (type == "parameter" || type == "bypass")
        {
            const auto index = findIndex(rig->layout(), "instanceId", request.at("instanceId").get<std::string>());
            if (type == "bypass") accepted = rig->bypass(index, request.at("bypassed").get<bool>());
            else
            {
                const auto control = findIndex(rig->layout()[index].at("controls"), "key",
                                               request.at("key").get<std::string>());
                accepted = rig->parameter(index, control, request.at("value").get<float>());
            }
        }
        if (!accepted) throw std::invalid_argument("Comando inválido ou fila cheia");
        return true;
    }
};

NativeHost::NativeHost(AudioDevice::Mode mode, bool offline, fs::path resources, fs::path recordings)
    : m_mode(mode), m_offline(offline), m_resources(std::move(resources)), m_recordings(std::move(recordings))
{
}

NativeHost::~NativeHost() = default;

NativeHost::Json NativeHost::handle(Json& request)
{
    const auto type = request.at("type").get<std::string>();
    if (type == "info") return RigBindings::buildInfo();
    if (type == "start")
    {
        if (m_session) throw std::logic_error("Sessão já iniciada");
        resolveFiles(request);
        m_session = std::make_unique<Session>(request, *this);
        return {{"sampleRate", m_session->rate()}};
    }
    if (type == "rebuild")
    {
        if (!m_session) throw std::logic_error("Sessão parada");
        resolveFiles(request);
        m_session->rebuild(request);
        return {{"sampleRate", m_session->rate()}};
    }
    if (type == "stop")
    {
        m_session.reset();
        return true;
    }
    if (!m_session) throw std::logic_error("Sessão parada");
    return m_session->handle(type, request);
}

std::string NativeHost::handleLine(const std::string& line)
{
    Json reply;
    try
    {
        auto request = Json::parse(line);
        reply["result"] = handle(request);
    }
    catch (const std::exception& error)
    {
        reply = {{"error", error.what()}};
    }
    return reply.dump(-1, ' ', false, Json::error_handler_t::replace);
}

void NativeHost::setHosted(double sampleRate, int blockSize, std::function<void(RigBindings&)> rigReady)
{
    if (!m_offline) throw std::logic_error("O host de plugin não usa dispositivo");
    const bool same = m_hosted && sampleRate == m_rate && blockSize == m_block;
    m_rigReady = std::move(rigReady);
    if (same) return;
    if (m_session) m_session->silence();
    m_hosted = true;
    m_rate = sampleRate;
    m_block = blockSize;
    if (m_session && !m_session->run()) throw std::runtime_error(m_session->live.lastError());
}

NativeHost::Json NativeHost::snapshot() const
{
    if (!m_session) throw std::logic_error("Sessão parada");
    auto config = m_session->snapshot();
    // A IR de fábrica viaja com o programa: o caminho dela muda de máquina
    // para máquina e é refeito ao abrir.
    for (auto& item : config["items"])
        if (const auto* cabinet = rigassembly::findFactoryCabinet(item.at("gearId").get<std::string>());
            cabinet && item.value("filePath", std::string{}) == (m_resources / cabinet->file).string())
            item.erase("filePath");
    return config;
}

std::size_t NativeHost::latencySamples() const { return m_session ? m_session->live.chain().latencySamples() : 0; }

RigBindings& NativeHost::rig() { return *m_session->rig; }

bool NativeHost::settled() const
{
    const auto& chain = m_session->live.chain();
    return chain.pendingCommandCount() == 0 && chain.pendingMidiCommandCount() == 0;
}

void NativeHost::render(const float* input, float* left, float* right, std::size_t frames)
{
    m_session->renderHosted(input, left, right, frames);
}

void NativeHost::applyWhileIdle()
{
    if (!m_session || !m_gate.idle() || settled() || !m_gate.enter()) return;
    std::array<float, 32> left{}, right{};
    render(nullptr, left.data(), right.data(), std::min<std::size_t>(left.size(), static_cast<std::size_t>(m_block)));
    m_gate.leave();
}

void NativeHost::resetSound()
{
    // Dentro do bloco: ninguém mais mexe na cadeia.
    auto& chain = m_session->live.chain();
    chain.setRealtimeActive(false);
    chain.reset();
    chain.setRealtimeActive(true);
}
