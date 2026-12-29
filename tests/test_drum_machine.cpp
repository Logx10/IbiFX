// Testes do DrumMachine — kit sintetizado (porte do drums.rs do SoundCraft)
// tocando padrões presos ao MasterTransport.
//
// A infra de verificação vive em test_helpers.h.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "DrumMachine.h"
#include "MasterTransport.h"
#include "test_helpers.h"

namespace
{
constexpr int kRock = 0;
constexpr int kBlues = 2;
constexpr int kMetal = 4;

// Transport + bateria montados juntos (nenhum dos dois é copiável).
struct Rig
{
    MasterTransport transport;
    DrumMachine drums{transport};

    Rig(double sampleRate, float bpm, int style, float volume = 1.0f)
    {
        transport.prepare(sampleRate);
        transport.setBpm(bpm);
        transport.play();
        drums.setStyle(style);
        drums.setVolume(volume);
        drums.prepare(sampleRate);
    }
};

// Início, em amostras, do passo k de uma grade com stepsPerBeat passos por
// tempo — a mesma conta que o sequenciador precisa respeitar.
std::uint64_t stepSample(double sampleRate, double bpm, int stepsPerBeat, std::int64_t k)
{
    return static_cast<std::uint64_t>(std::llround(static_cast<double>(k) * sampleRate * 60.0 / bpm / stepsPerBeat));
}

// Renderiza [start, start + length) em blocos contíguos de blockSize.
std::vector<float> render(DrumMachine& drums, std::uint64_t start, std::size_t length, std::size_t blockSize)
{
    std::vector<float> out;
    out.reserve(length);
    std::vector<float> block;

    for (std::size_t done = 0; done < length;)
    {
        const std::size_t n = std::min(blockSize, length - done);
        block.assign(n, 0.0f);
        drums.process(block, start + done);
        out.insert(out.end(), block.begin(), block.end());
        done += n;
    }
    return out;
}

float peakAbs(const std::vector<float>& buffer, std::size_t from = 0, std::size_t to = SIZE_MAX)
{
    float peak = 0.0f;
    for (std::size_t i = from; i < to && i < buffer.size(); ++i)
        peak = std::max(peak, std::fabs(buffer[i]));
    return peak;
}

// Índice da primeira amostra diferente de zero; buffer.size() se nenhuma.
std::size_t firstNonZero(const std::vector<float>& buffer)
{
    for (std::size_t i = 0; i < buffer.size(); ++i)
        if (buffer[i] != 0.0f)
            return i;
    return buffer.size();
}

// Energia abaixo de ~100 Hz (passa-baixas RBJ de 2ª ordem, duas vezes).
float lowBandEnergy(const std::vector<float>& x, double sampleRate)
{
    const double w0 = 2.0 * 3.141592653589793 * 100.0 / sampleRate;
    const double alpha = std::sin(w0) / (2.0 * 0.7071);
    const double cw = std::cos(w0);
    const double a0 = 1.0 + alpha;
    const double b0 = (1.0 - cw) / 2.0 / a0, b1 = (1.0 - cw) / a0, b2 = b0;
    const double a1 = -2.0 * cw / a0, a2 = (1.0 - alpha) / a0;

    double energy = 0.0;
    double s[2][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}};
    for (float in : x)
    {
        double v = in;
        for (auto& st : s)
        {
            const double y = b0 * v + b1 * st[0] + b2 * st[1] - a1 * st[2] - a2 * st[3];
            st[1] = st[0]; st[0] = v; st[3] = st[2]; st[2] = y;
            v = y;
        }
        energy += v * v;
    }
    return static_cast<float>(energy);
}

double rms(const std::vector<float>& x)
{
    double sum = 0.0;
    for (float v : x)
        sum += static_cast<double>(v) * v;
    return x.empty() ? 0.0 : std::sqrt(sum / static_cast<double>(x.size()));
}

double toDb(double gain)
{
    return 20.0 * std::log10(std::max(gain, 1e-12));
}
}

// ---------------------------------------------------------------------

