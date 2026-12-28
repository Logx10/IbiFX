// Testes do PowerAmp.
//
// A infra de verificação (check, checkClose, reportResults) vive em
// test_helpers.h, compartilhada com os outros testes.

#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>

#include "PowerAmp.h"
#include "test_helpers.h"

// ---------------------------------------------------------------------

// Silêncio continua silêncio: a fonte parte do repouso, e a tanh de 0 é 0
// com qualquer tensão.
void testSilenceStaysSilent()
{
    std::cout << "silencio continua silencio\n";

    std::vector<float> buffer = {0.0f, 0.0f, 0.0f};

    PowerAmp powerAmp;
    powerAmp.setOversampling(1);  // curva pura, sem o atraso do filtro
    powerAmp.setSag(1.0f);
    powerAmp.process(buffer);

    checkClose(buffer[0], 0.0f, "0.0 continua 0.0");
    checkClose(buffer[1], 0.0f, "0.0 continua 0.0 (2a amostra)");
    checkClose(buffer[2], 0.0f, "0.0 continua 0.0 (3a amostra)");
}

// A saída nunca escapa de [-1, +1]: é tensão * tanh(...), com a tensão entre
// 0,25 e 1 — mesmo com entradas absurdas.
void testOutputNeverLeavesRange()
{
    std::cout << "saida nunca sai de [-1, +1]\n";

    std::vector<float> buffer = {50.0f, -50.0f, 1000.0f, -1000.0f};

    PowerAmp powerAmp;
    powerAmp.setOversampling(1);  // curva pura, sem o atraso do filtro
    powerAmp.setDrive(5.0f);
    powerAmp.setSag(1.0f);
    powerAmp.process(buffer);

    for (float sample : buffer)
    {
        check(sample <= 1.0f && sample >= -1.0f, "amostra extrema ficou dentro da faixa");
    }
}

// Com sag 0.0, o drive efetivo é sempre igual ao drive base — o módulo vira
// um único estágio tanh(drive*x) comum, sem nenhuma influência da fonte.
void testZeroSagIsPlainTanh()
{
    std::cout << "sag 0.0 vira tanh(drive*x) simples\n";

    const float drive = 2.0f;
    std::vector<float> buffer = {0.6f, -0.3f, 0.9f};

    PowerAmp powerAmp;
    powerAmp.setOversampling(1);  // curva pura, sem o atraso do filtro
    powerAmp.setDrive(drive);
    powerAmp.setSag(0.0f);
    powerAmp.process(buffer);

    checkClose(buffer[0], std::tanh(drive * 0.6f), "0.6 bate com tanh(drive*x) puro");
    checkClose(buffer[1], std::tanh(drive * -0.3f), "-0.3 bate com tanh(drive*x) puro");
    checkClose(buffer[2], std::tanh(drive * 0.9f), "0.9 bate com tanh(drive*x) puro");
}

// Uma nota fraca depois de 0,5 s de silêncio ou de som forte, a 1000 Hz.
float quietNoteAfter(float sag, bool loud)
{
    PowerAmp powerAmp;
    powerAmp.setOversampling(1);  // curva pura, sem o atraso do filtro
    powerAmp.setDrive(1.0f);
    powerAmp.setSag(sag);
    powerAmp.prepare(1000.0, 64);

    std::vector<float> history(500, loud ? 0.9f : 0.0f);
    powerAmp.process(history);

    std::vector<float> note = {0.05f};
    powerAmp.process(note);
    return note[0];
}

// O CORAÇÃO DO MÓDULO: um trecho forte deixa a fonte caída, e a nota fraca
// seguinte sai mais BAIXA — com menos tensão a válvula amplifica menos.
void testLoudPassageLeavesMemoryOnQuietNote()
{
    std::cout << "trecho alto deixa a fonte caida para a nota fraca seguinte\n";
    check(quietNoteAfter(1.0f, true) < 0.9f * quietNoteAfter(1.0f, false),
          "a mesma nota fraca sai mais baixa depois de um trecho alto");
}

void testHigherSagAmplifiesTheMemoryEffect()
{
    std::cout << "sag maior amplifica o efeito de memoria\n";
    const auto loss = [](float sag) { return quietNoteAfter(sag, false) - quietNoteAfter(sag, true); };
    check(loss(1.0f) > loss(0.4f) && loss(0.4f) > 0.0f, "a perda cresce com o knob");
    checkClose(loss(0.0f), 0.0f, "sag 0 nao tem memoria");
}

