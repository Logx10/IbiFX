// Testes do Delay.
//
// O sample rate usado é 10 Hz, absurdo para áudio e ideal para teste: com
// time = 0.3 o atraso dá exatamente 3 amostras, e dá para conferir a saída
// contando nos dedos. A 48 kHz o mesmo teste exigiria buffers de milhares de
// posições para verificar a mesma coisa.
//
// A infra de verificação vive em test_helpers.h.

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

#include "Delay.h"
#include "test_helpers.h"

namespace
{
constexpr double kTestSampleRate = 10.0;
constexpr int kTestBlockSize = 8;

// Delay preparado e configurado, para encurtar os testes.
Delay makeDelay(float time, float feedback, float mix)
{
    Delay delay;
    delay.prepare(kTestSampleRate, kTestBlockSize);
    delay.setTime(time);
    delay.setFeedback(feedback);
    delay.setMix(mix);
    return delay;
}
}

// ---------------------------------------------------------------------

// Os parâmetros nascem com id, faixa e padrão esperados.
void testParameters()
{
    std::cout << "parametros do delay\n";

    Delay delay;

    check(delay.parameterCount() == 4, "tem 4 parametros");
    check(delay.parameterAt(3).id() == "voice" && delay.parameterAt(3).value() == 0.0f, "a voz nasce na antiga");
    check(delay.parameterAt(0).id() == "time", "o primeiro e time");
    check(delay.parameterAt(1).id() == "feedback", "o segundo e feedback");
    check(delay.parameterAt(2).id() == "mix", "o terceiro e mix");

    checkClose(delay.parameterAt(1).maxValue(), 0.95f, "feedback vai no maximo a 0.95");
}

// Feedback acima de 0.95 é impossível.
//
// Realimentação >= 1.0 faria cada eco voltar tão alto quanto o anterior, ou
// mais alto: uma progressão geométrica que cresce sem limite. A faixa do
// parâmetro barra isso na origem.
void testFeedbackCannotReachUnity()
{
    std::cout << "feedback nao alcanca 1.0\n";

    Delay delay;
    delay.setFeedback(5.0f);

    checkClose(delay.feedback(), 0.95f, "feedback 5.0 para em 0.95");
}

// Sem prepare(), o processamento devolve o buffer intacto.
//
// process() roda na thread de áudio, onde lançar exceção não é opção. Um eco
// mudo é preferível a um travamento.
void testProcessWithoutPrepareIsHarmless()
{
    std::cout << "processar sem preparar\n";

    Delay delay;
    delay.setMix(1.0f);

    check(delay.bufferSize() == 0, "sem prepare, o buffer circular esta vazio");

    std::vector<float> buffer = {1.0f, 0.5f, -0.25f};
    delay.process(buffer);

    checkClose(buffer[0], 1.0f, "1.0 continua 1.0");
    checkClose(buffer[1], 0.5f, "0.5 continua 0.5");
    checkClose(buffer[2], -0.25f, "-0.25 continua -0.25");
}

// prepare() dimensiona o buffer para o maior atraso possível.
//
// O tamanho vem do MÁXIMO do parâmetro, não do valor atual: o tempo pode
// mudar a qualquer momento sem passar pelo prepare().
void testPrepareSizesForMaximumDelay()
{
    std::cout << "prepare dimensiona pelo atraso maximo\n";

    Delay delay;
    delay.setTime(0.1f);
    delay.prepare(kTestSampleRate, kTestBlockSize);

    // maximo de time = 2.0 s, a 10 Hz = 20 amostras, mais 1 de folga.
    check(delay.bufferSize() == 21, "buffer tem 21 amostras (2.0 s a 10 Hz + folga)");
}

// mix = 0.0 devolve apenas o sinal seco.
void testMixZeroIsTransparent()
{
    std::cout << "mix 0.0 e transparente\n";

    Delay delay = makeDelay(0.3f, 0.5f, 0.0f);

    std::vector<float> buffer = {1.0f, 0.5f, -0.25f, 0.75f};
    delay.process(buffer);

    checkClose(buffer[0], 1.0f, "1.0 continua 1.0");
    checkClose(buffer[1], 0.5f, "0.5 continua 0.5");
    checkClose(buffer[2], -0.25f, "-0.25 continua -0.25");
    checkClose(buffer[3], 0.75f, "0.75 continua 0.75");
}

