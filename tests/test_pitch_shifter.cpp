// Testes do PitchShifter (Marco 14: transposição).
//
// O critério do plano é medir o atraso e conferir notas, acordes e ataques.
// A altura é medida com o algoritmo de Goertzel (a energia de uma só
// frequência): a nota transposta tem de dominar a original e os vizinhos de
// meio tom. O atraso é medido com um impulso.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <random>
#include <vector>

#include "PitchShifter.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

// A bateria inteira roda nas duas vozes.
int g_voice = 0;

PitchShifter prepared(float semitones, float mix)
{
    PitchShifter shifter;
    shifter.findParameter("voice")->setValue(static_cast<float>(g_voice));
    shifter.setSemitones(semitones);
    shifter.setMix(mix);
    shifter.prepare(kSampleRate, 128);
    return shifter;
}

// Processa em blocos de 128, como o motor.
void run(PitchShifter& shifter, std::vector<float>& signal)
{
    for (std::size_t start = 0; start < signal.size(); start += 128)
    {
        const std::size_t end = std::min(signal.size(), start + 128);
        std::vector<float> block(signal.begin() + static_cast<long>(start), signal.begin() + static_cast<long>(end));
        shifter.process(block);
        std::copy(block.begin(), block.end(), signal.begin() + static_cast<long>(start));
    }
}

std::vector<float> tones(const std::vector<double>& hertz, double seconds, float amplitude = 0.4f)
{
    std::vector<float> signal(static_cast<std::size_t>(seconds * kSampleRate));
    for (std::size_t i = 0; i < signal.size(); ++i)
    {
        double sum = 0.0;
        for (double f : hertz)
            sum += std::sin(kTwoPi * f * static_cast<double>(i) / kSampleRate);
        signal[i] = static_cast<float>(amplitude * sum);
    }
    return signal;
}

// Energia de uma frequência no trecho final (depois de o atraso encher).
double power(const std::vector<float>& signal, double hertz, std::size_t from)
{
    const double coefficient = 2.0 * std::cos(kTwoPi * hertz / kSampleRate);
    double s1 = 0.0, s2 = 0.0;
    for (std::size_t i = from; i < signal.size(); ++i)
    {
        // Janela de Hann: sem ela, o vazamento de uma nota forte esconderia
        // a vizinha fraca.
        const double n = static_cast<double>(i - from) / static_cast<double>(signal.size() - from - 1);
        const double w = 0.5 - 0.5 * std::cos(kTwoPi * n);
        const double s = signal[i] * w + coefficient * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return s1 * s1 + s2 * s2 - coefficient * s1 * s2;
}

double decibels(double ratio)
{
    return 10.0 * std::log10(ratio + 1e-30);
}

double rms(const std::vector<float>& signal, std::size_t from)
{
    double sum = 0.0;
    for (std::size_t i = from; i < signal.size(); ++i)
        sum += static_cast<double>(signal[i]) * signal[i];
    return std::sqrt(sum / static_cast<double>(signal.size() - from));
}

double shifted(double hertz, int semitones)
{
    return hertz * std::exp2(semitones / 12.0);
}
}

void testZeroMixIsDry()
{
    std::cout << "mix 0 devolve o sinal intocado, sem atraso\n";
    PitchShifter shifter = prepared(-5.0f, 0.0f);
    std::vector<float> signal = tones({330.0}, 0.05);
    const std::vector<float> original = signal;
    run(shifter, signal);
    bool same = true;
    for (std::size_t i = 0; i < signal.size(); ++i)
        same = same && std::fabs(signal[i] - original[i]) < 1e-6f;
    check(same, "saída igual à entrada");
}

void testDeclaredLatency()
{
    std::cout << "o atraso declarado é curto e, com 0 semitons, é exato\n";
    PitchShifter shifter = prepared(0.0f, 1.0f);
    const std::size_t latency = shifter.latencySamples();
    const double ms = 1000.0 * static_cast<double>(latency) / kSampleRate;
    std::cout << "  latência declarada: " << latency << " amostras (" << ms << " ms)\n";
    if (g_voice == 0) check(ms > 12.0 && ms < 16.0, "entre 12 e 16 ms");
    else check(ms > 17.0 && ms < 21.0, "voz 1: entre 17 e 21 ms");

    std::vector<float> impulse(4096, 0.0f);
    impulse[100] = 1.0f;
    run(shifter, impulse);
    const auto peak = static_cast<std::size_t>(std::max_element(impulse.begin(), impulse.end(),
        [](float a, float b) { return std::fabs(a) < std::fabs(b); }) - impulse.begin());
    check(peak == 100 + latency, "o impulso sai exatamente na latência declarada");
    checkClose(impulse[peak], 1.0f, "sem perda de nível");

    // −0,4 arredonda para 0: o mesmo atraso fixo.
    PitchShifter almost = prepared(-0.4f, 1.0f);
    std::vector<float> again(4096, 0.0f);
    again[0] = 1.0f;
    run(almost, again);
    checkClose(again[latency], 1.0f, "semitons fracionários arredondam");
}