// Cada passo do Rock, ouvido isolado (reset() antes): o som começa
// exatamente na amostra do passo, nem uma antes, e o grave de bumbo só
// aparece nos passos esperados. Duas taxas/andamentos, um deles com passo
// fracionário em amostras.
void testRockKickLandsOnTheGrid()
{
    // Passos (de 32) com bumbo no Rock.
    const std::vector<int> expectedKicks{0, 8, 10, 16, 24, 26, 31};

    struct Case { double sr; float bpm; };
    for (const Case c : {Case{48000.0, 120.0f}, Case{44100.0, 133.0f}})
    {
        std::cout << "bumbo do Rock na grade, " << c.sr << " Hz, " << c.bpm << " bpm\n";

        Rig rig(c.sr, c.bpm, kRock);
        const std::size_t window = static_cast<std::size_t>(c.sr * 0.05);
        constexpr std::uint64_t kLead = 5;

        std::vector<float> energies;
        bool onsetsExact = true;
        bool restsSilent = true;

        // Segunda volta do padrão (passos 32..63): mesma coisa, índice maior.
        for (std::int64_t k = 32; k < 64; ++k)
        {
            const std::uint64_t at = stepSample(c.sr, c.bpm, 4, k);
            rig.drums.reset();
            std::vector<float> probe(kLead + window, 0.0f);
            rig.drums.process(probe, at - kLead);

            const std::size_t onset = firstNonZero(probe);
            if (onset == probe.size())
            {
                energies.push_back(0.0f);
                continue;   // passo de pausa
            }
            if (onset != kLead)
            {
                onsetsExact = false;
                std::cout << "    passo " << k << ": onset em " << onset << ", esperado " << kLead << "\n";
            }
            energies.push_back(lowBandEnergy(probe, c.sr));
        }

        // Passos sem nada no padrão precisam ficar mudos.
        for (int k : {1, 3, 5, 9, 11, 13, 15, 17, 19, 21, 25, 27, 29})
            if (energies[static_cast<std::size_t>(k)] != 0.0f)
                restsSilent = false;

        const float maxEnergy = *std::max_element(energies.begin(), energies.end());
        std::vector<int> kicks;
        for (std::size_t k = 0; k < energies.size(); ++k)
            if (energies[k] > 0.25f * maxEnergy)
                kicks.push_back(static_cast<int>(k));

        check(onsetsExact, "todo passo com nota comeca exatamente na amostra do passo");
        check(restsSilent, "passos de pausa ficam em silencio");
        check(kicks == expectedKicks, "grave de bumbo so nos passos 0, 8, 10, 16, 24, 26, 31");
    }
}

// Tocado de uma vez ou em blocos de tamanhos estranhos, o resultado é o
// mesmo amostra a amostra: o disparo não depende de onde o bloco corta.
void testBlockSizeDoesNotMoveHits()
{
    std::cout << "o tamanho do bloco nao muda nada no resultado\n";

    const std::size_t length = 48000 * 4;
    Rig a(48000.0, 127.0f, 3);
    Rig b(48000.0, 127.0f, 3);
    Rig c(48000.0, 127.0f, 3);
    const auto whole = render(a.drums, 0, length, length);
    const auto odd = render(b.drums, 0, length, 97);
    const auto small = render(c.drums, 0, length, 1);

    check(peakAbs(whole) > 0.05f, "houve som");
    check(whole == odd, "blocos de 97 amostras == bloco unico");
    check(whole == small, "blocos de 1 amostra == bloco unico");
}

// Mudar o BPM do transport muda a distância entre os passos; o shuffle
// cai em tercinas.
void testTempoChangesSpacing()
{
    std::cout << "o BPM do transport define o espacamento\n";

    Rig rig(48000.0, 120.0f, kRock);

    auto nextOnsetAfter = [&rig](std::uint64_t from) {
        rig.drums.reset();
        std::vector<float> probe(48000, 0.0f);
        rig.drums.process(probe, from);
        return from + firstNonZero(probe);
    };

    // Rock: depois do 1, o próximo som é o chimbal da colcheia (passo 2).
    const std::uint64_t at120 = nextOnsetAfter(1);
    rig.transport.setBpm(90.0f);
    const std::uint64_t at90 = nextOnsetAfter(1);

    check(at120 == stepSample(48000.0, 120.0, 4, 2), "120 bpm: colcheia em 12000");
    check(at90 == stepSample(48000.0, 90.0, 4, 2), "90 bpm: colcheia em 16000");

    rig.drums.setStyle(kBlues);
    rig.transport.setBpm(120.0f);
    const std::uint64_t shuffle = nextOnsetAfter(1);
    check(shuffle == stepSample(48000.0, 120.0, 3, 2), "shuffle: segunda nota na ultima tercina (16000)");
}

