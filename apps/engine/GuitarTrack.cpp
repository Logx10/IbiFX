#include "GuitarTrack.h"

#include "Resampler.h"
#include "Scene.h"
#include "WavFile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace
{
namespace fs = std::filesystem;

constexpr int kBlock = 128;
constexpr double kMinimumTake = 0.1;
constexpr double kMinimumPiece = 0.02;
constexpr std::size_t kUndoSteps = 200;
// Na repetição, quanto de som além das bordas cada volta guarda.
constexpr double kLoopMargin = 0.5;
// Sem limite de fim, uma repetição grava até isto.
constexpr double kLoopRecording = 10.0 * 60.0;
// Folga depois do fim da música: a última nota ainda soa.
constexpr double kTail = 3.0;

double number(const RigBindings::Json& request, const char* key, double minimum, double maximum)
{
    const auto& value = request.at(key);
    if (!value.is_number() || !std::isfinite(value.get<double>()) || value < minimum || value > maximum)
        throw std::invalid_argument(std::string("Valor inválido: ") + key);
    return value.get<double>();
}

// Duas gravações no mesmo segundo teriam o mesmo nome: a segunda ganha um número.
fs::path unused(const fs::path& base, const std::string& ending)
{
    auto path = base;
    path += ending;
    for (int i = 2; fs::exists(path); ++i)
    {
        path = base;
        path += " (" + std::to_string(i) + ")" + ending;
    }
    return path;
}

fs::path notesOf(fs::path wav)
{
    return wav.replace_extension(".json");
}

// Primeiro ao lado, depois no lugar: uma queda no meio não perde a anotação.
void writeNotes(const fs::path& path, const RigBindings::Json& notes)
{
    auto part = path;
    part += ".part";
    {
        std::ofstream stream(part, std::ios::trunc);
        stream << notes.dump(1, ' ', false, RigBindings::Json::error_handler_t::replace);
        if (!stream) throw std::runtime_error("Não foi possível guardar a guitarra em disco");
    }
    fs::rename(part, path);
}
}

GuitarTrack::GuitarTrack(LiveEngine& live, fs::path folder) : m_live(live), m_folder(std::move(folder)) {}

GuitarTrack::~GuitarTrack()
{
    if (!m_export) return;
    m_export->cancel = true;
    if (m_export->thread.joinable()) m_export->thread.join();
}

std::int64_t GuitarTrack::samples(double seconds) const
{
    return std::llround(seconds * m_rate);
}

double GuitarTrack::seconds(std::int64_t samples) const
{
    return static_cast<double>(samples) / m_rate;
}

double GuitarTrack::usedSeconds() const
{
    std::size_t total = 0;
    for (const auto& recording : m_recordings) total += recording.samples->size();
    return static_cast<double>(total) / m_rate;
}

std::pair<const GuitarTrack::Recording*, const GuitarTrack::Take*> GuitarTrack::find(int id) const
{
    for (const auto& recording : m_recordings)
        for (const auto& take : recording.takes)
            if (take.id == id) return {&recording, &take};
    return {nullptr, nullptr};
}

std::vector<GuitarLane::Clip> GuitarTrack::clips() const
{
    std::vector<GuitarLane::Clip> clips;
    for (const auto& piece : m_montage.pieces)
        if (const auto [recording, take] = find(piece.take); take)
            clips.push_back({recording->samples, take->origin, piece.start, piece.end});
    return clips;
}

void GuitarTrack::publish()
{
    auto& session = m_live.practiceSession();
    session.guitar().setAdvance(samples(m_offsetMs / 1000.0));
    const bool fits = std::abs(m_montage.speed - session.trackSpeed()) < 1e-9;
    session.guitar().play(m_listen && fits ? clips() : std::vector<GuitarLane::Clip>{});
}

template <class Change>
void GuitarTrack::edit(const Change& change)
{
    Montage next = m_montage;
    change(next);
    if (next == m_montage) return;
    m_undo.push_back(std::exchange(m_montage, std::move(next)));
    if (m_undo.size() > kUndoSteps) m_undo.erase(m_undo.begin());
    m_redo.clear();
    publish();
    saveMontage();
}