void testSingleNotes()
{
    std::cout << "uma nota sai na altura pedida, dominando a original e os vizinhos\n";
    for (int semitones : {-12, -2, -1, 5, 7, 12})
    {
        PitchShifter shifter = prepared(static_cast<float>(semitones), 1.0f);
        std::vector<float> signal = tones({220.0}, 1.0);
        const double inputLevel = rms(signal, 0);
        run(shifter, signal);
        const std::size_t from = signal.size() / 2;
        const double target = power(signal, shifted(220.0, semitones), from);
        const double original = power(signal, 220.0, from);
        const double below = power(signal, shifted(220.0, semitones - 1), from);
        const double above = power(signal, shifted(220.0, semitones + 1), from);
        const double level = 20.0 * std::log10(rms(signal, from) / inputLevel);
        std::cout << "  " << semitones << " st: alvo/original " << decibels(target / original)
                  << " dB, alvo/vizinhos " << decibels(target / std::max(below, above))
                  << " dB, nível " << level << " dB\n";
        check(decibels(target / original) > 20.0, "a original some (> 20 dB abaixo)");
        check(decibels(target / std::max(below, above)) > 15.0, "não sai meio tom errado");
        check(std::fabs(level) < 2.0, "nível dentro de ±2 dB");
    }
}

void testChord()
{
    std::cout << "um acorde desce inteiro: cada nota vai para o seu lugar\n";
    // Sol e Si (terça maior), um tom abaixo: Fá e Lá.
    const std::vector<double> chord = {196.0, 246.94, 293.66};
    PitchShifter shifter = prepared(-2.0f, 1.0f);
    std::vector<float> signal = tones(chord, 1.0, 0.25f);
    const double inputLevel = rms(signal, 0);
    run(shifter, signal);
    const std::size_t from = signal.size() / 2;
    double weakest = 1e30;
    double loudestOriginal = 0.0;
    for (double note : chord)
    {
        weakest = std::min(weakest, power(signal, shifted(note, -2), from));
        loudestOriginal = std::max(loudestOriginal, power(signal, note, from));
    }
    const double level = 20.0 * std::log10(rms(signal, from) / inputLevel);
    std::cout << "  nota transposta mais fraca / original mais forte: " << decibels(weakest / loudestOriginal)
              << " dB, nível " << level << " dB\n";
    check(decibels(weakest / loudestOriginal) > 15.0, "as três notas descem, as originais somem");
    check(std::fabs(level) < 3.0, "nível do acorde dentro de ±3 dB");
}

void testHarmonyMix()
{
    std::cout << "mix 0,5 soma original e oitava abaixo\n";
    PitchShifter shifter = prepared(-12.0f, 0.5f);
    std::vector<float> signal = tones({220.0}, 1.0);
    run(shifter, signal);
    const std::size_t from = signal.size() / 2;
    const double balance = decibels(power(signal, 110.0, from) / power(signal, 220.0, from));
    std::cout << "  oitava/original: " << balance << " dB\n";
    check(std::fabs(balance) < 3.0, "as duas no mesmo nível (±3 dB)");
}