void testVolume()
{
    std::cout << "volume 0 e mudo, volume escala a amplitude\n";

    const std::size_t length = 48000 * 4;
    Rig mute(48000.0, 120.0f, kMetal, 0.0f);
    check(peakAbs(render(mute.drums, 0, length, 256)) == 0.0f, "volume 0: silencio absoluto");

    Rig full(48000.0, 120.0f, kRock, 1.0f);
    Rig half(48000.0, 120.0f, kRock, 0.5f);
    const float pFull = peakAbs(render(full.drums, 0, length, 256));
    const float pHalf = peakAbs(render(half.drums, 0, length, 256));
    check(pFull > 0.0f && std::fabs(pHalf / pFull - 0.5f) < 1e-4f, "volume 0.5 = metade do pico");

    // Mudança com o áudio rodando: depois de um bloco de rampa, mudo.
    Rig live(48000.0, 120.0f, kMetal, 1.0f);
    render(live.drums, 0, 4800, 256);
    live.drums.setVolume(0.0f);
    std::vector<float> ramp(256, 0.0f);
    live.drums.process(ramp, 4800);
    check(peakAbs(render(live.drums, 5056, length, 256)) == 0.0f, "volume 0 em tempo real: mudo apos a rampa");
}

// Todo estilo soa, com picos razoáveis e abaixo de 0 dBFS.
void testEveryStyleSoundsBelowFullScale()
{
    std::cout << "todo estilo soa, abaixo de 0 dBFS\n";

    check(DrumMachine::styleCount() == 6, "seis estilos");
    check(DrumMachine::styleName(-1) == nullptr && DrumMachine::styleName(DrumMachine::styleCount()) == nullptr,
          "nome fora do intervalo e nullptr");

    for (int s = 0; s < DrumMachine::styleCount(); ++s)
    {
        for (float bpm : {70.0f, 120.0f, 200.0f})
        {
            Rig rig(48000.0, bpm, s);
            const auto out = render(rig.drums, 0, 48000 * 8, 256);
            const float peak = peakAbs(out);
            const double db = toDb(peak);
            check(db > -14.0 && db < -1.0,
                  std::string(DrumMachine::styleName(s)) + " a " + std::to_string(static_cast<int>(bpm))
                      + " bpm: pico " + std::to_string(db) + " dBFS (entre -14 e -1)");
        }
    }
}

// 30 s alternando estilo, andamento, tamanho de bloco e saltos: nada de
// NaN/inf.
void testLongRenderStaysFinite()
{
    std::cout << "30 s de render: so valores finitos\n";

    MasterTransport transport;
    transport.prepare(44100.0);
    transport.play();
    DrumMachine drums(transport);
    drums.prepare(44100.0);
    drums.setVolume(1.0f);

    const std::size_t total = 44100 * 30;
    const std::size_t blocks[] = {64, 128, 333, 512, 1};
    std::vector<float> block;
    bool finite = true;
    float peak = 0.0f;
    std::size_t done = 0;
    int round = 0;

    while (done < total)
    {
        if (round % 50 == 0)
        {
            drums.setStyle((round / 50) % DrumMachine::styleCount());
            transport.setBpm(40.0f + static_cast<float>((round * 37) % 260));
        }
        if (round % 173 == 0)
            transport.seek(static_cast<std::uint64_t>(round) * 911u);

        const std::size_t n = blocks[round % 5];
        block.assign(n, 0.0f);
        drums.process(block, transport.positionSamples());
        transport.advance(n);

        for (float v : block)
        {
            finite = finite && std::isfinite(v);
            peak = std::max(peak, std::fabs(v));
        }
        done += n;
        ++round;
    }

    check(finite, "nenhum NaN/inf");
    check(peak > 0.05f && peak < 1.0f, "soou e ficou abaixo de 0 dBFS");
}