void GuitarTrack::place(Montage& montage, const Recording& recording, const Take& take, std::int64_t start, std::int64_t end)
{
    if (std::abs(montage.speed - recording.speed) > 1e-9)
    {
        montage.pieces.clear();
        montage.speed = recording.speed;
    }
    std::vector<Piece> kept;
    for (const auto& piece : montage.pieces)
    {
        if (piece.end <= start || piece.start >= end)
        {
            kept.push_back(piece);
            continue;
        }
        if (piece.start < start) kept.push_back({piece.id, piece.take, piece.start, start});
        if (piece.end > end) kept.push_back({m_nextPiece++, piece.take, end, piece.end});
    }
    kept.push_back({m_nextPiece++, take.id, start, end});
    // Sobras menores que um fade não são nada que alguém queira ouvir.
    std::erase_if(kept, [&](const Piece& piece) { return piece.end - piece.start < samples(kMinimumPiece); });
    std::sort(kept.begin(), kept.end(), [](const Piece& a, const Piece& b) { return a.start < b.start; });
    montage.pieces = std::move(kept);
}

std::int64_t GuitarTrack::position() const
{
    return static_cast<std::int64_t>(m_live.practiceSession().positionSamples());
}

void GuitarTrack::refresh()
{
    const double rate = m_live.sampleRate();
    if (rate > 0.0 && rate != m_rate)
    {
        const double scale = rate / m_rate;
        const auto rescale = [scale](std::int64_t& position) { position = std::llround(static_cast<double>(position) * scale); };
        for (auto& recording : m_recordings)
        {
            recording.samples = std::make_shared<const std::vector<float>>(resampleLong(*recording.samples, m_rate, rate));
            for (auto& take : recording.takes)
                for (auto* position : {&take.origin, &take.from, &take.to, &take.start, &take.end}) rescale(*position);
        }
        const auto rescaleAll = [&](Montage& montage) {
            for (auto& piece : montage.pieces)
            {
                rescale(piece.start);
                rescale(piece.end);
            }
        };
        rescaleAll(m_montage);
        for (auto* history : {&m_undo, &m_redo})
            for (auto& montage : *history) rescaleAll(montage);
        m_rate = rate;
    }
    publish();
}

void GuitarTrack::openSong(const std::string& name, double songSeconds)
{
    m_recordings.clear();
    m_montage = {};
    m_undo.clear();
    m_redo.clear();
    m_nextId = m_nextPiece = 1;
    m_song = name;
    m_songSeconds = songSeconds;
    publish();

    // Antes das gravações: diz quais tomadas foram descartadas.
    try { loadMontage(); }
    catch (const std::exception&) { m_montage = {}; }
    const bool assembled = !m_montage.pieces.empty() || !m_montage.removed.empty();

    std::vector<fs::path> notes;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(m_folder, error))
        if (entry.path().extension() == ".json" && entry.path().stem().string().ends_with(" guitarra")) notes.push_back(entry.path());
    // O nome começa pela data: a ordem é a das gravações.
    std::sort(notes.begin(), notes.end());
    for (const auto& path : notes)
    {
        // Uma anotação estragada ou sem o .wav não impede de abrir a música.
        try { load(path); }
        catch (const std::exception&) {}
    }
    // Um pedaço cuja gravação sumiu da pasta não tem o que tocar.
    std::erase_if(m_montage.pieces, [this](const Piece& piece) { return !find(piece.take).second; });
    if (!assembled && !m_recordings.empty())
    {
        const auto& last = m_recordings.back();
        place(m_montage, last, last.takes.back(), last.takes.back().start, last.takes.back().end);
    }
    publish();
}

