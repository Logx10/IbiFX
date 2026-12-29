// Testes da GuitarLane: gravar a guitarra seca com a posição da música e
// tocá-la de volta no lugar certo.

#include <atomic>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

#include "GuitarLane.h"
#include "PracticeSession.h"
#include "test_helpers.h"

namespace
{
constexpr double kRate = 48000.0;
constexpr std::size_t kBlock = 128;

GuitarLane::Clip ramp(std::int64_t origin, std::size_t count)
{
    std::vector<float> samples(count);
    for (std::size_t i = 0; i < count; ++i) samples[i] = 1.0f + static_cast<float>(i);
    return {std::make_shared<const std::vector<float>>(std::move(samples)), origin, origin, origin + static_cast<std::int64_t>(count)};
}

// Roda a sessão inteira, bloco a bloco, com `input` na entrada. Devolve o que
// a cadeia receberia.
std::vector<float> run(PracticeSession& session, const std::vector<float>& input, std::size_t latency = 0)
{
    std::vector<float> heard;
    for (std::size_t at = 0; at < input.size(); at += kBlock)
    {
        std::vector<float> block(input.begin() + static_cast<std::ptrdiff_t>(at),
                                 input.begin() + static_cast<std::ptrdiff_t>(std::min(at + kBlock, input.size())));
        session.processInput(block.data(), block.size(), latency);
        heard.insert(heard.end(), block.begin(), block.end());
        session.process(block);
    }
    return heard;
}

void testRecordsFromTheFirstRollingSample()
{
    std::cout << "grava a partir do primeiro bloco com a musica andando\n";
    PracticeSession session;
    session.prepare(kRate);
    session.setMetronomeEnabled(false);
    session.guitar().startRecording(1000);
    std::vector<float> live(kBlock * 4, 0.5f);
    const auto idle = run(session, live);
    check(session.guitar().recordedSamples() == 0, "parada, nao grava");
    check(idle == live, "a guitarra ao vivo passa intocada");

    // seek() e play() seguidos: o primeiro bloco ja sai do lugar novo.
    session.seek(5000);
    session.play();
    run(session, std::vector<float>(kBlock * 2, 0.25f));
    check(session.positionSamples() == 5000 + 2 * kBlock, "o transporte andou do ponto pedido");
    const auto taken = session.guitar().stopRecording();
    check(taken.start == 5000, "a gravacao sabe onde comecou na musica");
    check(taken.samples.size() == 2 * kBlock && taken.samples[0] == 0.25f, "so o que foi tocado");
    check(!session.guitar().isRecording(), "parou");
}

void testCountInIsRecordedBeforeZero()
{
    std::cout << "a contagem tambem e gravada, em posicao negativa\n";
    PracticeSession session;
    session.prepare(kRate);
    session.setBpm(120);
    session.setMetronomeEnabled(false);
    session.guitar().startRecording(200000);
    session.play(4);
    run(session, std::vector<float>(kBlock * 800, 0.1f));
    const auto taken = session.guitar().stopRecording();
    check(taken.start == -96000, "quatro batidas a 120 BPM antes do zero");
    check(static_cast<std::int64_t>(session.positionSamples()) == taken.start + static_cast<std::int64_t>(taken.samples.size()),
          "a gravacao e continua: o fim bate com o transporte");
}

void testFullRecordingStopsGrowing()
{
    std::cout << "gravacao cheia para sozinha\n";
    PracticeSession session;
    session.prepare(kRate);
    session.guitar().startRecording(200);
    session.play();
    run(session, std::vector<float>(kBlock * 3, 0.1f));
    check(session.guitar().isFull(), "avisa que encheu");
    check(session.guitar().stopRecording().samples.size() == 200, "sem passar do reservado");
}

void testPlaysInPlaceAndCompensatesTheChain()
{
    std::cout << "a tomada toca no lugar dela, adiantada pela latencia da cadeia\n";
    for (const std::size_t latency : {std::size_t{0}, std::size_t{62}})
    {
        PracticeSession session;
        session.prepare(kRate);
        session.setMetronomeEnabled(false);
        session.guitar().play({ramp(1000, 4000)});
        session.play();
        const auto heard = run(session, std::vector<float>(kBlock * 50, 0.0f), latency);
        // Na posicao 3000 da musica deve soar a amostra 2000 da tomada.
        check(heard[3000 - latency] == 2001.0f, "amostra certa com latencia " + std::to_string(latency));
        check(heard[900 - latency] == 0.0f && heard[5100 - latency] == 0.0f, "silencio fora da tomada");
        check(std::abs(heard[1000 - latency]) < 0.05f, "comeca em fade");
    }
}

void testPieces()
{
    std::cout << "pedacos: corte encostado nao muda o som, buraco cala, tomadas se cruzam\n";
    auto wave = std::make_shared<std::vector<float>>(20000);
    for (std::size_t i = 0; i < wave->size(); ++i) (*wave)[i] = 0.5f * std::sin(static_cast<float>(i) * 0.05f);
    const auto flat = std::make_shared<const std::vector<float>>(20000, 0.5f);
    const auto play = [](std::vector<GuitarLane::Clip> clips) {
        PracticeSession session;
        session.prepare(kRate);
        session.setMetronomeEnabled(false);
        session.guitar().play(std::move(clips));
        session.play();
        return run(session, std::vector<float>(kBlock * 100, 0.0f));
    };
    const auto whole = play({{wave, 0, 0, 12000}});
    const auto cut = play({{wave, 0, 0, 5000}, {wave, 0, 5000, 5100}, {wave, 0, 5100, 12000}});
    float most = 0.0f;
    for (std::size_t i = 0; i < whole.size(); ++i) most = std::max(most, std::abs(whole[i] - cut[i]));
    check(most < 1e-6f, "dois cortes seguidos soam como nenhum");

    const auto gap = play({{flat, 0, 0, 4000}, {flat, 0, 6000, 12000}});
    check(gap[3000] == 0.5f && gap[4000] == 0.0f && gap[5999] == 0.0f && gap[7000] == 0.5f, "o pedaco apagado vira silencio");
    float step = 0.0f;
    for (std::size_t i = 500; i < gap.size(); ++i) step = std::max(step, std::abs(gap[i] - gap[i - 1]));
    check(step < 0.01f, "sem estalo nas bordas");

    const auto low = std::make_shared<const std::vector<float>>(20000, -0.5f);
    const auto swap = play({{flat, 0, 0, 5000}, {low, 0, 5000, 12000}});
    step = 0.0f;
    for (std::size_t i = 500; i < 11000; ++i) step = std::max(step, std::abs(swap[i] - swap[i - 1]));
    check(swap[4800] == 0.5f && swap[5200] == -0.5f && step < 0.01f, "de uma tomada para outra, um cruzamento curto");
}

void testAdvanceMovesTheTake()
{
    std::cout << "o ajuste de atraso move a tomada\n";
    PracticeSession session;
    session.prepare(kRate);
    session.setMetronomeEnabled(false);
    session.guitar().play({ramp(0, 6000)});
    session.guitar().setAdvance(240);
    session.play();
    const auto heard = run(session, std::vector<float>(kBlock * 40, 0.0f));
    check(heard[3000] == 3241.0f, "adiantada em 240 amostras");
}

void testLoopIsSeamlessWithLatency()
{
    std::cout << "na repeticao, a volta emenda na amostra certa\n";
    PracticeSession session;
    session.prepare(kRate);
    session.setMetronomeEnabled(false);
    auto clip = ramp(0, 20000);
    session.guitar().play({clip});
    session.setLoop(1000, 9000);
    session.setLoopEnabled(true);
    session.seek(1000);
    session.play();
    const std::size_t latency = 62;
    const auto heard = run(session, std::vector<float>(kBlock * 160, 0.0f), latency);
    bool right = true;
    for (std::size_t i = 500; i < heard.size(); ++i)
        right = right && heard[i] == 1.0f + static_cast<float>(1000 + (i + latency) % 8000);
    check(right, "cada amostra e a da posicao que a musica toca, em duas voltas");
}

void testLiveGuitarComesBack()
{
    std::cout << "parada, a guitarra ao vivo volta sem estalo; gravando, nao se ouve a tomada\n";
    PracticeSession session;
    session.prepare(kRate);
    session.setMetronomeEnabled(false);
    auto samples = std::make_shared<const std::vector<float>>(48000, 0.5f);
    session.guitar().play({{samples, 0, 0, 48000}});
    session.play();
    auto heard = run(session, std::vector<float>(kBlock * 20, -0.5f));
    check(heard[1000] == 0.5f, "tocando, a tomada substitui a entrada");
    session.stop();
    const auto after = run(session, std::vector<float>(kBlock * 20, -0.5f));
    check(after.back() == -0.5f, "parada, passa a guitarra ao vivo");
    heard.insert(heard.end(), after.begin(), after.end());
    float step = 0.0f;
    for (std::size_t i = 500; i < heard.size(); ++i) step = std::max(step, std::abs(heard[i] - heard[i - 1]));
    check(step < 0.02f, "a troca e gradual");

    session.guitar().startRecording(10000);
    session.play();
    check(run(session, std::vector<float>(kBlock * 4, -0.5f)).back() == -0.5f, "gravando, so a guitarra ao vivo");
    session.guitar().stopRecording();
    session.guitar().play({});
    check(run(session, std::vector<float>(kBlock, 0.3f)).back() == 0.3f, "sem tomada, a entrada passa");
}

// Trocar de tomada e gravar com o audio rodando: sob TSan/ASan, nada de ler
// memoria liberada; sem eles, ao menos nao trava.
void testSwapsWhileAudioRuns()
{
    std::cout << "trocas com o audio rodando\n";
    PracticeSession session;
    session.prepare(kRate);
    session.setMetronomeEnabled(false);
    session.play();
    std::atomic<bool> stop{false};
    std::atomic<int> wrong{0};
    std::thread audio([&] {
        std::vector<float> block(kBlock);
        while (!stop)
        {
            std::fill(block.begin(), block.end(), 0.25f);
            session.processInput(block.data(), block.size(), 0);
            for (float sample : block)
                if (sample < 0.0f || sample > 0.5f) ++wrong;
            session.process(block);
        }
    });
    std::size_t recorded = 0;
    for (int i = 0; i < 400; ++i)
    {
        session.guitar().play({{std::make_shared<const std::vector<float>>(4800, 0.5f), 0, 0, 1 << 30}});
        session.guitar().startRecording(4096);
        std::this_thread::yield();
        recorded += session.guitar().stopRecording().samples.size();
        if (i % 3 == 0) session.guitar().play({});
    }
    stop = true;
    audio.join();
    check(wrong == 0, "nenhuma amostra fora do que foi publicado");
    check(recorded > 0, "algo foi gravado no meio das trocas");
}

void testCopyForExport()
{
    std::cout << "a copia para exportar soa como a original\n";
    PracticeSession original;
    original.prepare(kRate);
    BackingTrackPlayer::Source source;
    source.sampleRate = kRate;
    source.samples.resize(20000);
    for (std::size_t i = 0; i < source.samples.size(); ++i) source.samples[i] = 0.3f * std::sin(static_cast<float>(i) * 0.02f);
    original.adoptTrack(original.prepareTrack(source), {});
    original.setTrackSpeed(0.5);
    original.setBackingTrackVolume(0.6f);
    original.setBpm(97.0f);
    original.setDrumsEnabled(true);
    original.setDrumStyle(1);
    original.setMetronomeEnabled(false);

    PracticeSession copy, alone;
    for (auto* session : {&copy, &alone}) session->prepare(kRate);
    copy.copyForExport(original, true);
    alone.copyForExport(original, false);
    check(copy.backingTrackLengthSamples() == 40000, "faixa na velocidade de estudo");
    check(!alone.hasBackingTrack() && !alone.isDrumsEnabled(), "so a guitarra: sem faixa nem bateria");
    check(alone.trackSpeed() == 0.5, "mas na mesma velocidade");
    original.play();
    copy.play();
    std::vector<float> a(4096), b(4096);
    original.process(a);
    copy.process(b);
    check(a == b, "mesmas amostras");
}
}

int main()
{
    testRecordsFromTheFirstRollingSample();
    testCountInIsRecordedBeforeZero();
    testFullRecordingStopsGrowing();
    testPlaysInPlaceAndCompensatesTheChain();
    testPieces();
    testAdvanceMovesTheTake();
    testLoopIsSeamlessWithLatency();
    testLiveGuitarComesBack();
    testSwapsWhileAudioRuns();
    testCopyForExport();
    return reportResults();
}