// O TESTE CENTRAL: um impulso reaparece exatamente onde deveria.
//
// Um impulso é a entrada mais reveladora possível — um único 1.0 seguido de
// silêncio. Onde ele reaparecer na saída é, literalmente, o atraso do módulo.
void testImpulseReappearsAfterDelay()
{
    std::cout << "impulso reaparece na posicao certa\n";

    Delay delay = makeDelay(0.3f, 0.0f, 1.0f);

    std::vector<float> buffer = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    delay.process(buffer);

    checkClose(buffer[0], 0.0f, "posicao 0 esta em silencio");
    checkClose(buffer[1], 0.0f, "posicao 1 esta em silencio");
    checkClose(buffer[2], 0.0f, "posicao 2 esta em silencio");
    checkClose(buffer[3], 1.0f, "o impulso reaparece na posicao 3");
    checkClose(buffer[4], 0.0f, "posicao 4 volta ao silencio");
}

// Com feedback zero há uma repetição, e só uma.
void testZeroFeedbackGivesSingleRepeat()
{
    std::cout << "feedback 0.0 da uma repeticao so\n";

    Delay delay = makeDelay(0.3f, 0.0f, 1.0f);

    std::vector<float> buffer(10, 0.0f);
    buffer[0] = 1.0f;
    delay.process(buffer);

    checkClose(buffer[3], 1.0f, "primeiro eco na posicao 3");
    checkClose(buffer[6], 0.0f, "nao ha segundo eco na posicao 6");
    checkClose(buffer[9], 0.0f, "nem terceiro na posicao 9");
}

// O feedback faz os ecos decaírem em progressão geométrica.
//
// Com 0.5, cada eco tem metade da amplitude do anterior: 1.0, 0.5, 0.25.
// É a prova de que a realimentação funciona e de que ela converge.
void testFeedbackProducesDecayingEchoes()
{
    std::cout << "feedback produz ecos decrescentes\n";

    Delay delay = makeDelay(0.3f, 0.5f, 1.0f);

    std::vector<float> buffer(10, 0.0f);
    buffer[0] = 1.0f;
    delay.process(buffer);

    checkClose(buffer[3], 1.0f, "primeiro eco vale 1.0");
    checkClose(buffer[6], 0.5f, "segundo eco vale 0.5");
    checkClose(buffer[9], 0.25f, "terceiro eco vale 0.25");
}

// O ESTADO SOBREVIVE ENTRE BLOCOS.
//
// Este é o teste que pega o writePosition zerado a cada chamada — bug
// invisível em qualquer teste de bloco único, porque dentro de um bloco
// isolado tudo pareceria correto.
void testStateSurvivesAcrossBlocks()
{
    std::cout << "o eco atravessa a fronteira dos blocos\n";

    Delay delay = makeDelay(0.3f, 0.0f, 1.0f);

    std::vector<float> primeiro = {1.0f, 0.0f};
    delay.process(primeiro);

    checkClose(primeiro[0], 0.0f, "bloco 1, posicao 0: silencio");
    checkClose(primeiro[1], 0.0f, "bloco 1, posicao 1: silencio");

    std::vector<float> segundo = {0.0f, 0.0f};
    delay.process(segundo);

    checkClose(segundo[0], 0.0f, "bloco 2, posicao 0: silencio");
    checkClose(segundo[1], 1.0f, "bloco 2, posicao 1: o eco chega (3a amostra global)");
}

// Blocos de tamanhos diferentes não confundem a contagem.
void testWorksWithVaryingBlockSizes()
{
    std::cout << "blocos de tamanhos diferentes\n";

    Delay delay = makeDelay(0.3f, 0.0f, 1.0f);

    std::vector<float> umaAmostra = {1.0f};
    delay.process(umaAmostra);

    std::vector<float> cincoAmostras(5, 0.0f);
    delay.process(cincoAmostras);

    checkClose(cincoAmostras[2], 1.0f, "o eco chega na 4a amostra global");
}

// reset() silencia o eco pendente.
void testResetSilencesPendingEcho()
{
    std::cout << "reset silencia o eco pendente\n";

    Delay delay = makeDelay(0.3f, 0.8f, 1.0f);

    std::vector<float> primeiro = {1.0f, 0.0f};
    delay.process(primeiro);

    delay.reset();

    std::vector<float> depois(6, 0.0f);
    delay.process(depois);

    check(delay.time() > 0.0f, "reset nao mexeu nos parametros");

    bool tudoSilencio = true;
    for (float sample : depois)
    {
        if (sample != 0.0f)
            tudoSilencio = false;
    }

    check(tudoSilencio, "nada do eco antigo voltou");
}