void GuitarTrack::load(const fs::path& path)
{
    std::ifstream stream(path);
    const Json notes = Json::parse(stream);
    if (notes.at("format") != 1 || notes.at("song") != m_song || std::abs(notes.at("songSeconds").get<double>() - m_songSeconds) > 0.05
        || notes.at("takes").empty())
        return;
    Recording recording;
    recording.speed = BackingTrackPlayer::clampSpeed(notes.at("speed").get<double>());
    recording.file = path;
    recording.file.replace_extension(".wav");
    for (const auto& note : notes.at("takes"))
    {
        const auto at = [&](const char* key) { return samples(number(note, key, -3600.0, 24 * 3600.0)); };
        Take take{note.at("id").get<int>(), at("origin"), at("from"), at("to"), at("start"), at("end")};
        if (take.end <= take.start || take.to <= take.from) continue;
        if (take.id < 1 || find(take.id).second) take.id = m_nextId;
        m_nextId = std::max(m_nextId, take.id + 1);
        if (!m_montage.removed.contains(take.id)) recording.takes.push_back(take);
    }
    // Só descartadas: nem precisa ler o áudio.
    if (recording.takes.empty()) return;

    const WavFile file = wav::read(recording.file.string());
    if (usedSeconds() + file.durationSeconds() > kMaxSeconds) return;
    auto mono = wav::toMono(file);
    if (file.sampleRate != m_rate) mono = resampleLong(mono, file.sampleRate, m_rate);
    recording.samples = std::make_shared<const std::vector<float>>(std::move(mono));
    m_recordings.push_back(std::move(recording));
}

fs::path GuitarTrack::montagePath() const
{
    std::string name;
    for (const unsigned char c : m_song)
        name += std::isalnum(c) || c == ' ' || c == '-' || c == '_' || c >= 0x80 ? static_cast<char>(c) : '_';
    name += " " + std::to_string(std::llround(m_songSeconds)) + "s montagem.json";
    return m_folder / fs::path(std::u8string(name.begin(), name.end()));
}

void GuitarTrack::saveMontage() const
{
    Json pieces = Json::array();
    for (const auto& piece : m_montage.pieces)
        pieces.push_back({{"take", piece.take}, {"start", seconds(piece.start)}, {"end", seconds(piece.end)}});
    fs::create_directories(m_folder);
    writeNotes(montagePath(), {{"format", 1}, {"song", m_song}, {"songSeconds", m_songSeconds}, {"speed", m_montage.speed},
                               {"pieces", pieces}, {"removed", m_montage.removed}});
}

void GuitarTrack::loadMontage()
{
    std::ifstream stream(montagePath());
    if (!stream) return;
    const Json notes = Json::parse(stream);
    if (notes.at("format") != 1 || notes.at("song") != m_song || std::abs(notes.at("songSeconds").get<double>() - m_songSeconds) > 0.05) return;
    Montage montage;
    montage.speed = BackingTrackPlayer::clampSpeed(notes.at("speed").get<double>());
    montage.removed = notes.at("removed").get<std::set<int>>();
    std::int64_t free = 0;
    for (const auto& note : notes.at("pieces"))
    {
        const Piece piece{m_nextPiece++, note.at("take").get<int>(), samples(number(note, "start", 0, 24 * 3600.0)),
                          samples(number(note, "end", 0, 24 * 3600.0))};
        if (piece.start < free || piece.end <= piece.start) continue;
        free = piece.end;
        montage.pieces.push_back(piece);
    }
    m_montage = std::move(montage);
}

void GuitarTrack::save(const Recording& recording) const
{
    Json takes = Json::array();
    for (const auto& take : recording.takes)
        takes.push_back({{"id", take.id}, {"origin", seconds(take.origin)}, {"from", seconds(take.from)}, {"to", seconds(take.to)},
                         {"start", seconds(take.start)}, {"end", seconds(take.end)}});
    writeNotes(notesOf(recording.file),
               {{"format", 1}, {"song", m_song}, {"songSeconds", m_songSeconds}, {"speed", recording.speed}, {"takes", takes}});
}

