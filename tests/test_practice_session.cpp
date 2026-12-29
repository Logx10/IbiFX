// Testes do PracticeSession — Fase 19 (backing track + metrônomo + loop +
// gravação integrados).
//
// Esta classe não tem lógica de DSP própria — ela ORQUESTRA MasterTransport,
// BackingTrackPlayer, Metronome e Recorder (Fases 14 a 17), já testados
// isoladamente. Os testes aqui focam na ORQUESTRAÇÃO: a ordem certa, a
// sincronia entre as peças, e os pontos onde a integração poderia quebrar
// mesmo com cada peça correta por si só.
//
// A infra de verificação vive em test_helpers.h.

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "PracticeSession.h"
#include "WavFile.h"
#include "test_helpers.h"

namespace
{
constexpr float kPcm16Tolerance = 1e-4f;

void checkCloseWav(float actual, float expected, const std::string& description)
{
    if (std::fabs(actual - expected) <= kPcm16Tolerance)
    {
        std::cout << "  ok      " << description << "\n";
    }
    else
    {
        std::cout << "  FALHOU  " << description
                  << "  (esperado " << expected << ", obtido " << actual << ")\n";
        ++failures;
    }
}

std::filesystem::path tempPath(const std::string& name)
{
    return std::filesystem::temp_directory_path() / ("ibifx_test_practice_" + name);
}

void removeIfExists(const std::filesystem::path& path)
{
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

float peakAbs(const std::vector<float>& buffer)
{
    float peak = 0.0f;
    for (float sample : buffer)
        peak = std::max(peak, std::fabs(sample));
    return peak;
}
}

// ---------------------------------------------------------------------

// Estado inicial: parado, sem backing track, metrônomo ligado por padrão,
// sem gravar.
void testInitialState()
{
    std::cout << "estado inicial\n";

    PracticeSession session;
    session.prepare(1000.0);

    check(!session.isPlaying(), "nao esta tocando");
    check(!session.hasBackingTrack(), "sem backing track carregada");
    check(session.isMetronomeEnabled(), "metronomo ligado por padrao");
    check(!session.isRecording(), "nao esta gravando");
    check(session.positionSamples() == 0, "posicao comeca em 0");
}

// process() avança o relógio interno em buffer.size() amostras por
// chamada, só enquanto play() estiver ativo.
void testProcessAdvancesPositionWhilePlaying()
{
    std::cout << "process avanca a posicao enquanto toca\n";

    PracticeSession session;
    session.prepare(1000.0);

    std::vector<float> buffer(100, 0.0f);
    session.process(buffer);
    check(session.positionSamples() == 0, "parado, nao avanca");

    session.play();
    session.process(buffer);
    check(session.positionSamples() == 100, "tocando, avancou 100");

    session.process(buffer);
    check(session.positionSamples() == 200, "mais um bloco, mais 100");
}

// A backing track é somada ao sinal da guitarra (que já chega processado
// em buffer), sincronizada à posição do transport interno.
void testBackingTrackIsMixedIn()
{
    std::cout << "backing track e somada ao sinal\n";

    const auto path = tempPath("backing.wav");

    WavFile file;
    file.sampleRate = 1000.0;
    file.channels = {{0.3f, 0.3f, 0.3f, 0.3f}};
    wav::write(path.string(), file);

    PracticeSession session;
    session.prepare(1000.0);
    session.loadBackingTrack(path.string());
    check(session.hasBackingTrack(), "backing track carregada");

    session.setMetronomeEnabled(false);   // isola a backing track pra este teste
    session.play();

    std::vector<float> buffer = {0.1f, 0.1f, 0.1f, 0.1f};   // "guitarra" ja processada
    session.process(buffer);

    checkCloseWav(buffer[0], 0.4f, "guitarra (0.1) + backing track (0.3)");
    checkCloseWav(buffer[1], 0.4f, "idem, segunda amostra");

    removeIfExists(path);
}

// Desligar o metrônomo suprime o clique mesmo numa batida exata; ligado,
// o clique aparece.
void testMetronomeCanBeDisabled()
{
    std::cout << "metronomo desligado nao soa, ligado soa\n";

    PracticeSession session;
    session.prepare(48000.0);
    session.setBpm(120.0f);   // samplesPerBeat = 24000
    session.setMetronomeEnabled(false);
    session.play();

    // Beat 0 cai exatamente na amostra 0.
    std::vector<float> silenciado(50, 0.0f);
    session.process(silenciado);
    check(peakAbs(silenciado) == 0.0f, "desligado: nenhum clique, mesmo numa batida exata");

    PracticeSession outraSessao;
    outraSessao.prepare(48000.0);
    outraSessao.setBpm(120.0f);
    check(outraSessao.isMetronomeEnabled(), "ligado por padrao");
    outraSessao.play();

    std::vector<float> comClique(50, 0.0f);
    outraSessao.process(comClique);
    check(peakAbs(comClique) > 0.0f, "ligado: o clique soa na batida");
}

// O loop do transport funciona através da sessão — positionSamples() volta
// ao início ao ultrapassar o fim do loop.
void testLoopWorksThroughSession()
{
    std::cout << "loop funciona atraves da sessao\n";

    PracticeSession session;
    session.prepare(1000.0);
    session.setLoop(100, 200);
    session.setLoopEnabled(true);
    session.seek(180);
    session.play();

    std::vector<float> buffer(50, 0.0f);   // 180 + 50 = 230, passa do fim (200) em 30
    session.process(buffer);

    check(session.positionSamples() == 130, "voltou para 100 + 30 de excesso, nao direto pro 100");
}

// Gravar a sessão captura o resultado MISTURADO (guitarra + backing
// track), não o sinal seco sozinho.
void testRecordingCapturesTheMixedSignal()
{
    std::cout << "gravar a sessao captura o sinal misturado\n";

    const auto backingPath = tempPath("rec_backing.wav");
    const auto outputPath = tempPath("rec_saida.wav");

    WavFile file;
    file.sampleRate = 1000.0;
    file.channels = {{0.2f, 0.2f}};
    wav::write(backingPath.string(), file);

    PracticeSession session;
    session.prepare(1000.0);
    session.loadBackingTrack(backingPath.string());
    session.setMetronomeEnabled(false);
    session.play();

    session.startRecording(outputPath.string());
    check(session.isRecording(), "comecou a gravar");

    std::vector<float> buffer = {0.1f, 0.1f};
    session.process(buffer);

    session.stopRecording();
    check(!session.isRecording(), "parou de gravar");

    const WavFile recorded = wav::read(outputPath.string());
    check(recorded.frameCount() == 2, "2 amostras gravadas");
    checkCloseWav(recorded.channels[0][0], 0.3f, "gravou o MIX (0.1 guitarra + 0.2 backing), nao so a guitarra");

    removeIfExists(backingPath);
    removeIfExists(outputPath);
}

// setBpm()/bpm() refletem o transport interno.
void testBpmRoundTrips()
{
    std::cout << "setBpm/bpm refletem o transport interno\n";

    PracticeSession session;
    session.prepare(48000.0);
    session.setBpm(140.0f);

    checkClose(session.bpm(), 140.0f, "bpm refletido");
}

// Mudar a velocidade mantém a posição e o trecho A–B no mesmo ponto da
// música: a 0,5 tudo fica no dobro de amostras.
void testSpeedRescalesPositions()
{
    std::cout << "velocidade reescala posicao e trecho A-B\n";

    const auto path = tempPath("velocidade_backing.wav");
    WavFile file;
    file.sampleRate = 48000.0;
    file.channels = {std::vector<float>(48000, 0.1f)};
    wav::write(path.string(), file);

    PracticeSession session;
    session.prepare(48000.0);
    session.loadBackingTrack(path.string());
    session.setLoop(12000, 24000);
    session.seek(6000);
    std::vector<float> buffer(1, 0.0f);
    session.process(buffer);
    session.setTrackSpeed(0.5);
    check(session.loopStartSamples() == 24000 && session.loopEndSamples() == 48000, "trecho A-B dobrou");
    check(session.backingTrackLengthSamples() == 96000, "faixa dura o dobro");
    session.process(buffer);
    check(session.positionSamples() >= 12000 && session.positionSamples() <= 12004, "posicao dobrou");

    removeIfExists(path);
}

// A música começa em 0,4 s, a 96 BPM. Abrir a faixa põe o metrônomo nela, e
// ele continua nela a 75 % da velocidade.
void testTrackTempoDrivesTheGrid()
{
    std::cout << "metronomo segue a musica\n";

    constexpr double kRate = 44100.0;
    BackingTrackPlayer::Source source;
    source.sampleRate = kRate;
    source.samples.assign(static_cast<std::size_t>(20.0 * kRate), 0.0f);
    for (double at = 0.4; at < 19.9; at += 60.0 / 96.0)
        for (std::size_t i = 0; i < 1500; ++i)
            source.samples[static_cast<std::size_t>(at * kRate) + i] +=
                0.7f * static_cast<float>(std::exp(-static_cast<double>(i) / 250.0) * std::sin(static_cast<double>(i) * 0.2));

    const TempoEstimate tempo = detectTempo(source.samples, source.sampleRate);
    PracticeSession session;
    session.prepare(48000.0);
    session.setBpm(150.0f);
    session.adoptTrack(session.prepareTrack(std::move(source)), tempo);
    check(session.hasBackingTrack() && std::fabs(session.bpm() - 96.0f) < 0.02f, "BPM da faixa");
    check(std::fabs(session.firstBeatSeconds() - 0.4) < 0.002, "batida 1 no primeiro som");

    session.setTrackSpeed(0.75);
    check(std::fabs(session.bpm() - 72.0f) < 0.02f, "a 75 %, 72 BPM");
    check(std::fabs(session.firstBeatSeconds() - 0.4 / 0.75) < 0.003, "a batida 1 acompanha");
    session.setTrackSpeed(0.6);
    session.setTrackSpeed(1.0);
    check(std::fabs(session.bpm() - static_cast<float>(tempo.bpm)) < 1e-4f, "de volta a 100 %, o mesmo BPM");

    // Clique 60 ms atrasado na terceira batida: vira o tempo 1, sem sair da grade.
    const double beat = 60.0 / tempo.bpm, first = session.firstBeatSeconds();
    session.seek(static_cast<std::uint64_t>(std::llround((first + 2.0 * beat + 0.06) * 48000.0)));
    std::vector<float> buffer(1, 0.0f);
    session.process(buffer);
    session.markDownbeat(true);
    check(std::fabs(session.firstBeatSeconds() - (first + 2.0 * beat)) < 1e-6, "tempo 1 cai na batida, nao no clique atrasado");
    session.markDownbeat(false);
    check(std::fabs(session.firstBeatSeconds() - (first + 2.0 * beat + 0.06)) < 1e-4, "sem andamento achado, vale a posicao");

    // Faixa sem ritmo: o BPM fica, a grade volta ao inicio.
    session.setBpm(88.0f);
    session.adoptTrack(session.prepareTrack({std::vector<float>(1000, 0.1f), {}, kRate}), TempoEstimate{});
    check(session.bpm() == 88.0f && session.firstBeatSeconds() == 0.0, "sem andamento: BPM mantido");

    PracticeSession empty;
    empty.prepare(48000.0);
    empty.setBpm(100.0f);
    empty.setTrackSpeed(0.5);
    check(empty.bpm() == 100.0f, "sem faixa, a velocidade nao mexe no BPM");
}

// Onde a faixa (toda em 0,25) aparece no que saiu, e onde começa cada clique.
struct Heard
{
    std::size_t trackStart = SIZE_MAX;
    std::vector<std::size_t> clicks;
};

// Toca com contagem em blocos de tamanhos diferentes, como alguns drivers
// fazem, e com a faixa só na diferença entre os lados, para separá-la dos
// cliques, que ficam no centro.
Heard playWithCountIn(PracticeSession& session, int beats, std::size_t total)
{
    session.play(beats);
    Heard heard;
    std::size_t done = 0, quiet = 1000;
    for (std::size_t block = 0; done < total; ++block)
    {
        const std::size_t size = 97 + 31 * (block % 5);
        std::vector<float> centre(size, 0.0f), difference(size, 0.0f);
        session.process(centre, &difference);
        for (std::size_t i = 0; i < size; ++i)
        {
            if (difference[i] != 0.0f && heard.trackStart == SIZE_MAX) heard.trackStart = done + i;
            if (centre[i] != 0.0f && quiet >= 400) heard.clicks.push_back(done + i - 1);  // sin(0) = 0 na primeira
            quiet = centre[i] != 0.0f ? 0 : quiet + 1;
        }
        done += size;
    }
    return heard;
}

BackingTrackPlayer::Source sideOnlyTrack(double rate, double seconds)
{
    const auto frames = static_cast<std::size_t>(rate * seconds);
    return {std::vector<float>(frames, 0.0f), std::vector<float>(frames, 0.25f), rate};
}

void testCountIn()
{
    std::cout << "contagem antes de comecar\n";
    PracticeSession session;
    session.prepare(48000.0);
    session.adoptTrack(session.prepareTrack(sideOnlyTrack(48000.0, 10.0)), TempoEstimate{});
    session.setBpm(120.0f);
    session.setMetronomeEnabled(false);

    const Heard start = playWithCountIn(session, 4, 120000);
    check(start.trackStart == 96000, "a musica entra na amostra exata, depois de 4 batidas");
    check(start.clicks == std::vector<std::size_t>({0, 24000, 48000, 72000}), "quatro cliques, mesmo com o metronomo desligado");
    check(session.isPlaying() && session.countInBeatsLeft() == 0, "tocando, sem contagem pendente");
    session.stop();

    // No meio da musica, a contagem continua a grade: a batida cai em
    // multiplos de 24000, e a entrada em 60000 fica entre duas.
    session.seek(60000);
    std::vector<float> block(64, 0.0f);
    session.process(block);
    const Heard middle = playWithCountIn(session, 4, 120000);
    check(middle.trackStart == 96000 && middle.clicks == std::vector<std::size_t>({12000, 36000, 60000, 84000}),
          "do meio da musica, os cliques caem na grade dela");
    session.stop();

    // Com o metronomo ligado, ele emenda na contagem sem clique dobrado.
    session.setMetronomeEnabled(true);
    session.seek(0);
    session.process(block);
    const Heard metronome = playWithCountIn(session, 4, 150000);
    check(metronome.clicks == std::vector<std::size_t>({0, 24000, 48000, 72000, 96000, 120000, 144000}), "metronomo emenda na contagem");
    session.stop();
}

void testCountInCanBeCancelled()
{
    std::cout << "cancelar a contagem\n";
    PracticeSession session;
    session.prepare(48000.0);
    session.setBpm(120.0f);
    session.play(4);
    check(session.isPlaying() && session.countInBeatsLeft() == 4, "contando antes do primeiro bloco");
    std::vector<float> block(24000, 0.0f);
    session.process(block);
    session.process(block);
    check(session.countInBeatsLeft() == 2 && session.positionSamples() == 0, "faltam 2, e a posicao nao andou");
    session.stop();
    check(!session.isPlaying(), "parou");
    for (int i = 0; i < 4; ++i) session.process(block);
    check(!session.isPlaying() && session.positionSamples() == 0, "a musica nao entra sozinha depois");
    session.play();
    session.process(block);
    check(session.positionSamples() == 24000, "play sem contagem comeca na hora");
}

// Parada, a faixa repetia o mesmo bloco sem fim.
void testPausedTrackIsSilent()
{
    std::cout << "faixa pausada nao soa\n";
    PracticeSession session;
    session.prepare(48000.0);
    session.setMetronomeEnabled(false);
    session.adoptTrack(session.prepareTrack({std::vector<float>(48000, 0.5f), {}, 48000.0}), TempoEstimate{});
    std::vector<float> block(128, 0.0f);
    session.process(block);
    check(peakAbs(block) == 0.0f, "antes do play");
    session.play();
    session.process(block);
    check(peakAbs(block) == 0.5f, "tocando");
    session.stop();
    block.assign(128, 0.0f);
    session.process(block);
    check(peakAbs(block) == 0.0f, "pausada");
}

// Lado esquerdo e direito chegam separados na saida e na gravacao.
void testStereoTrack()
{
    std::cout << "faixa estereo\n";
    const auto trackPath = tempPath("estereo.wav"), outputPath = tempPath("estereo_saida.wav");
    WavFile file;
    file.sampleRate = 48000.0;
    file.channels = {std::vector<float>(4800, 0.4f), std::vector<float>(4800, 0.1f)};
    wav::write(trackPath.string(), file);

    PracticeSession session;
    session.prepare(48000.0);
    session.setMetronomeEnabled(false);
    session.loadBackingTrack(trackPath.string());
    session.startRecording(outputPath.string());
    session.play();
    std::vector<float> centre(128, 0.0f), difference(128, 0.2f);  // a guitarra ja abria 0,2
    session.process(centre, &difference);
    session.stopRecording();
    const float left = centre[50] - 0.5f * difference[50], right = centre[50] + 0.5f * difference[50];
    checkCloseWav(left, 0.4f - 0.1f, "esquerda: faixa e guitarra");
    checkCloseWav(right, 0.1f + 0.1f, "direita: faixa e guitarra");

    const WavFile recorded = wav::read(outputPath.string());
    check(recorded.channelCount() == 2 && recorded.frameCount() == 128, "a sessao grava dois canais");
    checkCloseWav(recorded.channels[0][50], left, "esquerda gravada");
    checkCloseWav(recorded.channels[1][50], right, "direita gravada");

    std::vector<float> mono(128, 0.0f);
    session.process(mono);
    checkCloseWav(mono[50], 0.25f, "saida mono: a media dos lados");
    removeIfExists(trackPath);
    removeIfExists(outputPath);
}

int main()
{
    std::cout << "\n=== testes do PracticeSession ===\n\n";

    testInitialState();
    testProcessAdvancesPositionWhilePlaying();
    testBackingTrackIsMixedIn();
    testMetronomeCanBeDisabled();
    testLoopWorksThroughSession();
    testRecordingCapturesTheMixedSignal();
    testBpmRoundTrips();
    testSpeedRescalesPositions();
    testTrackTempoDrivesTheGrid();
    testCountIn();
    testCountInCanBeCancelled();
    testPausedTrackIsSilent();
    testStereoTrack();

    return reportResults();
}