void testStylesDiffer()
{
    std::cout << "os estilos soam diferentes entre si\n";

    std::vector<std::vector<float>> renders;
    for (int s = 0; s < DrumMachine::styleCount(); ++s)
    {
        Rig rig(48000.0, 110.0f, s);
        renders.push_back(render(rig.drums, 0, 48000 * 6, 512));
    }

    bool allDiffer = true;
    for (std::size_t a = 0; a < renders.size(); ++a)
    {
        for (std::size_t b = a + 1; b < renders.size(); ++b)
        {
            std::vector<float> diff(renders[a].size());
            for (std::size_t i = 0; i < diff.size(); ++i)
                diff[i] = renders[a][i] - renders[b][i];
            const double ratio = rms(diff) / std::min(rms(renders[a]), rms(renders[b]));
            if (ratio < 0.5)
            {
                allDiffer = false;
                std::cout << "    " << DrumMachine::styleName(static_cast<int>(a)) << " x "
                          << DrumMachine::styleName(static_cast<int>(b)) << ": " << ratio << "\n";
            }
        }
    }
    check(allDiffer, "cada par de estilos difere bem (rms da diferenca >= metade)");
}

// Repetir a posição de um bloco não redispara o passo que acabou de soar:
// o segundo bloco é só a cauda, igual a seguir em frente sem nota nova.
void testRepeatedBlockDoesNotRetrigger()
{
    std::cout << "repetir o mesmo bloco nao redispara o passo\n";

    Rig a(48000.0, 120.0f, kRock);
    Rig b(48000.0, 120.0f, kRock);
    const std::uint64_t step8 = stepSample(48000.0, 120.0, 4, 8);   // 48000, bumbo

    render(a.drums, 0, step8 - 10, 128);
    render(b.drums, 0, step8 - 10, 128);

    std::vector<float> a1(64, 0.0f), b1(64, 0.0f);
    a.drums.process(a1, step8 - 10);
    b.drums.process(b1, step8 - 10);

    std::vector<float> a2(64, 0.0f), b2(64, 0.0f);
    a.drums.process(a2, step8 - 10);   // repete
    b.drums.process(b2, step8 + 54);   // segue

    check(peakAbs(a1) > 0.0f, "o passo soou no primeiro bloco");
    check(a2 == b2, "o bloco repetido e so a cauda, sem novo ataque");
}

// Saltar para trás no meio de um passo não "recupera" nada: até o passo
// seguinte, só a cauda do que já soava. E o passo seguinte soa no lugar.
void testBackwardSeekNoBurst()
{
    std::cout << "seek para tras: sem rajada, sem nota dobrada\n";

    const std::uint64_t step = 6000;   // 120 bpm, 48 kHz
    Rig a(48000.0, 120.0f, kRock);
    Rig b(48000.0, 120.0f, kRock);

    const std::uint64_t x = 20 * step + 100;
    const std::uint64_t y = 5 * step + 100;
    render(a.drums, 0, x, 128);
    render(b.drums, 0, x, 128);

    const auto afterSeek = render(a.drums, y, 3000, 128);     // salto para trás
    const auto continued = render(b.drums, x, 3000, 128);     // seguiu em frente
    check(afterSeek == continued, "depois do salto, ate o proximo passo, so a cauda");

    // O próximo passo (6, colcheia do chimbal) soa exatamente no lugar:
    // calada a cauda, o primeiro som do bloco é ele.
    a.drums.reset();
    const auto next = render(a.drums, y + 3000, 6000, 128);
    check(y + 3000 + firstNonZero(next) == 6 * step, "o passo seguinte ao salto soa em 36000");
}

