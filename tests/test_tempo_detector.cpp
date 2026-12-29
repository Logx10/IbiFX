// Testes do TempoDetector — áudios em que o BPM certo é conhecido.
//
// A infra de verificação vive em test_helpers.h.

#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <vector>

#include "DrumMachine.h"
#include "MasterTransport.h"
#include "TempoDetector.h"
#include "test_helpers.h"

namespace
{
std::vector<float> silence(double seconds, double sampleRate)
{
    return std::vector<float>(static_cast<std::size_t>(seconds * sampleRate), 0.0f);
}

void addClick(std::vector<float>& audio, double seconds, double sampleRate, float level = 0.8f)
{
    const auto start = static_cast<std::size_t>(std::llround(seconds * sampleRate));
    for (std::size_t i = 0; i < 2000 && start + i < audio.size(); ++i)
        audio[start + i] += level * static_cast<float>(std::exp(-static_cast<double>(i) / 300.0) * std::sin(static_cast<double>(i) * 0.15));
}

// A bateria do próprio IbiFX, depois de `lead` segundos de silêncio.
std::vector<float> drums(int style, float bpm, double sampleRate, double lead, double seconds)
{
    MasterTransport transport;
    transport.prepare(sampleRate);
    transport.setBpm(bpm);
    transport.play();
    DrumMachine machine(transport);
    machine.setStyle(style);
    machine.prepare(sampleRate);

    std::vector<float> audio = silence(lead, sampleRate), block;
    const auto total = static_cast<std::size_t>(seconds * sampleRate);
    for (std::size_t position = 0; position < total; position += 512)
    {
        block.assign(512, 0.0f);
        machine.process(block, position);
        audio.insert(audio.end(), block.begin(), block.end());
    }
    return audio;
}

// Distância até a batida mais próxima da grade, em segundos.
double phaseError(double at, double origin, double bpm)
{
    const double beat = 60.0 / bpm;
    return std::abs(std::remainder(at - origin, beat));
}

void testDrumStyles()
{
    std::cout << "as seis levadas da bateria\n";
    constexpr double kLead = 0.7;
    for (int style = 0; style < DrumMachine::styleCount(); ++style)
        for (const float bpm : {84.5f, 96.0f, 108.0f, 120.0f, 133.3f})
        {
            const double sampleRate = style % 2 == 0 ? 44100.0 : 48000.0;
            const TempoEstimate tempo = detectTempo(drums(style, bpm, sampleRate, kLead, 20.0), sampleRate);
            check(std::abs(tempo.bpm - bpm) < 0.02 && tempo.steady && phaseError(tempo.firstBeatSeconds, kLead, bpm) < 0.003,
                  std::string(DrumMachine::styleName(style)) + " a " + std::to_string(bpm) + " (achou " + std::to_string(tempo.bpm) + ")");
        }
}

// Fora dos andamentos médios, metade ou dobro é aceitável (é a mesma levada
// contada de outro jeito); qualquer outra relação é erro.
void testExtremesAreOnlyOffByAnOctave()
{
    std::cout << "andamentos extremos: so metade ou dobro\n";
    for (int style = 0; style < DrumMachine::styleCount(); ++style)
        for (const float bpm : {60.0f, 72.0f, 165.0f, 180.0f})
        {
            const TempoEstimate tempo = detectTempo(drums(style, bpm, 44100.0, 0.0, 20.0), 44100.0);
            const double octave = std::exp2(std::round(std::log2(tempo.bpm / static_cast<double>(bpm))));
            check(tempo.found() && std::abs(tempo.bpm / octave - static_cast<double>(bpm)) < 0.02 && octave >= 0.5 && octave <= 2.0,
                  std::string(DrumMachine::styleName(style)) + " a " + std::to_string(bpm) + " (achou " + std::to_string(tempo.bpm) + ")");
        }
}

void testFirstBeatAfterSilence()
{
    std::cout << "primeira batida depois de um silencio\n";
    constexpr double kSampleRate = 44100.0;
    std::vector<float> audio = silence(30.0, kSampleRate);
    int beat = 0;
    for (double at = 3.217; at < 30.0; at += 60.0 / 110.0, ++beat) addClick(audio, at, kSampleRate, beat % 3 == 0 ? 0.9f : 0.3f);
    const TempoEstimate tempo = detectTempo(audio, kSampleRate);
    check(std::abs(tempo.bpm - 110.0) < 0.01, "3/4 a 110 BPM");
    check(std::abs(tempo.firstBeatSeconds - 3.217) < 0.002, "a grade comeca no primeiro som, nao no silencio");
}

void testHumanTiming()
{
    std::cout << "musico que nao e maquina\n";
    constexpr double kSampleRate = 44100.0;
    std::mt19937 generator(7);
    std::normal_distribution<double> jitter(0.0, 0.010);
    std::vector<float> audio = silence(60.0, kSampleRate);
    for (double at = 0.5; at < 59.5; at += 60.0 / 97.3) addClick(audio, at + jitter(generator), kSampleRate);
    const TempoEstimate steady = detectTempo(audio, kSampleRate);
    check(std::abs(steady.bpm - 97.3) < 0.1 && steady.steady, "10 ms de folga nas batidas: 97,3 BPM");

    // De 100 a 110 BPM em um minuto.
    std::vector<double> truth;
    audio = silence(60.0, kSampleRate);
    for (double at = 0.5; at < 60.0; at += 60.0 / (100.0 + 10.0 * at / 60.0))
    {
        truth.push_back(at);
        addClick(audio, at, kSampleRate);
    }
    const TempoEstimate rushing = detectTempo(audio, kSampleRate);
    check(rushing.bpm > 103.0 && rushing.bpm < 107.0 && !rushing.steady, "acelerando de 100 a 110: media perto de 105, sem andamento fixo");
    bool followed = rushing.beats.size() + 2 >= truth.size();
    for (const double beat : rushing.beats)
    {
        double nearest = 1.0;
        for (const double at : truth) nearest = std::min(nearest, std::abs(at - beat));
        followed = followed && nearest < 0.01;
    }
    check(followed, "as batidas acompanham a aceleracao");
}

void testNothingToFind()
{
    std::cout << "sem andamento\n";
    constexpr double kSampleRate = 44100.0;
    check(!detectTempo({}, kSampleRate).found() && !detectTempo(silence(20.0, kSampleRate), kSampleRate).found(), "vazio e silencio");
    check(!detectTempo(drums(0, 120.0f, kSampleRate, 0.0, 2.0), kSampleRate).found(), "dois segundos e pouco");
    check(!detectTempo(drums(0, 120.0f, kSampleRate, 0.0, 8.0), 0.0).found(), "sample rate invalido");

    std::mt19937 generator(3);
    std::normal_distribution<float> noise(0.0f, 0.1f);
    std::vector<float> audio = silence(30.0, kSampleRate);
    for (float& value : audio) value = noise(generator);
    check(!detectTempo(audio, kSampleRate).found(), "ruido");

    std::uniform_real_distribution<double> chance(1e-9, 1.0);
    bool fooled = false;
    for (int take = 0; take < 4; ++take)
    {
        audio = silence(40.0, kSampleRate);
        for (double at = 0.2; at < 40.0; at += 0.1 - 0.35 * std::log(chance(generator)))
            addClick(audio, at, kSampleRate, static_cast<float>(0.3 + 0.6 * chance(generator)));
        fooled = fooled || detectTempo(audio, kSampleRate).found();
    }
    check(!fooled, "notas em horas aleatorias");

    audio = drums(0, 120.0f, kSampleRate, 0.0, 10.0);
    audio[1000] = std::numeric_limits<float>::quiet_NaN();
    audio[2000] = std::numeric_limits<float>::infinity();
    check(std::abs(detectTempo(audio, kSampleRate).bpm - 120.0) < 0.02, "NaN e infinito no arquivo nao atrapalham");
}

void testOnsets()
{
    std::cout << "ataques\n";
    constexpr double kSampleRate = 48000.0;
    std::vector<float> audio = silence(3.0, kSampleRate);
    const std::vector<double> truth{0.25, 0.5, 1.1, 1.3, 2.4};
    for (std::size_t i = 0; i < truth.size(); ++i) addClick(audio, truth[i], kSampleRate, i % 2 == 0 ? 0.8f : 0.05f);
    const std::vector<std::size_t> onsets = detectOnsets(audio, kSampleRate);
    bool exact = onsets.size() == truth.size();
    for (std::size_t i = 0; exact && i < truth.size(); ++i)
        exact = std::abs(static_cast<double>(onsets[i]) / kSampleRate - truth[i]) < 0.001;
    check(exact, "cinco ataques, fortes e fracos, a menos de 1 ms");
}
}

int main()
{
    testDrumStyles();
    testExtremesAreOnlyOffByAnOctave();
    testFirstBeatAfterSilence();
    testHumanTiming();
    testNothingToFind();
    testOnsets();
    return reportResults();
}