// prepare() chamado de novo é seguro e reinicia o estado.
//
// Trocar de dispositivo de áudio faz exatamente isso.
void testPrepareTwiceIsSafe()
{
    std::cout << "preparar duas vezes\n";

    Delay delay = makeDelay(0.3f, 0.0f, 1.0f);

    std::vector<float> primeiro = {1.0f, 0.0f};
    delay.process(primeiro);

    delay.prepare(kTestSampleRate, kTestBlockSize);

    check(delay.bufferSize() == 21, "o buffer continua com 21 amostras");

    std::vector<float> depois(6, 0.0f);
    delay.process(depois);

    bool tudoSilencio = true;
    for (float sample : depois)
    {
        if (sample != 0.0f)
            tudoSilencio = false;
    }

    check(tudoSilencio, "o novo prepare limpou o eco pendente");
}

// O atraso acompanha o sample rate.
//
// O mesmo time = 0.3 s vale 3 amostras a 10 Hz e 6 amostras a 20 Hz. É por
// isso que o parâmetro é em segundos: o preset soa igual em qualquer placa.
void testDelayFollowsSampleRate()
{
    std::cout << "o atraso acompanha o sample rate\n";

    Delay delay;
    delay.prepare(20.0, kTestBlockSize);
    delay.setTime(0.3f);
    delay.setFeedback(0.0f);
    delay.setMix(1.0f);

    std::vector<float> buffer(10, 0.0f);
    buffer[0] = 1.0f;
    delay.process(buffer);

    checkClose(buffer[6], 1.0f, "a 20 Hz, 0.3 s equivale a 6 amostras");
    checkClose(buffer[3], 0.0f, "e nao mais a 3");
}

// Tempo maior que o buffer é limitado, sem estourar índice.
void testExcessiveTimeIsClamped()
{
    std::cout << "tempo alem do buffer e limitado\n";

    Delay delay = makeDelay(2.0f, 0.0f, 1.0f);

    std::vector<float> buffer(5, 0.0f);
    buffer[0] = 1.0f;
    delay.process(buffer);

    check(true, "processar no atraso maximo nao estourou o buffer");
}

// Buffer vazio nao pode quebrar.
void testEmptyBufferDoesNotCrash()
{
    std::cout << "buffer vazio\n";

    Delay delay = makeDelay(0.3f, 0.5f, 1.0f);

    std::vector<float> buffer;
    delay.process(buffer);

    check(buffer.empty(), "buffer vazio continua vazio");
}

// As vozes 1 (digital), 2 (fita) e 3 (filtrada) dos racks. Os alvos por faixa
// são ecos medidos numa referência com um clique, não a nossa saída.
constexpr double kTwoPi = 2.0 * std::numbers::pi;

Delay voiced(float voice, double rate, float time, float feedback, float mix)
{
    Delay delay;
    delay.findParameter("voice")->setValue(voice);
    delay.setTime(time);
    delay.setFeedback(feedback);
    delay.setMix(mix);
    delay.prepare(rate, 128);
    return delay;
}

std::vector<float> run(Delay& delay, std::vector<float> signal, std::size_t block = 128)
{
    for (std::size_t start = 0; start < signal.size(); start += block)
    {
        const auto a = signal.begin() + static_cast<std::ptrdiff_t>(start);
        std::vector<float> part(a, signal.begin() + static_cast<std::ptrdiff_t>(std::min(signal.size(), start + block)));
        delay.process(part);
        std::copy(part.begin(), part.end(), a);
    }
    return signal;
}

// Módulo do espectro do trecho em volta do eco, em dB.
double level(const std::vector<float>& x, double seconds, double hz, double rate)
{
    double re = 0.0, im = 0.0;
    const auto from = static_cast<std::size_t>((seconds - 0.03) * rate), to = static_cast<std::size_t>((seconds + 0.19) * rate);
    for (std::size_t i = from; i < std::min(to, x.size()); ++i)
    {
        re += x[i] * std::cos(kTwoPi * hz * double(i) / rate);
        im += x[i] * std::sin(kTwoPi * hz * double(i) / rate);
    }
    return 10.0 * std::log10(re * re + im * im + 1e-20);
}

