#include "PracticeSession.h"

#include <algorithm>
#include <cmath>
#include <utility>

PracticeSession::PracticeSession()
    : m_metronome(m_transport), m_drums(m_transport)
{
}

void PracticeSession::prepare(double sampleRate)
{
    m_sampleRate = sampleRate;
    m_transport.prepare(sampleRate);
    m_backingTrack.prepare(sampleRate);
    m_guitar.prepare(sampleRate);
    m_metronome.prepare(sampleRate);
    m_drums.prepare(sampleRate);
    m_recorder.prepare(sampleRate);
}

void PracticeSession::loadBackingTrack(const std::string& path)
{
    // BackingTrackPlayer::load() reduz a mono e converte à taxa do motor,
    // fora da thread de áudio.
    m_backingTrack.load(path);
    m_transport.setBeatOriginSeconds(0.0);
}

void PracticeSession::setBackingTrackVolume(float volume)
{
    m_backingTrack.setVolume(volume);
}

void PracticeSession::setTrackSpeed(double speed)
{
    adoptTrackSpeed(speed, renderTrackAtSpeed(speed));
}

BackingTrackPlayer::Rendered PracticeSession::renderTrackAtSpeed(double speed) const
{
    return m_backingTrack.renderAtSpeed(speed);
}

void PracticeSession::adoptTrackSpeed(double speed, BackingTrackPlayer::Rendered rendered)
{
    const double before = m_backingTrack.speed();
    m_backingTrack.adoptSpeed(speed, std::move(rendered));
    const double scale = before / m_backingTrack.speed();
    if (scale == 1.0)
        return;
    auto rescale = [scale](std::uint64_t samples) {
        return static_cast<std::uint64_t>(std::llround(static_cast<double>(samples) * scale));
    };
    const std::uint64_t start = rescale(m_transport.loopStartSamples()), end = rescale(m_transport.loopEndSamples());
    m_transport.setLoop(start, end);
    m_transport.seek(rescale(m_transport.positionSamples()));

    // A música mais lenta tem menos batidas por minuto: metrônomo e bateria
    // acompanham. Sem faixa, a velocidade não muda nada do que se ouve.
    if (!hasBackingTrack())
        return;
    m_bpm /= scale;
    m_transport.setBpm(static_cast<float>(m_bpm));
    m_transport.setBeatOriginSeconds(m_transport.beatOriginSeconds() * scale);
}

BackingTrackPlayer::Prepared PracticeSession::prepareTrack(BackingTrackPlayer::Source source) const
{
    return m_backingTrack.prepareTrack(std::move(source));
}

void PracticeSession::adoptTrack(BackingTrackPlayer::Prepared track, const TempoEstimate& tempo)
{
    m_backingTrack.adopt(std::move(track));
    m_transport.setBeatOriginSeconds(tempo.found() ? tempo.firstBeatSeconds / m_backingTrack.speed() : 0.0);
    if (!tempo.found())
        return;
    m_bpm = tempo.bpm * m_backingTrack.speed();
    m_transport.setBpm(static_cast<float>(m_bpm));
}

void PracticeSession::markDownbeat(bool keepBeats)
{
    const double now = m_transport.positionSeconds();
    if (!keepBeats || m_bpm <= 0.0)
    {
        m_transport.setBeatOriginSeconds(now);
        return;
    }
    const double beat = 60.0 / m_bpm, origin = m_transport.beatOriginSeconds();
    m_transport.setBeatOriginSeconds(origin + std::round((now - origin) / beat) * beat);
}

double PracticeSession::firstBeatSeconds() const
{
    return m_transport.beatOriginSeconds();
}

double PracticeSession::trackSpeed() const
{
    return m_backingTrack.speed();
}

bool PracticeSession::hasBackingTrack() const
{
    return m_backingTrack.isLoaded();
}

std::uint64_t PracticeSession::backingTrackLengthSamples() const
{
    return m_backingTrack.lengthSamples();
}

const BackingTrackPlayer::Source& PracticeSession::backingTrackSource() const
{
    return m_backingTrack.source();
}

void PracticeSession::play(int countInBeats)
{
    if (isPlaying())
        return;
    const double beat = m_bpm > 0.0 ? 60.0 / m_bpm : 0.0;
    const std::int64_t frames = std::llround(std::max(countInBeats, 0) * beat * m_sampleRate);
    if (frames <= 0)
    {
        m_transport.play();
        return;
    }
    m_countInRequest.store(frames, std::memory_order_release);
}