// O teto é a tensão da fonte. Com drive alto a saída encosta nele, e a
// diferença fica nua: sem sag, ~1; na posição do Plexi, uns 17% abaixo.
void testSagDipsTheOutputCeiling()
{
    std::cout << "sag sustentado afunda o teto da saida\n";

    const auto ceiling = [](float sag) -> float
    {
        PowerAmp powerAmp;
        powerAmp.setOversampling(1);
        powerAmp.setDrive(5.0f);
        powerAmp.setSag(sag);
        powerAmp.prepare(1000.0, 64);
        std::vector<float> sustained(1500, 0.9f);
        powerAmp.process(sustained);
        return sustained.back();
    };

    check(ceiling(0.0f) > 0.95f, "sem sag, o teto fica onde a tanh crava (~1)");
    check(std::fabs(ceiling(0.37f) - 0.83f) < 0.02f, "sag 0.37 da a queda de ~17% de um Plexi");
    check(ceiling(1.0f) > 0.2f && ceiling(1.0f) < 0.6f, "sag 1 exagera sem calar a potencia");
}

// Sag tira volume, nunca soma, e poupa o ataque: a palhetada sai antes de a
// fonte ceder. A versão anterior falhava aqui: Sag alto soava mais alto.
void testSagCompressesInsteadOfAddingVolume()
{
    std::cout << "sag comprime a sustentacao e poupa o ataque\n";

    const auto rms = [](const std::vector<float>& signal, std::size_t from, std::size_t to) {
        double sum = 0.0;
        for (std::size_t n = from; n < to; ++n) sum += static_cast<double>(signal[n]) * signal[n];
        return 10.0 * std::log10(sum / static_cast<double>(to - from));
    };
    for (const float level : {0.05f, 0.3f, 1.0f})
    {
        const auto render = [level](float sag) {
            PowerAmp powerAmp;
            powerAmp.setDrive(2.0f);
            powerAmp.setSag(sag);
            powerAmp.prepare(48000.0, 128);
            std::vector<float> signal(48000);
            for (std::size_t n = 0; n < signal.size(); ++n)
                signal[n] = level * static_cast<float>(std::sin(6.283185307179586 * 110.0 * n / 48000.0));
            powerAmp.process(signal);
            return signal;
        };
        const auto dry = render(0.0f), wet = render(1.0f);
        const double attack = rms(wet, 0, 480) - rms(dry, 0, 480);
        const double sustain = rms(wet, 24000, 48000) - rms(dry, 24000, 48000);
        check(attack < 0.01 && sustain < 0.0, "sag nao aumenta o volume");
        check(attack > sustain, "o ataque perde menos que a sustentacao");
        if (level == 1.0f) check(sustain < -3.0, "a pleno, sag 1 tira mais de 3 dB da sustentacao");
    }
}

// reset() devolve a fonte ao repouso — depois dele, uma nota fraca não
// deveria carregar nenhum resquício de sinal alto anterior.
//
// Comparamos contra uma instância nova processando a mesma amostra: as duas
// partem da fonte em repouso, então devem bater byte a byte.
void testResetClearsTheSagMemory()
{
    std::cout << "reset apaga a memoria do sag\n";

    PowerAmp aquecido;
    aquecido.setOversampling(1);  // curva pura, sem o atraso do filtro
    aquecido.setDrive(1.0f);
    aquecido.setSag(1.0f);
    aquecido.prepare(1000.0, 64);

    std::vector<float> alto(500, 0.9f);
    aquecido.process(alto);

    aquecido.reset();

    std::vector<float> notaFracaDepoisDoReset = {0.05f};
    aquecido.process(notaFracaDepoisDoReset);

    PowerAmp semHistorico;
    semHistorico.setOversampling(1);  // curva pura, sem o atraso do filtro
    semHistorico.setDrive(1.0f);
    semHistorico.setSag(1.0f);
    semHistorico.prepare(1000.0, 64);

    std::vector<float> notaFracaSemHistorico = {0.05f};
    semHistorico.process(notaFracaSemHistorico);

    checkClose(notaFracaDepoisDoReset[0], notaFracaSemHistorico[0],
               "depois do reset, a nota fraca sai identica a uma instancia nova");
}