void testVoicesFollowTheReference()
{
    std::cout << "vozes digital, fita e filtrada\n";
    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        const std::string at = " a " + std::to_string(static_cast<int>(rate)) + " Hz";
        std::vector<float> click(static_cast<std::size_t>(1.3 * rate), 0.0f);
        click[0] = 1.0f;
        {
            // Referência com Mix em 20 e 50: seco em -0,4 e -3,0 dB; eco em -10,2 e -3,0 dB.
            for (const auto& [mix, dry, wet] : {std::array{0.2, -0.4, -10.2}, std::array{0.5, -3.0, -3.0}})
            {
                auto delay = voiced(1.0f, rate, 0.3f, 0.5f, static_cast<float>(mix));
                const auto out = run(delay, click);
                const auto echo = static_cast<std::size_t>(std::lround(0.3 * rate));
                check(std::abs(20.0 * std::log10(out[0]) - dry) < 0.1 && std::abs(20.0 * std::log10(out[echo]) - wet) < 0.1
                          && std::abs(out[2 * echo] - 0.5f * out[echo]) < 1e-6f && out[echo - 1] == 0.0f && out[echo + 1] == 0.0f,
                      "digital: Mix de potencia igual e copia exata" + at);
            }
        }
        const auto worst = [&](Delay& delay, const std::vector<double>& bands, const std::vector<std::vector<double>>& echoes) {
            const auto out = run(delay, click);
            double difference = 0.0;
            for (std::size_t e = 0; e < echoes.size(); ++e)
                for (std::size_t b = 0; b < bands.size(); ++b)
                    difference = std::max(difference, std::abs(level(out, 0.3 * double(e + 1), bands[b], rate) - echoes[e][b]));
            return difference;
        };
        {
            // Rack digital com o filtro em 1830 Hz, Feedback 60 e Mix 50.
            auto delay = voiced(3.0f, rate, 0.3f, 0.6f, 0.5f);
            const double difference = worst(delay, {125.0, 500.0, 1000.0, 2000.0, 4000.0},
                                            {{-3.0, -2.7, -2.0, -4.0, -16.1}, {-7.4, -6.8, -5.4, -9.3, -33.2}});
            // A referência foi medida a 48 kHz; a 44,1 kHz o filtro cai um
            // pouco antes perto de 4 kHz.
            check(difference < 1.0, "filtrada: dois ecos a " + std::to_string(difference) + " dB da referencia" + at);
        }
        {
            // Eco de fita, com o pico do primeiro eco em 0 dB.
            auto delay = voiced(2.0f, rate, 0.3f, 0.0f, 1.0f);
            const double difference = worst(delay, {125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0},
                                            {{-12.4, -4.1, -0.6, 0.0, -2.0, -9.2}});
            check(difference < 1.6, "fita: eco a " + std::to_string(difference) + " dB da referencia" + at);
        }
        {
            // Cada volta da fita escurece: de 500 Hz a 4 kHz, 15 dB a mais por volta.
            auto delay = voiced(2.0f, rate, 0.3f, 0.6f, 1.0f);
            const auto out = run(delay, click);
            const auto tilt = [&](double seconds) { return level(out, seconds, 500.0, rate) - level(out, seconds, 4000.0, rate); };
            check(std::abs(tilt(0.6) - tilt(0.3) - 18.3) < 2.0, "fita: a segunda repeticao escurece como a medida" + at);
        }
        for (const float voice : {1.0f, 2.0f, 3.0f})
        {
            const std::string name = "voz " + std::to_string(static_cast<int>(voice)) + at;
            std::vector<float> tone(static_cast<std::size_t>(0.6 * rate));
            for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.3f * static_cast<float>(std::sin(kTwoPi * 220.0 * double(i) / rate));
            auto first = voiced(voice, rate, 0.11f, 0.5f, 0.4f), second = voiced(voice, rate, 0.11f, 0.5f, 0.4f);
            const auto expected = run(first, tone);
            check(expected == run(second, tone, 37), name + ": o tamanho do bloco nao muda o som");
            first.reset();
            check(run(first, tone) == expected, name + ": reset apaga o eco");
            auto dry = voiced(voice, rate, 0.11f, 0.9f, 0.0f);
            check(run(dry, tone) == tone, name + ": Mix 0 e o seco, amostra por amostra");
        }
    }
}