// Loop do transport sobre os dois compassos do padrão, com blocos que
// atravessam a borda: idêntico a tocar reto, sem dobrar nem perder o 1.
void testTransportLoopIsSeamless()
{
    std::cout << "loop do transport de 2 compassos e identico a tocar reto\n";

    const std::uint64_t twoBars = 8 * 24000;   // 120 bpm, 48 kHz
    const std::size_t blockSize = 97;           // não divide o loop
    const std::size_t total = static_cast<std::size_t>(twoBars) * 3;

    Rig looped(48000.0, 120.0f, 3);
    looped.transport.setLoop(0, twoBars);
    looped.transport.setLoopEnabled(true);

    std::vector<float> loopOut;
    std::vector<float> block;
    for (std::size_t done = 0; done < total; done += blockSize)
    {
        block.assign(std::min(blockSize, total - done), 0.0f);
        looped.drums.process(block, looped.transport.positionSamples());
        looped.transport.advance(block.size());
        loopOut.insert(loopOut.end(), block.begin(), block.end());
    }

    Rig straight(48000.0, 120.0f, 3);
    const auto straightOut = render(straight.drums, 0, total, blockSize);

    check(loopOut == straightOut, "loop == reto, amostra a amostra");
}

void testResetSilences()
{
    std::cout << "reset() cala as vozes que estavam soando\n";

    Rig a(48000.0, 120.0f, kMetal);   // ataque + bumbo no passo 0
    render(a.drums, 0, 3000, 128);
    a.drums.reset();
    check(peakAbs(render(a.drums, 3000, 2000, 128)) == 0.0f, "depois do reset, silencio ate o proximo passo");

    Rig b(48000.0, 120.0f, kMetal);
    render(b.drums, 0, 3000, 128);
    check(peakAbs(render(b.drums, 3000, 2000, 128)) > 0.01f, "sem reset, o prato continuaria soando");
}

void testStoppedTransportAndAdd()
{
    std::cout << "transport parado nao dispara; a bateria soma ao buffer\n";

    MasterTransport transport;
    transport.prepare(48000.0);
    DrumMachine drums(transport);   // sem prepare(): precisa ser seguro
    std::vector<float> buffer(4800, 0.25f);
    drums.process(buffer, 0);
    bool untouched = true;
    for (float v : buffer)
        untouched = untouched && v == 0.25f;
    check(untouched, "parado: buffer intocado");

    transport.play();
    buffer.assign(4800, 0.25f);
    drums.process(buffer, 0);
    DrumMachine reference(transport);
    std::vector<float> alone(4800, 0.0f);
    reference.process(alone, 0);
    bool added = peakAbs(alone) > 0.05f;
    for (std::size_t i = 0; i < buffer.size(); ++i)
        added = added && std::isfinite(buffer[i]) && std::fabs((buffer[i] - 0.25f) - alone[i]) < 1e-6f;
    check(added, "sem prepare(): toca a 48 kHz e SOMA ao que havia no buffer");
}

// Com a origem da grade fora do zero, a bateria é a mesma, só deslocada; e
// antes da origem o padrão corre para trás sem sair da conta.
void testBeatOriginShiftsThePattern()
{
    std::cout << "origem da grade desloca o padrao\n";
    constexpr double kRate = 48000.0;
    Rig plain(kRate, 120.0f, kBlues), shifted(kRate, 120.0f, kBlues);
    const double bar = 2.0;
    shifted.transport.setBeatOriginSeconds(4.0 * bar + 0.25);
    const auto offset = static_cast<std::uint64_t>(0.25 * kRate);
    const std::vector<float> a = render(plain.drums, 0, 96000, 128), b = render(shifted.drums, offset, 96000, 128);
    check(peakAbs(a) > 0.1f && a == b, "quatro compassos antes da origem, amostra por amostra");
}

int main()
{
    std::cout << "\n=== testes do DrumMachine ===\n\n";

    testRockKickLandsOnTheGrid();
    testBlockSizeDoesNotMoveHits();
    testTempoChangesSpacing();
    testVolume();
    testEveryStyleSoundsBelowFullScale();
    testLongRenderStaysFinite();
    testStylesDiffer();
    testRepeatedBlockDoesNotRetrigger();
    testBackwardSeekNoBurst();
    testTransportLoopIsSeamless();
    testResetSilences();
    testStoppedTransportAndAdd();

    testBeatOriginShiftsThePattern();
    return reportResults();
}