void PracticeSession::stop()
{
    // Nesta ordem: se o áudio estiver neste instante terminando a contagem,
    // ou ele vê o cancelamento e para, ou o stop() abaixo vem depois do
    // play() dele.
    m_countInRequest.store(kCancel);
    m_transport.stop();
}

bool PracticeSession::isPlaying() const
{
    return m_transport.isPlaying() || countInBeatsLeft() > 0;
}

int PracticeSession::countInBeatsLeft() const
{
    const std::int64_t request = m_countInRequest.load(std::memory_order_acquire);
    if (request == kCancel)
        return 0;
    const std::int64_t frames = request > 0 ? request : m_countInLeft.load(std::memory_order_relaxed);
    const double beat = 60.0 / static_cast<double>(m_transport.bpm()) * m_sampleRate;
    return frames > 0 && beat > 0.0 ? static_cast<int>(std::ceil(static_cast<double>(frames) / beat - 1e-6)) : 0;
}

void PracticeSession::seek(std::uint64_t positionSamples)
{
    m_transport.seek(positionSamples);
}

void PracticeSession::setLoop(std::uint64_t startSamples, std::uint64_t endSamples)
{
    m_transport.setLoop(startSamples, endSamples);
}

void PracticeSession::setLoopEnabled(bool enabled)
{
    m_transport.setLoopEnabled(enabled);
}

bool PracticeSession::isLoopEnabled() const
{
    return m_transport.isLoopEnabled();
}

std::uint64_t PracticeSession::loopStartSamples() const
{
    return m_transport.loopStartSamples();
}

std::uint64_t PracticeSession::loopEndSamples() const
{
    return m_transport.loopEndSamples();
}

std::uint64_t PracticeSession::positionSamples() const
{
    return m_transport.positionSamples();
}

void PracticeSession::setBpm(float bpm)
{
    m_bpm = static_cast<double>(bpm);
    m_transport.setBpm(bpm);
}

float PracticeSession::bpm() const
{
    return m_transport.bpm();
}

void PracticeSession::setMetronomeEnabled(bool enabled)
{
    m_metronomeEnabled.store(enabled, std::memory_order_relaxed);
}

bool PracticeSession::isMetronomeEnabled() const
{
    return m_metronomeEnabled.load(std::memory_order_relaxed);
}

void PracticeSession::setMetronomeVolume(float volume)
{
    m_metronome.setVolume(volume);
}

void PracticeSession::setDrumsEnabled(bool enabled)
{
    m_drumsEnabled.store(enabled, std::memory_order_relaxed);
}

bool PracticeSession::isDrumsEnabled() const
{
    return m_drumsEnabled.load(std::memory_order_relaxed);
}

void PracticeSession::setDrumStyle(int style)
{
    m_drums.setStyle(style);
}

int PracticeSession::drumStyle() const
{
    return m_drums.style();
}

void PracticeSession::setDrumVolume(float volume)
{
    m_drums.setVolume(volume);
}

float PracticeSession::drumVolume() const
{
    return m_drums.volume();
}

void PracticeSession::startRecording(const std::string& path)
{
    // Estéreo: a música e os efeitos do fim da cadeia abrem os dois lados.
    m_recorder.start(path, 2);
}

void PracticeSession::stopRecording()
{
    m_recorder.stop();
}

bool PracticeSession::isRecording() const
{
    return m_recorder.isRecording();
}

GuitarLane& PracticeSession::guitar()
{
    return m_guitar;
}

const GuitarLane& PracticeSession::guitar() const
{
    return m_guitar;
}

void PracticeSession::copyForExport(const PracticeSession& other, bool music)
{
    m_backingTrack.adoptSpeed(other.trackSpeed(), music ? other.m_backingTrack.rendered() : BackingTrackPlayer::Rendered{});
    m_backingTrack.setVolume(other.m_backingTrack.volume());
    m_bpm = other.m_bpm;
    m_transport.setBpm(static_cast<float>(m_bpm));
    m_transport.setBeatOriginSeconds(other.firstBeatSeconds());
    setMetronomeEnabled(false);
    setDrumsEnabled(music && other.isDrumsEnabled());
    setDrumStyle(other.drumStyle());
    setDrumVolume(other.drumVolume());
}