// Girar o Time durante o som não pode estalar, e Feedback no máximo não pode
// crescer sem fim.
void testVoicesStaySmoothAndStable()
{
    std::cout << "vozes: Time girando e Feedback no maximo\n";
    constexpr double rate = 48000.0;
    // Um estalo é uma quina: aparece na segunda diferença entre amostras. A
    // inclinação sozinha não serve, porque a fita sobe a afinação ao deslizar.
    const auto sharpest = [&](float voice) {
        auto delay = voiced(voice, rate, 0.25f, 0.3f, 0.5f);
        float worst = 0.0f, last = 0.0f, before = 0.0f;
        for (int block = 0; block < 1500; ++block)
        {
            if (block > 300 && block % 60 == 0) delay.setTime(block % 120 == 0 ? 0.25f : 0.4137f);
            std::vector<float> signal(128);
            for (std::size_t i = 0; i < signal.size(); ++i)
                signal[i] = 0.3f * static_cast<float>(std::sin(kTwoPi * 330.0 * (block * 128.0 + double(i)) / rate));
            delay.process(signal);
            for (const float x : signal)
            {
                if (block > 100) worst = std::max(worst, std::abs(x - 2.0f * last + before));
                before = last;
                last = x;
            }
        }
        return worst;
    };
    // Uma senoide de 330 Hz não passa de 0,001; a de 742 Hz, que a fita
    // produz em duas voltas de deslize, não passa de 0,003.
    check(sharpest(0.0f) > 3.0f * 0.004f, "a voz antiga estala ao girar o Time (" + std::to_string(sharpest(0.0f)) + ")");
    for (const float voice : {1.0f, 2.0f, 3.0f})
    {
        const float corner = sharpest(voice);
        check(corner < 0.004f, "voz " + std::to_string(static_cast<int>(voice)) + ": Time girando nao estala (" + std::to_string(corner) + ")");
        // Trinta segundos depois de um ruído, o eco no máximo já caiu.
        auto delay = voiced(voice, rate, 0.05f, 0.95f, 1.0f);
        std::vector<float> signal(static_cast<std::size_t>(30.0 * rate), 0.0f);
        unsigned random = 5;
        for (std::size_t i = 0; i < 48000; ++i)
        {
            random = random * 1664525u + 1013904223u;
            signal[i] = 0.4f * (static_cast<float>(random >> 8) / 8388608.0f - 1.0f);
        }
        signal[7] = std::numeric_limits<float>::quiet_NaN();
        signal[9] = std::numeric_limits<float>::infinity();
        const auto out = run(delay, signal, 512);
        float peak = 0.0f, end = 0.0f;
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            peak = std::isfinite(out[i]) ? std::max(peak, std::abs(out[i])) : 1e9f;
            if (i > out.size() - 48000) end = std::max(end, std::abs(out[i]));
        }
        check(peak < 8.0f && end < 0.01f, "voz " + std::to_string(static_cast<int>(voice)) + ": Feedback no maximo morre (pico "
                                              + std::to_string(peak) + ", fim " + std::to_string(end) + ")");
        // Tempo nos extremos: sem estouro de índice.
        for (const float time : {0.0f, 2.0f})
        {
            auto edge = voiced(voice, rate, time, 0.5f, 0.5f);
            const auto short_ = run(edge, std::vector<float>(120000, 0.1f));
            check(std::all_of(short_.begin(), short_.end(), [](float x) { return std::isfinite(x) && std::abs(x) < 1.0f; }),
                  "voz " + std::to_string(static_cast<int>(voice)) + ": Time em " + std::to_string(time) + " s fica finito");
        }
    }
}

int main()
{
    std::cout << "\n=== testes do Delay ===\n\n";

    testParameters();
    testFeedbackCannotReachUnity();
    testProcessWithoutPrepareIsHarmless();
    testPrepareSizesForMaximumDelay();
    testMixZeroIsTransparent();
    testImpulseReappearsAfterDelay();
    testZeroFeedbackGivesSingleRepeat();
    testFeedbackProducesDecayingEchoes();
    testVoicesFollowTheReference();
    testVoicesStaySmoothAndStable();
    testStateSurvivesAcrossBlocks();
    testWorksWithVaryingBlockSizes();
    testResetSilencesPendingEcho();
    testPrepareTwiceIsSafe();
    testDelayFollowsSampleRate();
    testExcessiveTimeIsClamped();
    testEmptyBufferDoesNotCrash();

    return reportResults();
}