void GuitarTrack::record(int countInBeats, const fs::path& base)
{
    auto& session = m_live.practiceSession();
    if (isRecording()) return;
    if (!session.hasBackingTrack()) throw std::invalid_argument("Escolha uma música antes de gravar a guitarra");
    double room = kMaxSeconds - usedSeconds();
    if (room < 60.0)
    {
        // Falta espaço: as descartadas saem da memória, e com elas o desfazer.
        for (auto& recording : m_recordings)
            std::erase_if(recording.takes, [this](const Take& take) { return m_montage.removed.contains(take.id); });
        std::erase_if(m_recordings, [](const Recording& recording) { return recording.takes.empty(); });
        m_undo.clear();
        m_redo.clear();
        room = kMaxSeconds - usedSeconds();
    }
    if (room < 10.0) throw std::runtime_error("Não cabem mais tomadas desta música: descarte alguma antes de gravar");

    const auto length = static_cast<std::int64_t>(session.backingTrackLengthSamples());
    const bool loop = session.isLoopEnabled() && session.loopEndSamples() > session.loopStartSamples();
    m_loopStart = loop ? static_cast<std::int64_t>(session.loopStartSamples()) : 0;
    m_loopEnd = loop ? static_cast<std::int64_t>(session.loopEndSamples()) : 0;
    auto position = static_cast<std::int64_t>(session.positionSamples());
    const bool playing = session.isPlaying();
    if (!playing && (loop ? position < m_loopStart || position >= m_loopEnd : position >= length))
    {
        position = m_loopStart;
        session.seek(static_cast<std::uint64_t>(position));
    }
    m_entry = position;

    const double countIn = playing ? 0.0 : countInBeats * 60.0 / static_cast<double>(session.bpm());
    m_countIn = samples(countIn);
    const double wanted = countIn + (loop ? kLoopRecording : seconds(std::max<std::int64_t>(length - position, 0)) + kTail);
    // O que a pessoa ouve sai atrasado pela saída, e o que ela toca chega
    // atrasado pela entrada: a nota pertence a um ponto anterior da música.
    const auto stats = m_live.callbackStats();
    m_roundTrip = samples((stats.inputBufferMs + stats.outputBufferMs) / 1000.0);
    m_base = base;

    session.guitar().startRecording(static_cast<std::size_t>(samples(std::min(wanted, room))));
    if (!playing) session.play(countInBeats);
}

bool GuitarTrack::isRecording() const
{
    return m_live.practiceSession().guitar().isRecording();
}

void GuitarTrack::addTakes(Recording& recording, std::int64_t start)
{
    const auto count = static_cast<std::int64_t>(recording.samples->size());
    const std::int64_t origin = start - m_roundTrip;
    const auto add = [&](std::int64_t takeOrigin, std::int64_t from, std::int64_t to, std::int64_t first, std::int64_t last) {
        from = std::max<std::int64_t>(from, 0);
        first = std::max(first, from);
        last = std::min(last, to);
        if (last - first < samples(kMinimumTake)) return;
        recording.takes.push_back({m_nextId, takeOrigin, from, to, first, last});
        ++m_nextId;
    };

    // O que foi tocado durante a contagem fica guardado, mas fora do corte.
    const std::int64_t first = start + m_countIn;
    const std::int64_t loop = m_loopEnd - m_loopStart;
    if (loop <= 0 || start >= m_loopEnd || origin + count <= m_loopEnd)
    {
        add(origin, origin, origin + count, first, origin + count);
        return;
    }
    // Uma tomada por volta. Na volta k a mesma gravação está k voltas adiante.
    const std::int64_t margin = samples(kLoopMargin);
    for (std::int64_t pass = 0;; ++pass)
    {
        const std::int64_t shifted = origin - pass * loop, end = shifted + count;
        const std::int64_t begin = pass == 0 ? first : m_loopStart;
        // A última volta, cortada no meio, só fica se passou da metade.
        if (end < m_loopEnd && end - begin < loop / 2) break;
        add(shifted, std::max(shifted, m_loopStart - margin), std::min(end, m_loopEnd + margin), begin, m_loopEnd);
        if (end <= m_loopEnd) break;
    }
}