void PracticeSession::beginBlock(std::size_t frameCount)
{
    const auto frames = static_cast<std::int64_t>(frameCount);

    std::int64_t left = m_countInLeft.load(std::memory_order_relaxed);
    if (const std::int64_t request = m_countInRequest.exchange(kNoRequest, std::memory_order_acq_rel); request != kNoRequest)
    {
        left = request;
        // O último clique da vez anterior pode ter sido nesta mesma batida.
        if (request > 0)
            m_metronome.reset();
    }

    // Nesta ordem: quem vê o play() também vê o seek() feito antes dele, e o
    // primeiro bloco já sai do lugar certo.
    const bool running = m_transport.isPlaying();
    m_transport.applySeek();

    // Lida ANTES de advance(): é a posição do PRIMEIRO frame deste bloco,
    // o mesmo contrato que BackingTrackPlayer::process() e
    // Metronome::process() já esperam. Na contagem, o bloco começa `left`
    // amostras antes do ponto em que a música vai entrar, e pode ser negativo.
    m_block.left = left;
    m_block.entry = static_cast<std::int64_t>(m_transport.positionSamples());
    m_block.start = m_block.entry - left;
    m_block.counting = left > 0;
    m_block.startsHere = m_block.counting && left <= frames;
    m_block.playing = running && !m_block.counting;
    if (m_block.startsHere)
    {
        m_transport.play();
        if (m_countInRequest.load() == kCancel)
            m_transport.stop();
        m_block.playing = m_transport.isPlaying();
    }
    m_blockBegun = true;
}

void PracticeSession::processInput(float* mono, std::size_t frames, std::size_t chainLatency)
{
    beginBlock(frames);
    GuitarLane::Block block;
    block.position = m_block.start;
    block.entry = m_block.entry;
    block.rolling = m_block.playing || m_block.counting;
    if (m_transport.isLoopEnabled())
    {
        block.loopStart = static_cast<std::int64_t>(m_transport.loopStartSamples());
        block.loopEnd = static_cast<std::int64_t>(m_transport.loopEndSamples());
    }
    block.chainLatency = chainLatency;
    m_guitar.process(mono, frames, block);
}

void PracticeSession::process(std::vector<float>& buffer, std::vector<float>* difference)
{
    if (!m_blockBegun)
        beginBlock(buffer.size());
    m_blockBegun = false;
    const auto frames = static_cast<std::int64_t>(buffer.size());
    const std::int64_t left = m_block.left, entry = m_block.entry, startPosition = m_block.start;
    const bool counting = m_block.counting, startsHere = m_block.startsHere, playing = m_block.playing;

    // O fim da contagem quase nunca coincide com o fim do bloco: a faixa
    // entra no meio dele, na amostra certa.
    // (Se startPosition for negativo, a soma sem sinal dá a volta e volta a
    // valer a partir de `left`.) Parada, a faixa cala: repetir o mesmo bloco
    // viraria um zumbido.
    if (playing)
        m_backingTrack.process(buffer, static_cast<std::uint64_t>(startPosition), difference, static_cast<std::size_t>(left));

    const bool metronomeEnabled = m_metronomeEnabled.load(std::memory_order_relaxed);

    if (metronomeEnabled)
    {
        m_metronome.processAt(buffer, startPosition, playing || counting);
    }
    else if (counting)
    {
        m_metronome.processAt(buffer, startPosition, true, entry);
    }
    else if (m_metronomeWasEnabled)
    {
        // Descarta qualquer clique em andamento — sem isso, desligar o
        // metrônomo no meio de um clique deixaria ele tocando até o fim
        // sozinho, porque o estado de renderização continuaria ativo.
        m_metronome.reset();
    }
    else
    {
        // Termina o último clique da contagem, se ainda soa.
        m_metronome.processAt(buffer, startPosition, false);
    }

    m_metronomeWasEnabled = metronomeEnabled;

    const bool drumsEnabled = m_drumsEnabled.load(std::memory_order_relaxed);
    if (drumsEnabled)
        m_drums.processAt(buffer, startPosition, playing);
    else if (m_drumsWereEnabled)
        m_drums.reset();
    m_drumsWereEnabled = drumsEnabled;

    // Grava o resultado já com backing track e clique somados — ver o
    // comentário no header sobre essa escolha.
    m_recorder.pushStereo(buffer.data(), difference ? difference->data() : nullptr, buffer.size());

    m_countInLeft.store(startsHere ? 0 : std::max<std::int64_t>(left - frames, 0), std::memory_order_relaxed);
    m_transport.advance(static_cast<std::size_t>(startsHere ? frames - left : frames));
}
