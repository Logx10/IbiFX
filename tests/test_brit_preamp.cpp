#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

#include "BritPreamp.h"
#include "test_helpers.h"

namespace
{
constexpr double kRate = 48000.0;
constexpr int kCircuits[]{BritPreamp::Plexi, BritPreamp::Lead800, BritPreamp::Major200, BritPreamp::Chime30,
                        BritPreamp::Tweed59};

std::vector<float> render(int circuit, float gain, float volts, double hertz, int factor = 4)
{
    BritPreamp preamp;
    preamp.findParameter("circuit")->setValue(static_cast<float>(circuit));
    preamp.findParameter("gain")->setValue(gain);
    preamp.setOversampling(factor);
    preamp.prepare(kRate, 128);
    std::vector<float> signal(24000);
    for (std::size_t n = 0; n < signal.size(); ++n)
        signal[n] = volts * static_cast<float>(std::sin(6.283185307179586 * hertz * static_cast<double>(n) / kRate));
    preamp.process(signal);
    return signal;
}

double magnitude(const std::vector<float>& signal, double hertz)
{
    double re = 0.0, im = 0.0;
    for (std::size_t n = 12000; n < signal.size(); ++n)
    {
        const double phase = 6.283185307179586 * hertz * static_cast<double>(n) / kRate;
        re += signal[n] * std::cos(phase);
        im += signal[n] * std::sin(phase);
    }
    return std::hypot(re, im) / 6000.0;
}

double gainDb(int circuit, float gain, double hertz)
{
    return 20.0 * std::log10(magnitude(render(circuit, gain, 0.0005f, hertz), hertz) / 0.0005);
}

double harmonic(const std::vector<float>& signal, int order)
{
    return magnitude(signal, 220.0 * order) / magnitude(signal, 220.0);
}

// Contas a mao com 12AX7: Plexi 35,5 + 36 dB com -6 da mistura e ~+5 do canal
// normal; 800 35,6 + 17,7 + 32 com -3,3 e -6; 200 35 + 34 com -6 e ~+6 do
// canal normal; 30 36 + 35 com -1,5 dos 500 pF; Tweed 29,5 da 12AY7 + 31,5 de
// V2 sem capacitor no catodo, com -6 e +6 dos dois canais. Menos 32 dB da
// escala de saida (40 V = 1).
void testOpenGainMatchesTheCircuit()
{
    std::cout << "ganho aberto confere com a conta do circuito\n";
    check(std::fabs(gainDb(BritPreamp::Plexi, 1.0f, 1000.0) - 38.5) < 3.0, "Plexi com Gain em 1");
    check(std::fabs(gainDb(BritPreamp::Lead800, 1.0f, 1000.0) - 45.0) < 3.0, "800 com Gain em 1");
    check(std::fabs(gainDb(BritPreamp::Major200, 1.0f, 1000.0) - 37.0) < 3.0, "200 com Gain em 1");
    check(std::fabs(gainDb(BritPreamp::Chime30, 1.0f, 1000.0) - 37.5) < 3.0, "30 com Gain em 1");
    std::cout << "  Tweed " << gainDb(BritPreamp::Tweed59, 1.0f, 1000.0) << " dB\n";
    check(std::fabs(gainDb(BritPreamp::Tweed59, 1.0f, 1000.0) - 29.0) < 3.0, "Tweed com Gain em 1");
}

void testBrightCapacitorFadesAsGainOpens()
{
    std::cout << "bright some quando o Gain abre\n";
    for (const int circuit : {BritPreamp::Plexi, BritPreamp::Lead800, BritPreamp::Chime30})
    {
        const auto tilt = [&](float gain) { return gainDb(circuit, gain, 4000.0) - gainDb(circuit, gain, 1000.0); };
        // Os 100 pF do 30 já agem quase por inteiro na metade do curso.
        const double extra = circuit == BritPreamp::Chime30 ? 0.0 : 2.0;
        check(tilt(0.15f) > tilt(0.5f) + extra && tilt(0.5f) > tilt(1.0f) + 3.0, "agudo sobra mais com Gain baixo");
    }
}

void testEachCircuitHasItsOwnDistortion()
{
    std::cout << "cada circuito distorce do seu jeito\n";
    const auto plexi = render(BritPreamp::Plexi, 0.5f, 0.1f, 220.0);
    const auto lead = render(BritPreamp::Lead800, 0.5f, 0.1f, 220.0);
    check(harmonic(lead, 3) > 3.0 * harmonic(plexi, 3), "o 800 ja distorce onde o Plexi ainda limpa");
    const auto pushed = render(BritPreamp::Lead800, 0.75f, 0.3f, 220.0);
    check(harmonic(pushed, 2) > 0.08, "o cold clipper deixa segundo harmonico forte");
}

void testSilenceResetAndBadInput()
{
    std::cout << "silencio, reset e entrada invalida\n";
    for (const int circuit : kCircuits)
    {
        BritPreamp preamp;
        preamp.findParameter("circuit")->setValue(static_cast<float>(circuit));
        preamp.prepare(kRate, 128);
        std::vector<float> silence(4800, 0.0f);
        preamp.process(silence);
        bool quiet = true;
        for (const float x : silence) quiet = quiet && std::fabs(x) < 1e-6f;
        check(quiet, "silencio continua silencio");

        std::vector<float> loud(9600);
        for (std::size_t n = 0; n < loud.size(); ++n) loud[n] = n % 97 < 48 ? 20.0f : -20.0f;
        loud[100] = std::numeric_limits<float>::quiet_NaN();
        loud[200] = std::numeric_limits<float>::infinity();
        preamp.process(loud);
        bool finite = true;
        for (const float x : loud) finite = finite && std::isfinite(x) && std::fabs(x) < 8.0f;
        check(finite, "sinal absurdo, NaN e infinito nao escapam");

        preamp.reset();
        std::vector<float> after(480, 0.01f), fresh(480, 0.01f);
        preamp.process(after);
        BritPreamp other;
        other.findParameter("circuit")->setValue(static_cast<float>(circuit));
        other.prepare(kRate, 128);
        other.process(fresh);
        check(after == fresh, "reset volta ao repouso");
    }
}

// Trocar Plexi por 800 numa cadeia ja montada so muda o parametro.
void testCircuitChangesWithoutPrepare()
{
    std::cout << "troca de circuito sem prepare\n";
    BritPreamp preamp;
    preamp.prepare(kRate, 128);
    std::vector<float> signal(24000);
    for (std::size_t n = 0; n < signal.size(); ++n)
        signal[n] = 0.1f * static_cast<float>(std::sin(6.283185307179586 * 220.0 * static_cast<double>(n) / kRate));
    const auto dry = signal;
    for (const int circuit : {BritPreamp::Lead800, BritPreamp::Major200, BritPreamp::Chime30, BritPreamp::Tweed59})
    {
        preamp.findParameter("circuit")->setValue(static_cast<float>(circuit));
        signal = dry;
        preamp.process(signal);
        check(signal == render(circuit, 0.5f, 0.1f, 220.0), "igual a um amp montado do zero");
    }
}

void testGainZeroMutesAndOversamplingAgrees()
{
    std::cout << "Gain zero e fatores de oversampling\n";
    for (const int circuit : kCircuits)
    {
        check(gainDb(circuit, 0.0f, 1000.0) < -40.0, "Gain em zero cala o pre");
        const double two = magnitude(render(circuit, 0.5f, 0.05f, 220.0, 2), 220.0);
        const double eight = magnitude(render(circuit, 0.5f, 0.05f, 220.0, 8), 220.0);
        check(std::fabs(20.0 * std::log10(two / eight)) < 0.3, "2x e 8x dao o mesmo nivel");
    }
}
}

int main()
{
    testOpenGainMatchesTheCircuit();
    testBrightCapacitorFadesAsGainOpens();
    testEachCircuitHasItsOwnDistortion();
    testSilenceResetAndBadInput();
    testCircuitChangesWithoutPrepare();
    testGainZeroMutesAndOversamplingAgrees();
    return reportResults();
}
