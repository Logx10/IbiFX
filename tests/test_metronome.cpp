// Testes do Metronome — o clique sample-accurate da Fase 15.
//
// A infra de verificação vive em test_helpers.h.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "MasterTransport.h"
#include "Metronome.h"
#include "test_helpers.h"

namespace
{
// Maior amostra em módulo dentro de um intervalo do buffer.
float peakAbs(const std::vector<float>& buffer, std::size_t from, std::size_t to)
{
    float peak = 0.0f;

    for (std::size_t i = from; i < to && i < buffer.size(); ++i)
        peak = std::max(peak, std::fabs(buffer[i]));

    return peak;
}
}

// ---------------------------------------------------------------------

// Parado, o metrônomo não soa nada, mesmo passando por cima de uma batida.
void testStoppedTransportProducesSilence()
{
    std::cout << "transport parado, metronomo fica em silencio\n";

    MasterTransport transport;
    transport.prepare(48000.0);
    transport.setBpm(120.0f);
    // sem play(): transport.isPlaying() == false

    Metronome metronome(transport);
    metronome.prepare(48000.0);

    std::vector<float> buffer(100, 0.0f);
    metronome.process(buffer, 0);   // posicao 0 e exatamente uma batida

    check(peakAbs(buffer, 0, buffer.size()) == 0.0f, "nenhuma amostra alterada");
}

// O clique começa exatamente na amostra da batida, nem uma antes.
void testClickStartsExactlyOnTheBeat()
{
    std::cout << "o clique comeca exatamente na amostra da batida\n";

    MasterTransport transport;
    transport.prepare(48000.0);
    transport.setBpm(120.0f);   // samplesPerBeat = 48000*60/120 = 24000
    transport.play();

    Metronome metronome(transport);
    metronome.prepare(48000.0);

    // A batida de indice 5 cai exatamente na amostra 120000. Um buffer de
    // 20 amostras comecando em 119995 tem essa batida na posicao 5.
    constexpr std::uint64_t beatSample = 5 * 24000;
    std::vector<float> buffer(20, 0.0f);
    metronome.process(buffer, beatSample - 5);

    check(peakAbs(buffer, 0, 5) == 0.0f, "nada soa antes da batida");
    check(peakAbs(buffer, 6, buffer.size()) > 0.01f, "o clique soa a partir da batida");
}

// Um clique iniciado perto do fim de um bloco continua no bloco seguinte —
// o mesmo espírito da cauda do Delay atravessando blocos.
void testClickContinuesAcrossBlocks()
{
    std::cout << "o clique atravessa a fronteira entre blocos\n";

    MasterTransport transport;
    transport.prepare(48000.0);
    transport.setBpm(120.0f);   // samplesPerBeat = 24000
    transport.play();

    Metronome metronome(transport);
    metronome.prepare(48000.0);

    // Beat 0 cai na amostra 0. Primeiro bloco: amostras 0..9 (o clique, de
    // 30ms a 48kHz, dura 1440 amostras — long e o suficiente pra continuar
    // no proximo bloco, que fica bem antes da proxima batida em 24000).
    std::vector<float> first(10, 0.0f);
    metronome.process(first, 0);
    check(peakAbs(first, 1, first.size()) > 0.0f, "o clique comecou no primeiro bloco");

    std::vector<float> second(10, 0.0f);
    metronome.process(second, 10);   // contiguo ao primeiro bloco

    check(peakAbs(second, 0, second.size()) > 0.0f, "o clique continua no segundo bloco, sem novo trigger");
}

// reset() descarta o clique em andamento.
void testResetDiscardsOngoingClick()
{
    std::cout << "reset() descarta o clique em andamento\n";

    MasterTransport transport;
    transport.prepare(48000.0);
    transport.setBpm(120.0f);
    transport.play();

    Metronome metronome(transport);
    metronome.prepare(48000.0);

    std::vector<float> first(10, 0.0f);
    metronome.process(first, 0);
    check(peakAbs(first, 0, first.size()) > 0.0f, "o clique comecou");

    metronome.reset();

    // Mesma posicao contigua, mas sem a batida de novo (longe da proxima em
    // 24000) — sem o reset, o clique continuaria tocando aqui.
    std::vector<float> second(10, 0.0f);
    metronome.process(second, 10);

    check(peakAbs(second, 0, second.size()) == 0.0f, "nenhum som depois do reset");
}