void testAttack()
{
    std::cout << "um ataque sai dentro da janela de atraso, sem estourar\n";
    for (int semitones : {-1, 12})
    {
        PitchShifter shifter = prepared(static_cast<float>(semitones), 1.0f);
        std::vector<float> signal(48000, 0.0f);
        // Ataque de palheta: um pulso curto que decai.
        for (std::size_t i = 0; i < 480; ++i)
            signal[1000 + i] = static_cast<float>(0.9 * std::exp(-static_cast<double>(i) / 60.0)
                                                  * std::sin(kTwoPi * 330.0 * static_cast<double>(i) / kSampleRate));
        const double inputEnergy = std::pow(rms(signal, 0), 2.0);
        run(shifter, signal);
        std::size_t peak = 0;
        bool finite = true;
        for (std::size_t i = 0; i < signal.size(); ++i)
        {
            finite = finite && std::isfinite(signal[i]);
            if (std::fabs(signal[i]) > std::fabs(signal[peak]))
                peak = i;
        }
        const double arrival = 1000.0 * (static_cast<double>(peak) - 1000.0) / kSampleRate;
        // Eco do salto: o maior pico a mais de 4 ms do principal.
        float echo = 0.0f;
        std::size_t echoAt = peak;
        for (std::size_t i = 0; i < signal.size(); ++i)
            if ((i + 192 < peak || i > peak + 192) && std::fabs(signal[i]) > echo)
            {
                echo = std::fabs(signal[i]);
                echoAt = i;
            }
        const double gap = 1000.0 * (static_cast<double>(echoAt) - static_cast<double>(peak)) / kSampleRate;
        const double energy = std::pow(rms(signal, 0), 2.0);
        std::cout << "  " << semitones << " st: pico em " << arrival << " ms, valor " << signal[peak]
                  << ", maior eco " << echo << " a " << gap << " ms, energia " << energy / inputEnergy << "x\n";
        check(finite, "saída finita");
        check(arrival > 0.0 && arrival < 30.0, "o pico chega em até 30 ms");
        check(std::fabs(signal[peak]) > 0.3f, "o ataque não some");
        // Descendo, um trecho curto é pulado e nada se repete. Subindo, a
        // cabeça que salta relê o ataque (o método estica cada trecho para
        // caber mais ciclos): a cópia tem de cair a menos de 8 ms, onde o
        // ouvido funde as duas num ataque só, em vez de ouvir um eco.
        if (semitones < 0)
            check(echo < 0.2f * std::fabs(signal[peak]), "descendo, sem eco do salto");
        else
            check(std::fabs(gap) < 8.0 && echo <= std::fabs(signal[peak]), "subindo, a repetição cai a menos de 8 ms do ataque");
        check(energy < 2.0 * inputEnergy, "sem ganho de energia");
    }
}

void testKnobChangeIsSmooth()
{
    std::cout << "mudar de 0 para −2 semitons com a nota soando não estala\n";
    PitchShifter shifter = prepared(0.0f, 1.0f);
    std::vector<float> first = tones({110.0}, 0.5);
    std::vector<float> second = tones({110.0}, 0.5);
    // Continua a mesma senoide na segunda metade.
    for (std::size_t i = 0; i < second.size(); ++i)
        second[i] = static_cast<float>(0.4 * std::sin(kTwoPi * 110.0 * static_cast<double>(i + first.size()) / kSampleRate));
    float inputStep = 0.0f;
    for (std::size_t i = 1; i < first.size(); ++i)
        inputStep = std::max(inputStep, std::fabs(first[i] - first[i - 1]));
    run(shifter, first);
    shifter.setSemitones(-2.0f);
    run(shifter, second);
    float step = std::fabs(second[0] - first.back());
    for (std::size_t i = 1; i < second.size(); ++i)
        step = std::max(step, std::fabs(second[i] - second[i - 1]));
    std::cout << "  maior passo: " << step << " (entrada: " << inputStep << ")\n";
    check(step < 3.0f * inputStep, "nenhum salto maior que 3× o da própria onda");
}

void testNoiseStaysBounded()
{
    std::cout << "ruído forte não estoura a saída\n";
    std::mt19937 random(7);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    for (int semitones : {-12, -1, 12})
    {
        PitchShifter shifter = prepared(static_cast<float>(semitones), 1.0f);
        std::vector<float> signal(48000);
        for (float& sample : signal)
            sample = noise(random);
        run(shifter, signal);
        float peak = 0.0f;
        for (float sample : signal)
            peak = std::max(peak, std::fabs(sample));
        check(peak < 1.6f, "pico abaixo de 1,6 com entrada em ±1");
    }
}

void testResetAndPassthrough()
{
    std::cout << "sem prepare() passa intocado; reset() esquece o som\n";
    PitchShifter raw;
    std::vector<float> buffer = {0.25f, -0.5f};
    raw.process(buffer);
    checkClose(buffer[0], 0.25f, "0.25 continua");
    check(raw.bufferSize() == 0, "nenhum buffer alocado");

    PitchShifter shifter = prepared(-1.0f, 1.0f);
    std::vector<float> loud = tones({220.0}, 0.2);
    run(shifter, loud);
    shifter.reset();
    std::vector<float> silence(2048, 0.0f);
    run(shifter, silence);
    float peak = 0.0f;
    for (float sample : silence)
        peak = std::max(peak, std::fabs(sample));
    checkClose(peak, 0.0f, "depois do reset, silêncio");
}