// Os getters devolvem o que os setters guardaram.
void testParameterRoundTrip()
{
    std::cout << "setters e getters\n";

    PowerAmp powerAmp;
    powerAmp.setOversampling(1);  // curva pura, sem o atraso do filtro

    checkClose(powerAmp.drive(), 1.0f, "drive padrao e 1.0");
    checkClose(powerAmp.sag(), 0.3f, "sag padrao e 0.3");

    powerAmp.setDrive(2.5f);
    powerAmp.setSag(0.8f);

    checkClose(powerAmp.drive(), 2.5f, "drive vira 2.5");
    checkClose(powerAmp.sag(), 0.8f, "sag vira 0.8");
}

// Buffer vazio não pode quebrar.
void testEmptyBufferDoesNotCrash()
{
    std::cout << "buffer vazio\n";

    std::vector<float> buffer;

    PowerAmp powerAmp;
    powerAmp.setOversampling(1);  // curva pura, sem o atraso do filtro
    powerAmp.process(buffer);

    check(buffer.empty(), "buffer vazio continua vazio");
}

// ---------------------------------------------------------------------
// Presence

namespace
{
// RMS da saída de um seno pequeno (região quase linear da tanh) por um
// PowerAmp com o presence dado. Sem sag, para medir só o filtro.
double outputRms(float presence, double frequency)
{
    std::vector<float> buffer(4800 + 960);
    for (std::size_t n = 0; n < buffer.size(); ++n)
        buffer[n] = 0.01f * static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * frequency * static_cast<double>(n) / 48000.0));

    PowerAmp powerAmp;
    powerAmp.prepare(48000.0, 128);
    powerAmp.setDrive(0.5f);
    powerAmp.setSag(0.0f);
    powerAmp.setPresence(presence);
    powerAmp.reset();
    powerAmp.process(buffer);

    double sum = 0.0;
    for (std::size_t n = 960; n < buffer.size(); ++n)
        sum += static_cast<double>(buffer[n]) * buffer[n];
    return std::sqrt(sum / static_cast<double>(buffer.size() - 960));
}
}

// Presence realça os agudos e deixa o grave em paz — e em 0 não faz nada.
void testPresenceBoostsHighsOnly()
{
    std::cout << "presence realca os agudos sem mexer no grave\n";

    const double highBoostDb = 20.0 * std::log10(outputRms(1.0f, 8000.0) / outputRms(0.0f, 8000.0));
    const double lowChangeDb = 20.0 * std::log10(outputRms(1.0f, 100.0) / outputRms(0.0f, 100.0));

    std::cout << "    presence no maximo: +" << highBoostDb << " dB em 8 kHz, " << lowChangeDb << " dB em 100 Hz\n";

    check(highBoostDb > 6.0, "mais de 6 dB a mais em 8 kHz");
    check(std::fabs(lowChangeDb) < 0.5, "100 Hz praticamente igual (+-0.5 dB)");
}

void testPresenceDefaultsToNeutral()
{
    std::cout << "presence padrao e 0 (neutro)\n";

    PowerAmp powerAmp;
    checkClose(powerAmp.presence(), 0.0f, "padrao 0");
    powerAmp.setPresence(0.7f);
    checkClose(powerAmp.presence(), 0.7f, "vira 0.7");
}

void testLiveControlsRampWithoutSteps()
{
    for (const std::string id : {"drive", "sag", "presence"})
    {
        PowerAmp changed, reference;
        changed.setOversampling(1);
        reference.setOversampling(1);
        changed.prepare(48000.0, 128);
        reference.prepare(48000.0, 128);
        std::vector<float> a(4096), b;
        for (std::size_t n = 0; n < a.size(); ++n) a[n] = n % 2 ? -0.1f : 0.1f;
        b = a;
        changed.process(a);
        reference.process(b);
        changed.findParameter(id)->setNormalized(1.0f);
        a = {0.1f};
        b = a;
        changed.process(a);
        reference.process(b);
        check(std::fabs(a[0] - b[0]) < 0.001f, id + " nao cria degrau ao girar");
    }
    PowerAmp amp;
    amp.setOversampling(1);
    amp.setSag(0.0f);
    amp.prepare(48000.0, 128);
    amp.setDrive(5.0f);
    std::vector<float> signal(960, 0.05f);
    amp.process(signal);
    checkClose(signal.back(), std::tanh(0.25f), "drive chega ao destino apos a rampa de 20 ms");
}