void GuitarTrack::finish()
{
    if (!isRecording()) return;
    auto& session = m_live.practiceSession();
    auto captured = session.guitar().stopRecording();
    session.stop();

    Recording recording;
    recording.samples = std::make_shared<const std::vector<float>>(std::move(captured.samples));
    recording.speed = session.trackSpeed();
    recording.file = unused(m_base, " guitarra.wav");
    addTakes(recording, captured.start);
    if (recording.takes.empty())
    {
        publish();
        return;
    }
    // Entra a última volta inteira; a cortada no meio fica na lista.
    std::size_t chosen = recording.takes.size() - 1;
    if (chosen > 0 && recording.takes[chosen].end < m_loopEnd) --chosen;
    const Take take = recording.takes[chosen];
    m_listen = true;
    session.seek(static_cast<std::uint64_t>(take.start));
    m_recordings.push_back(std::move(recording));

    const auto& saved = m_recordings.back();
    fs::create_directories(m_folder);
    try
    {
        wav::write(saved.file.string(), {{*saved.samples}, m_rate}, true, 24);
        save(saved);
    }
    catch (...)
    {
        // Sem disco, a tomada ao menos toca enquanto o programa está aberto.
        place(m_montage, saved, take, take.start, take.end);
        publish();
        throw;
    }
    // Regravar um trecho troca só esse trecho.
    edit([&](Montage& montage) { place(montage, saved, take, take.start, take.end); });
}

void GuitarTrack::command(const std::string& name, const Json& request)
{
    const std::int64_t least = samples(kMinimumPiece);
    const auto pieceWith = [](Montage& montage, int id) {
        const auto piece = std::find_if(montage.pieces.begin(), montage.pieces.end(), [id](const Piece& entry) { return entry.id == id; });
        if (piece == montage.pieces.end()) throw std::invalid_argument("Pedaço inexistente");
        return piece;
    };
    const auto pieceAt = [](Montage& montage, std::int64_t at) {
        return std::find_if(montage.pieces.begin(), montage.pieces.end(), [at](const Piece& piece) { return piece.start <= at && at < piece.end; });
    };
    // Uma borda não passa do que foi gravado nem do pedaço vizinho.
    const auto trim = [&](Montage& montage, std::vector<Piece>::iterator piece, std::int64_t start, std::int64_t end) {
        const auto* take = find(piece->take).second;
        const auto low = std::max(take->from, piece == montage.pieces.begin() ? 0 : std::prev(piece)->end);
        const auto high = std::min(take->to, std::next(piece) == montage.pieces.end() ? take->to : std::next(piece)->start);
        start = std::clamp(start, low, high);
        end = std::clamp(end, low, high);
        if (end - start < least) throw std::invalid_argument("O pedaço ficaria curto demais");
        piece->start = start;
        piece->end = end;
    };

    if (name == "cancelExport")
    {
        if (m_export) m_export->cancel = true;
    }
    else if (name == "listen" || name == "offset")
    {
        if (name == "listen") m_listen = request.at("enabled").get<bool>();
        else m_offsetMs = number(request, "ms", -500, 500);
        publish();
    }
    else if (name == "undo" || name == "redo")
    {
        auto& from = name == "undo" ? m_undo : m_redo;
        auto& to = name == "undo" ? m_redo : m_undo;
        if (from.empty()) return;
        to.push_back(std::exchange(m_montage, std::move(from.back())));
        from.pop_back();
        publish();
        saveMontage();
    }
    else if (name == "split")
    {
        // No cursor do motor: com a música andando, o da tela está atrasado.
        const auto at = position();
        edit([&](Montage& montage) {
            const auto piece = pieceAt(montage, at);
            if (piece == montage.pieces.end()) throw std::invalid_argument("Não há guitarra no cursor para cortar");
            if (at - piece->start < least || piece->end - at < least) return;
            const Piece right{m_nextPiece++, piece->take, at, piece->end};
            piece->end = at;
            montage.pieces.insert(std::next(piece), right);
        });
    }
    else if (name == "trimHere")
    {
        const auto at = position();
        const bool start = request.at("edge") == "start";
        edit([&](Montage& montage) {
            const auto piece = pieceAt(montage, at);
            if (piece == montage.pieces.end()) throw std::invalid_argument("Não há guitarra no cursor para cortar");
            trim(montage, piece, start ? at : piece->start, start ? piece->end : at);
        });
    }
    else if (name == "trim")
    {
        const auto start = samples(number(request, "start", 0, 24 * 3600.0)), end = samples(number(request, "end", 0, 24 * 3600.0));
        edit([&](Montage& montage) { trim(montage, pieceWith(montage, request.at("piece").get<int>()), start, end); });
    }
    else if (name == "erase")
    {
        edit([&](Montage& montage) { montage.pieces.erase(pieceWith(montage, request.at("piece").get<int>())); });
    }
    else if (name == "place" || name == "remove")
    {
        const int id = request.at("take").get<int>();
        const auto [recording, take] = find(id);
        if (!take || m_montage.removed.contains(id)) throw std::invalid_argument("Tomada inexistente");
        edit([&, recording = recording, take = take](Montage& montage) {
            if (name == "remove")
            {
                montage.removed.insert(id);
                std::erase_if(montage.pieces, [id](const Piece& piece) { return piece.take == id; });
            }
            else if (request.contains("piece"))
            {
                // Trocar a tomada de um pedaço só, no mesmo lugar.
                const auto piece = pieceWith(montage, request.at("piece").get<int>());
                if (recording->speed != montage.speed || take->from > piece->start || take->to < piece->end)
                    throw std::invalid_argument("A tomada " + std::to_string(id) + " não cobre esse pedaço");
                piece->take = id;
            }
            else place(montage, *recording, *take, take->start, take->end);
        });
        if (name == "place" && !m_listen)
        {
            m_listen = true;
            publish();
        }
    }
    else throw std::invalid_argument("Comando da guitarra inválido");
}