// Quanto sobra fora dos harmônicos transpostos, em dB. É o tremor das emendas.
double residueDb(const std::vector<double>& notes, int semitones)
{
    PitchShifter shifter = prepared(static_cast<float>(semitones), 1.0f);
    std::vector<double> partials;
    for (double note : notes)
        for (int h = 1; h <= 4; ++h) partials.push_back(note * h);
    std::vector<float> signal(static_cast<std::size_t>(1.6 * kSampleRate));
    for (std::size_t i = 0; i < signal.size(); ++i)
        for (std::size_t p = 0; p < partials.size(); ++p)
            signal[i] += static_cast<float>(0.1 / static_cast<double>(p % 4 + 1)
                                            * std::sin(kTwoPi * partials[p] * static_cast<double>(i) / kSampleRate + 1.7 * static_cast<double>(p)));
    run(shifter, signal);

    // Tira por mínimos quadrados o seno e o cosseno de cada parcial esperada,
    // uma de cada vez, repetindo até assentar. O que fica é resíduo.
    const std::size_t from = signal.size() / 4;
    std::vector<double> rest(signal.begin() + static_cast<long>(from), signal.end());
    double total = 0.0;
    for (double v : rest) total += v * v;
    for (int pass = 0; pass < 6; ++pass)
        for (double partial : partials)
        {
            const double w = kTwoPi * shifted(partial, semitones) / kSampleRate;
            double c = 0.0, d = 0.0;
            for (std::size_t i = 0; i < rest.size(); ++i)
            {
                c += rest[i] * std::cos(w * static_cast<double>(i));
                d += rest[i] * std::sin(w * static_cast<double>(i));
            }
            c *= 2.0 / static_cast<double>(rest.size());
            d *= 2.0 / static_cast<double>(rest.size());
            for (std::size_t i = 0; i < rest.size(); ++i)
                rest[i] -= c * std::cos(w * static_cast<double>(i)) + d * std::sin(w * static_cast<double>(i));
        }
    double left = 0.0;
    for (double v : rest) left += v * v;
    return decibels(left / total);
}

void testOctavesDoNotWarble()
{
    std::cout << "voz 1: notas graves e power chords em oitava saem sem tremor\n";
    for (int semitones : {-12, 12})
        for (const auto& notes : {std::vector<double>{82.41}, std::vector<double>{82.41, 123.61, 164.81}, std::vector<double>{110.0, 165.0, 220.0}})
        {
            g_voice = 0;
            const double before = residueDb(notes, semitones);
            g_voice = 1;
            const double now = residueDb(notes, semitones);
            std::cout << "  " << semitones << " st, " << notes.size() << " nota(s): " << before << " -> " << now << " dB\n";
            check(now < -18.0 && now < before - 10.0, "resíduo abaixo de -18 dB e 10 dB menor que na voz 0");
        }
}

void testSplicedBlocksMatch()
{
    std::cout << "voz 1: o tamanho do bloco não muda a saída, em 44,1 e 96 kHz\n";
    for (double rate : {44100.0, 96000.0})
    {
        const std::vector<float> input = tones({110.0, 164.8}, 0.6, 0.3f);
        std::vector<float> reference;
        for (std::size_t block : {1u, 37u, 512u})
        {
            PitchShifter shifter;
            shifter.findParameter("voice")->setValue(1.0f);
            shifter.setSemitones(-7.0f);
            shifter.setMix(1.0f);
            shifter.prepare(rate, 512);
            std::vector<float> output;
            for (std::size_t start = 0; start < input.size(); start += block)
            {
                std::vector<float> part(input.begin() + static_cast<long>(start),
                                        input.begin() + static_cast<long>(std::min(start + block, input.size())));
                shifter.process(part);
                output.insert(output.end(), part.begin(), part.end());
            }
            if (reference.empty()) reference = output;
            check(output == reference, "mesma saída");
        }
    }
}

void runAll();

int main()
{
    std::cout << "\n=== testes do PitchShifter ===\n\n";

    for (g_voice = 0; g_voice <= 1; ++g_voice)
    {
        std::cout << "--- voz " << g_voice << " ---\n";
        runAll();
    }
    testOctavesDoNotWarble();
    testSplicedBlocksMatch();

    return reportResults();
}

void runAll()
{
    testZeroMixIsDry();
    testDeclaredLatency();
    testSingleNotes();
    testChord();
    testHarmonyMix();
    testAttack();
    testKnobChangeIsSmooth();
    testNoiseStaysBounded();
    testResetAndPassthrough();
}