// O volume escala a amplitude do clique proporcionalmente.
void testVolumeScalesAmplitude()
{
    std::cout << "volume escala a amplitude do clique\n";

    MasterTransport transportCheio;
    transportCheio.prepare(48000.0);
    transportCheio.setBpm(120.0f);
    transportCheio.play();

    Metronome metronomoCheio(transportCheio);
    metronomoCheio.prepare(48000.0);
    metronomoCheio.setVolume(1.0f);

    std::vector<float> bufferCheio(10, 0.0f);
    metronomoCheio.process(bufferCheio, 0);

    MasterTransport transportMeio;
    transportMeio.prepare(48000.0);
    transportMeio.setBpm(120.0f);
    transportMeio.play();

    Metronome metronomoMeio(transportMeio);
    metronomoMeio.prepare(48000.0);
    metronomoMeio.setVolume(0.5f);

    std::vector<float> bufferMeio(10, 0.0f);
    metronomoMeio.process(bufferMeio, 0);

    const float picoCheio = peakAbs(bufferCheio, 0, bufferCheio.size());
    const float picoMeio = peakAbs(bufferMeio, 0, bufferMeio.size());

    check(picoCheio > 0.0f, "volume 1.0 produz som");
    checkClose(picoMeio, picoCheio * 0.5f, "volume 0.5 produz metade da amplitude");
}

// O metrônomo SOMA ao buffer, não substitui o que já estava lá.
void testClickIsAddedNotReplaced()
{
    std::cout << "o clique e somado ao buffer, nao substitui\n";

    MasterTransport transport;
    transport.prepare(48000.0);
    transport.setBpm(120.0f);
    transport.play();

    Metronome metronome(transport);
    metronome.prepare(48000.0);

    // Longe de qualquer batida (proxima em 24000): o sinal original deve
    // sobreviver intocado.
    std::vector<float> buffer(10, 0.5f);
    metronome.process(buffer, 1000);

    for (float sample : buffer)
        checkClose(sample, 0.5f, "amostra longe de uma batida continua 0.5");
}

// Conta os cliques em um minuto. O clique dura 30 ms; 400 amostras em zero
// separam um do outro.
int clicksInOneMinute(float bpm, double originSeconds)
{
    MasterTransport transport;
    transport.prepare(48000.0);
    transport.setBpm(bpm);
    transport.setBeatOriginSeconds(originSeconds);
    transport.play();
    Metronome metronome(transport);
    metronome.prepare(48000.0);

    int clicks = 0, quiet = 400;
    std::vector<float> block;
    for (std::uint64_t position = 0; position < 48000 * 60; position += 128)
    {
        block.assign(128, 0.0f);
        metronome.process(block, position);
        for (const float sample : block)
        {
            if (sample != 0.0f && quiet >= 400) ++clicks;
            quiet = sample != 0.0f ? 0 : quiet + 1;
        }
    }
    return clicks;
}

// A 110 BPM a batida dura 26181,8 amostras. Antes, as batidas arredondadas
// para baixo nunca soavam: 60 cliques em vez de 110.
void testEveryBeatClicksAtAnyTempo()
{
    std::cout << "toda batida soa, mesmo sem cair em amostra inteira\n";
    for (const float bpm : {61.0f, 90.0f, 97.3f, 110.0f, 140.0f, 145.0f, 173.0f})
    {
        const int expected = static_cast<int>(std::ceil(bpm));
        check(clicksInOneMinute(bpm, 0.0) == expected, std::to_string(bpm) + " BPM");
    }
}

// A grade pode começar no meio da música, e vale para trás.
void testBeatOrigin()
{
    std::cout << "origem da grade\n";
    MasterTransport transport;
    transport.prepare(1000.0);
    transport.setBpm(60.0f);  // 1000 amostras por batida
    transport.setBeatOriginSeconds(2.25);
    transport.play();
    Metronome metronome(transport);
    metronome.prepare(1000.0);

    std::vector<std::size_t> starts;
    std::vector<float> buffer(4000, 0.0f);
    metronome.process(buffer, 0);
    for (std::size_t i = 1; i < buffer.size(); ++i)
        if (buffer[i] != 0.0f && std::all_of(buffer.begin() + static_cast<std::ptrdiff_t>(i - std::min<std::size_t>(i, 50)),
                                            buffer.begin() + static_cast<std::ptrdiff_t>(i), [](float x) { return x == 0.0f; }))
            starts.push_back(i);
    // A primeira amostra do clique é sin(0) = 0: o som aparece até 2 depois.
    bool placed = starts.size() == 4;
    for (std::size_t beat = 0; placed && beat < 4; ++beat) placed = starts[beat] - (250 + 1000 * beat) <= 2;
    check(placed, "cliques em 0,25 / 1,25 / 2,25 / 3,25 s");
    check(clicksInOneMinute(110.0f, 0.123) == 110, "110 BPM com origem quebrada: nenhum clique perdido");
}

int main()
{
    std::cout << "\n=== testes do Metronome ===\n\n";

    testStoppedTransportProducesSilence();
    testClickStartsExactlyOnTheBeat();
    testClickContinuesAcrossBlocks();
    testResetDiscardsOngoingClick();
    testVolumeScalesAmplitude();
    testClickIsAddedNotReplaced();

    testEveryBeatClicksAtAnyTempo();
    testBeatOrigin();

    return reportResults();
}