GuitarTrack::Json GuitarTrack::wave(int id) const
{
    const auto [recording, take] = find(id);
    if (!take) throw std::invalid_argument("Tomada inexistente");
    // Um pico a cada 10 ms do trecho que o corte alcança.
    const auto bins = std::max<std::int64_t>(1, std::llround(seconds(take->to - take->from) * 100.0));
    const auto count = static_cast<std::int64_t>(recording->samples->size());
    std::vector<int> peaks;
    peaks.reserve(static_cast<std::size_t>(bins));
    for (std::int64_t bin = 0; bin < bins; ++bin)
    {
        const auto at = [&](std::int64_t index) {
            return std::clamp<std::int64_t>(take->from + (take->to - take->from) * index / bins - take->origin, 0, count);
        };
        float peak = 0.0f;
        for (auto i = at(bin); i < at(bin + 1); ++i) peak = std::max(peak, std::abs((*recording->samples)[static_cast<std::size_t>(i)]));
        peaks.push_back(static_cast<int>(std::lround(std::min(peak, 1.0f) * 255.0f)));
    }
    return peaks;
}

GuitarTrack::Json GuitarTrack::state()
{
    if (m_live.practiceSession().guitar().isFull()) finish();
    Json takes = Json::array();
    for (const auto& recording : m_recordings)
        for (const auto& take : recording.takes)
            if (!m_montage.removed.contains(take.id))
                takes.push_back({{"id", take.id}, {"speed", recording.speed}, {"from", seconds(take.from)},
                             {"to", seconds(take.to)}, {"start", seconds(take.start)}, {"end", seconds(take.end)}});
    Json pieces = Json::array();
    for (const auto& piece : m_montage.pieces)
        pieces.push_back({{"id", piece.id}, {"take", piece.take}, {"start", seconds(piece.start)}, {"end", seconds(piece.end)}});
    Json exporting = nullptr;
    if (m_export)
    {
        const bool done = m_export->done;
        exporting = {{"running", !done}, {"progress", m_export->progress.load()},
                     {"file", done ? m_export->file : ""}, {"error", done ? m_export->error : ""}};
    }
    const auto& lane = m_live.practiceSession().guitar();
    return {{"recording", lane.isRecording()}, {"recorded", seconds(static_cast<std::int64_t>(lane.recordedSamples()))},
            {"from", seconds(m_entry)}, {"listen", m_listen}, {"offsetMs", m_offsetMs},
            {"takes", takes}, {"pieces", pieces}, {"speed", m_montage.speed}, {"canUndo", !m_undo.empty()}, {"canRedo", !m_redo.empty()},
            {"export", exporting}};
}