void testOutputCouplingRemovesDcAndPreservesBass()
{
    PowerAmp amp;
    amp.setOversampling(1);
    amp.setSag(0.0f);
    amp.findParameter("coupling")->setValue(5.0f);
    amp.prepare(48000.0, 128);
    std::vector<float> dc(48000, 0.3f);
    amp.process(dc);
    check(std::fabs(dc.back()) < 1e-5f, "acoplamento remove DC da potencia");

    const auto level = [](float coupling) {
        PowerAmp filter;
        filter.setOversampling(1);
        filter.setSag(0.0f);
        filter.findParameter("coupling")->setValue(coupling);
        filter.prepare(48000.0, 128);
        std::vector<float> signal(96000);
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = 0.01f * static_cast<float>(std::sin(6.283185307179586 * 82.0 * n / 48000.0));
        filter.process(signal);
        double sum = 0.0;
        for (std::size_t n = 48000; n < signal.size(); ++n) sum += signal[n] * signal[n];
        return std::sqrt(sum / 48000.0);
    };
    check(std::fabs(20.0 * std::log10(level(5.0f) / level(0.0f))) < 0.1,
          "acoplamento altera menos de 0.1 dB no Mi grave");
    PowerAmp legacy;
    checkClose(legacy.findParameter("coupling")->value(), 0.0f, "preset antigo mantem acoplamento desligado");
}

// A carga do falante vem depois da curva: o grave cresce até com a potência
// no teto, e a distorção não muda de lugar.
void testSpeakerLoadShapesTheOutputAfterTheCurve()
{
    const auto run = [](float load, double hertz, float level) {
        PowerAmp amp;
        amp.setSag(0.0f);
        amp.setDrive(2.0f);
        if (load >= 0.0f) amp.findParameter("load")->setValue(load);
        amp.prepare(48000.0, 128);
        amp.reset();
        std::vector<float> signal(48000);
        for (std::size_t n = 0; n < signal.size(); ++n)
            signal[n] = level * static_cast<float>(std::sin(6.283185307179586 * hertz * static_cast<double>(n) / 48000.0));
        amp.process(signal);
        return signal;
    };
    const auto fundamental = [](const std::vector<float>& signal, double hertz) {
        double re = 0.0, im = 0.0;
        for (std::size_t n = 24000; n < signal.size(); ++n)
        {
            const double phase = 6.283185307179586 * hertz * static_cast<double>(n) / 48000.0;
            re += signal[n] * std::cos(phase);
            im += signal[n] * std::sin(phase);
        }
        return std::hypot(re, im);
    };
    const auto lift = [&](double hertz, float level) {
        return 20.0 * std::log10(fundamental(run(1.0f, hertz, level), hertz) / fundamental(run(0.0f, hertz, level), hertz));
    };
    check(run(-1.0f, 220.0, 0.5f) == run(0.0f, 220.0, 0.5f), "sem o parametro, a saida e plana como antes");
    for (const float level : {0.001f, 2.0f})
    {
        check(std::fabs(lift(107.0, level) - 9.3) < 0.7, "ressonancia do falante, limpo ou no teto");
        check(std::fabs(lift(400.0, level)) < 0.7, "o medio passa igual");
        check(lift(4000.0, level) > 5.0, "o agudo sobe com a bobina");
    }
}

int main()
{
    std::cout << "\n=== testes do PowerAmp ===\n\n";

    testSilenceStaysSilent();
    testOutputNeverLeavesRange();
    testZeroSagIsPlainTanh();
    testLoudPassageLeavesMemoryOnQuietNote();
    testHigherSagAmplifiesTheMemoryEffect();
    testSagDipsTheOutputCeiling();
    testSagCompressesInsteadOfAddingVolume();
    testResetClearsTheSagMemory();
    testParameterRoundTrip();
    testEmptyBufferDoesNotCrash();

    testPresenceBoostsHighsOnly();
    testPresenceDefaultsToNeutral();
    testLiveControlsRampWithoutSteps();
    testOutputCouplingRemovesDcAndPreservesBass();
    testSpeakerLoadShapesTheOutputAfterTheCurve();

    return reportResults();
}
