#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

#include "JubileePreamp.h"
#include "test_helpers.h"

namespace
{
constexpr double kRate = 48000.0;
constexpr int kChannels[]{JubileePreamp::Lead, JubileePreamp::Rhythm, JubileePreamp::RhythmClip};

std::vector<float> sine(float level, double hertz, std::size_t length = 24000)
{
    std::vector<float> signal(length);
    for (std::size_t n = 0; n < length; ++n)
        signal[n] = level * static_cast<float>(std::sin(6.283185307179586 * hertz * static_cast<double>(n) / kRate));
    return signal;
}

void set(JubileePreamp& preamp, int channel, float gain)
{
    preamp.findParameter("channel")->setValue(static_cast<float>(channel));
    preamp.findParameter("gain")->setValue(gain);
}

std::vector<float> render(int channel, float gain, float level, double hertz, int factor = 4)
{
    JubileePreamp preamp;
    set(preamp, channel, gain);
    preamp.setOversampling(factor);
    preamp.prepare(kRate, 128);
    auto signal = sine(level, hertz);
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

double distortion(const std::vector<float>& signal)
{
    double sum = 0.0;
    for (int k = 2; k < 10; ++k) sum += std::pow(magnitude(signal, 220.0 * k), 2.0);
    return std::sqrt(sum) / magnitude(signal, 220.0);
}

// No Lead, a nota limpa enquanto morre: a receita antiga guardava 25% de
// distorcao quase ate o silencio.
void testLeadCleansUp()
{
    std::cout << "Lead limpa quando a nota morre\n";
    const double loud = distortion(render(JubileePreamp::Lead, 0.5f, 0.2f, 220.0));
    const double soft = distortion(render(JubileePreamp::Lead, 0.5f, 0.005f, 220.0));
    std::cout << "  " << loud << ' ' << soft << '\n';
    check(loud > 0.12, "satura com som forte");
    check(soft < 0.03, "limpa com som fraco");
}

// Os LEDs seguram a onda: 12 dB a mais na entrada quase nao sobem a saida.
void testLedsHoldTheLevel()
{
    std::cout << "LEDs seguram o nivel do Lead\n";
    const double soft = magnitude(render(JubileePreamp::Lead, 0.7f, 0.1f, 220.0), 220.0);
    const double loud = magnitude(render(JubileePreamp::Lead, 0.7f, 0.4f, 220.0), 220.0);
    check(loud / soft < 1.4, "menos de 3 dB");
}

// Conta a mao, a 1 kHz com o Gain no meio (cursor em 0,1): entrada 3 dB; V1A
// 35,5; do pot a grade de V1B -10,5, com o bright de 1 nF por fora do cursor;
// V1B realimentada ate S, 6; V2A com realimentacao, 9; loop -21; V2B 36,5;
// escala de saida -32. Total: 26,5.
void testRhythmGainMatchesTheCircuit()
{
    std::cout << "ganho do Rhythm confere com o circuito\n";
    const double db = 20.0 * std::log10(magnitude(render(JubileePreamp::Rhythm, 0.5f, 0.0005f, 1000.0), 1000.0) / 0.0005);
    std::cout << "  " << db << " dB\n";
    check(std::fabs(db - 26.5) < 2.0, "Rhythm com Gain no meio");
}

void testChannelsDistortInOrder()
{
    std::cout << "Rhythm limpa, Clip quebra, Lead satura\n";
    const double rhythm = distortion(render(JubileePreamp::Rhythm, 0.5f, 0.1f, 220.0));
    const double clip = distortion(render(JubileePreamp::RhythmClip, 0.5f, 0.1f, 220.0));
    const double lead = distortion(render(JubileePreamp::Lead, 0.5f, 0.1f, 220.0));
    std::cout << "  " << rhythm << ' ' << clip << ' ' << lead << '\n';
    check(rhythm < 0.02, "Rhythm segue limpo com o Gain no meio");
    check(clip > 3.0 * rhythm && lead > 1.5 * clip, "Clip fica entre os dois");
    const double soft = magnitude(render(JubileePreamp::RhythmClip, 1.0f, 0.1f, 220.0), 220.0);
    const double loud = magnitude(render(JubileePreamp::RhythmClip, 1.0f, 0.4f, 220.0), 220.0);
    check(loud / soft < 1.5, "os diodos seguram o nivel");
}

void testLeadMasterOnlyMovesLead()
{
    std::cout << "Lead Master\n";
    for (const int channel : kChannels)
    {
        JubileePreamp preamp;
        set(preamp, channel, 0.5f);
        preamp.findParameter("lead")->setValue(0.25f);
        preamp.prepare(kRate, 128);
        auto signal = sine(0.1f, 220.0);
        preamp.process(signal);
        const double ratio = magnitude(signal, 220.0) / magnitude(render(channel, 0.5f, 0.1f, 220.0), 220.0);
        std::cout << "  canal " << channel << ": " << ratio << '\n';
        check(channel == JubileePreamp::Lead ? ratio > 0.3 && ratio < 0.8 : std::fabs(ratio - 1.0) < 1e-3,
              "abaixa so o Lead");
    }
}

void testSilenceResetAndBadInput()
{
    std::cout << "silencio, reset e entrada invalida\n";
    for (const int channel : kChannels)
    {
        JubileePreamp preamp;
        set(preamp, channel, 0.8f);
        preamp.prepare(kRate, 128);
        std::vector<float> silence(4800, 0.0f);
        preamp.process(silence);
        bool quiet = true;
        for (const float x : silence) quiet = quiet && std::fabs(x) < 1e-6f;
        check(quiet, "silencio continua silencio");

        {
            std::vector<float> loud(9600);
            for (std::size_t n = 0; n < loud.size(); ++n) loud[n] = n % 97 < 48 ? 20.0f : -20.0f;
            loud[100] = std::numeric_limits<float>::quiet_NaN();
            loud[200] = std::numeric_limits<float>::infinity();
            preamp.process(loud);
            bool finite = true;
            for (const float x : loud) finite = finite && std::isfinite(x) && std::fabs(x) < 12.0f;
            check(finite, "sinal absurdo, NaN e infinito nao escapam");
        }
        preamp.reset();
        std::vector<float> after(480, 0.01f), fresh(480, 0.01f);
        preamp.process(after);
        JubileePreamp other;
        set(other, channel, 0.8f);
        other.prepare(kRate, 128);
        other.process(fresh);
        check(after == fresh, "reset volta ao repouso");
    }
}

// Troca tocando: sem estalo, com a mesma latencia, e chega ao som do canal.
void testSwitchingWhilePlaying()
{
    std::cout << "troca de canal tocando\n";
    for (const int from : kChannels)
        for (const int to : kChannels)
        {
            if (from == to) continue;
            JubileePreamp preamp;
            set(preamp, from, 0.5f);
            preamp.prepare(kRate, 128);
            const auto dry = sine(0.05f, 220.0, 48000);
            std::vector<float> out;
            std::vector<float> block;
            block.reserve(128);
            for (std::size_t n = 0; n < dry.size(); n += 128)
            {
                if (n == 24064) preamp.findParameter("channel")->setValue(static_cast<float>(to));
                block.assign(dry.begin() + static_cast<std::ptrdiff_t>(n), dry.begin() + static_cast<std::ptrdiff_t>(std::min(n + 128, dry.size())));
                preamp.process(block);
                out.insert(out.end(), block.begin(), block.end());
            }
            const auto jump = [&out](std::size_t begin, std::size_t end) {
                float largest = 0.0f;
                for (std::size_t n = begin; n < end; ++n) largest = std::max(largest, std::fabs(out[n] - out[n - 1]));
                return largest;
            };
            const float steady = std::max(jump(20000, 24000), jump(44000, 48000));
            check(jump(24000, 28000) < 1.6f * steady, "sem degrau na troca");
            const std::vector<float> tail(out.end() - 24000, out.end());
            const double level = magnitude(tail, 220.0) / magnitude(render(to, 0.5f, 0.05f, 220.0), 220.0);
            check(std::fabs(level - 1.0) < 0.02, "chega ao nivel do canal novo");
        }
}

void testLatencyAndOversampling()
{
    std::cout << "latencia igual nos canais e fatores de oversampling\n";
    for (const int channel : kChannels)
    {
        JubileePreamp preamp;
        set(preamp, channel, 0.5f);
        preamp.prepare(kRate, 128);
        std::vector<float> click(512, 0.0f);
        click[100] = 0.001f;
        preamp.process(click);
        std::size_t peak = 0;
        for (std::size_t n = 0; n < click.size(); ++n)
            if (std::fabs(click[n]) > std::fabs(click[peak])) peak = n;
        check(peak >= 100 + preamp.latencySamples() && peak <= 104 + preamp.latencySamples(), "pico na latencia declarada");

        const double two = magnitude(render(channel, 0.5f, 0.05f, 220.0, 2), 220.0);
        const double eight = magnitude(render(channel, 0.5f, 0.05f, 220.0, 8), 220.0);
        check(std::fabs(20.0 * std::log10(two / eight)) < 0.3, "2x e 8x dao o mesmo nivel");
    }
}

void testNewtonStaysShort()
{
    std::cout << "iteracoes por amostra\n";
    JubileePreamp::Core core;
    long total = 0, worst = 0, count = 0;
    bool finite = true;
    using Panel = JubileePreamp::Panel;
    for (Panel panel : {Panel{.lead = true}, Panel{.lead = false, .clip = 0.0}, Panel{.lead = false, .clip = 1.0}})
        for (const double wiper : {0.001, 0.1, 1.0})
        {
            panel.wiper = wiper;
            core.prepare(1.0 / 192000.0, panel);
            for (int n = 0; n < 40000; ++n)
            {
                const double volts = 60.0 * std::sin(6.283185307179586 * 220.0 * n / 192000.0) * (n % 7 == 0 ? 1.0 : 0.98);
                finite = finite && std::isfinite(core.process(volts));
                total += core.iterations();
                worst = std::max<long>(worst, core.iterations());
                ++count;
            }
        }
    std::cout << "  media " << static_cast<double>(total) / static_cast<double>(count) << ", maximo " << worst << '\n';
    check(finite, "saida finita");
    check(worst < 16 && total < 5 * count, "Newton converge em poucos passos");
}
}

int main()
{
    testLeadCleansUp();
    testLedsHoldTheLevel();
    testRhythmGainMatchesTheCircuit();
    testChannelsDistortInOrder();
    testLeadMasterOnlyMovesLead();
    testSilenceResetAndBadInput();
    testSwitchingWhilePlaying();
    testLatencyAndOversampling();
    testNewtonStaysShort();
    return reportResults();
}