void GuitarTrack::startExport(const Json& rig, bool music, const fs::path& base)
{
    if (m_export && !m_export->done) throw std::logic_error("Já há uma exportação em andamento");
    auto& session = m_live.practiceSession();
    if (m_montage.pieces.empty()) throw std::invalid_argument("Não há guitarra gravada para exportar");
    if (std::abs(m_montage.speed - session.trackSpeed()) > 1e-9)
        throw std::invalid_argument("A guitarra foi gravada em outra velocidade");

    // Um segundo motor, sem dispositivo, com o mesmo rig e os controles como
    // estão agora: é o caminho do som ao vivo, só que o mais rápido possível.
    auto engine = std::make_shared<LiveEngine>();
    { const RigBindings bindings(engine->chain(), rig); }
    engine->setPickupMode(m_live.pickupMode());
    engine->setPickupTrim(m_live.pickupToneDb(), m_live.pickupLevelDb());
    if (!engine->prepareOffline(m_rate, kBlock)) throw std::runtime_error(engine->lastError());
    auto scene = scene::capture(m_live.chain());
    scene.transitionMs = 0;
    if (!engine->chain().pushScene(scene)) throw std::runtime_error("Não foi possível copiar o rig para exportar");
    auto& copy = engine->practiceSession();
    copy.copyForExport(session, music);
    copy.guitar().setAdvance(samples(m_offsetMs / 1000.0));
    copy.guitar().play(clips());

    // As duas exportações têm o tamanho da música: encaixam uma na outra em
    // qualquer programa.
    const auto length = std::max(static_cast<std::int64_t>(session.backingTrackLengthSamples()), m_montage.pieces.back().end + samples(kTail));
    const double rate = m_rate;

    if (m_export && m_export->thread.joinable()) m_export->thread.join();
    m_export = std::make_unique<Export>();
    Export& job = *m_export;
    job.file = unused(base, music ? " mistura.wav" : " so a guitarra.wav").string();
    job.thread = std::thread([&job, engine, length, rate] {
        try
        {
            std::vector<float> in(2 * kBlock, 0.0f), out(2 * kBlock);
            // Os controles e os filtros assentam antes de a música entrar.
            for (int i = 0; i < static_cast<int>(rate / 2) / kBlock; ++i) engine->renderOffline(in.data(), out.data(), kBlock, 2);
            engine->practiceSession().play();
            WavFile result;
            result.sampleRate = rate;
            result.channels.assign(2, std::vector<float>(static_cast<std::size_t>(length)));
            float peak = 0.0f;
            for (std::int64_t at = 0; at < length; at += kBlock)
            {
                if (job.cancel) throw std::runtime_error("Exportação cancelada");
                const auto frames = static_cast<std::size_t>(std::min<std::int64_t>(kBlock, length - at));
                if (!engine->renderOffline(in.data(), out.data(), frames, 2)) throw std::runtime_error("Falha ao processar");
                for (std::size_t i = 0; i < 2 * frames; ++i)
                {
                    result.channels[i % 2][static_cast<std::size_t>(at) + i / 2] = out[i];
                    peak = std::max(peak, std::abs(out[i]));
                }
                job.progress = 0.98 * static_cast<double>(at) / static_cast<double>(length);
            }
            // Guitarra e música somadas podem passar do teto do arquivo: baixa
            // tudo por igual em vez de cortar os picos.
            if (peak > 0.99f)
                for (auto& channel : result.channels)
                    for (auto& sample : channel) sample *= 0.99f / peak;
            fs::create_directories(fs::path(job.file).parent_path());
            wav::write(job.file, result, true, 24);
            job.progress = 1.0;
        }
        catch (const std::exception& cause)
        {
            job.error = cause.what();
            job.file.clear();
        }
        job.done = true;
    });
}
