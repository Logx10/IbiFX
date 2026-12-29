// Testes do NoteValue — a duração das notas, e se os pedais de verdade
// repetem ou ondulam no tempo que a conta diz.
//
// A infra de verificação vive em test_helpers.h.

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "GearLibrary.h"
#include "ModuleChain.h"
#include "NoteValue.h"
#include "Preset.h"
#include "test_helpers.h"

namespace
{
constexpr NoteValue kQuarter{-2, NoteFeel::Straight};
constexpr NoteValue kEighth{-3, NoteFeel::Straight};
constexpr NoteValue kDottedEighth{-3, NoteFeel::Dotted};
constexpr NoteValue kEighthTriplet{-3, NoteFeel::Triplet};
constexpr double kSampleRate = 48000.0;

bool close(double a, double b, double tolerance = 1e-9)
{
    return std::abs(a - b) <= tolerance;
}

void testDurations()
{
    std::cout << "duracao das notas\n";
    check(close(noteSeconds(kQuarter, 120.0), 0.5), "1/4 a 120 BPM = 500 ms");
    check(close(noteSeconds(kDottedEighth, 120.0), 0.375), "1/8 pontuada a 120 BPM = 375 ms");
    check(close(noteSeconds(kEighth, 120.0), 0.25), "1/8 a 120 BPM = 250 ms");
    check(close(noteSeconds(kEighthTriplet, 120.0) * 3.0, 0.5), "tres tercinas de 1/8 = uma batida");
    check(close(noteSeconds({0, NoteFeel::Straight}, 60.0), 4.0), "1/1 a 60 BPM = 4 s");
    check(close(noteHertz({0, NoteFeel::Straight}, 120.0), 0.5), "1/1 a 120 BPM = 0,5 Hz");
    check(noteSeconds(kQuarter, 0.0) == 0.0 && noteSeconds(kQuarter, -90.0) == 0.0
              && noteSeconds(kQuarter, std::numeric_limits<double>::quiet_NaN()) == 0.0
              && noteHertz(kQuarter, std::numeric_limits<double>::infinity()) == 0.0,
          "BPM invalido devolve 0");
}

void testIds()
{
    std::cout << "nomes para o preset\n";
    check(noteId(kQuarter) == "1/4" && noteId(kDottedEighth) == "1/8d" && noteId(kEighthTriplet) == "1/8t"
              && noteId({1, NoteFeel::Straight}) == "2/1" && noteId({0, NoteFeel::Straight}) == "1/1",
          "nomes esperados");

    std::set<std::string> ids;
    bool roundTrip = true;
    for (int division = kShortestNoteDivision; division <= kLongestNoteDivision; ++division)
        for (const NoteFeel feel : {NoteFeel::Straight, NoteFeel::Dotted, NoteFeel::Triplet})
        {
            const NoteValue note{division, feel};
            ids.insert(noteId(note));
            roundTrip = roundTrip && parseNote(noteId(note)) == note;
        }
    check(roundTrip && ids.size() == 24, "24 nomes diferentes, todos vao e voltam");
    check(!parseNote("") && !parseNote("1/5") && !parseNote("1/64") && !parseNote("1/8x") && !parseNote(" 1/4"),
          "texto desconhecido e recusado");
}

void testFit()
{
    std::cout << "nota que nao cabe no pedal\n";
    const auto fits = fitNoteToTime(kQuarter, 120.0, 0.02, 0.6f);
    check(fits && !fits->adjusted && fits->note == kQuarter && close(fits->seconds, 0.5), "1/4 a 120 cabe no Analog Echo");

    const auto limit = fitNoteToTime(kQuarter, 100.0, 0.02, 0.6f);
    check(limit && !limit->adjusted, "1/4 a 100 BPM (600 ms) cabe, no limite");

    const auto half = fitNoteToTime(kQuarter, 80.0, 0.02, 0.6f);
    check(half && half->adjusted && half->note == kEighth && close(half->seconds, 0.375), "1/4 a 80 BPM vira 1/8 e avisa");

    const auto dotted = fitNoteToTime({-2, NoteFeel::Dotted}, 80.0, 0.02, 0.6f);
    check(dotted && dotted->note == kDottedEighth, "o ponto continua pontuado");

    const auto slow = fitNoteToRate({2, NoteFeel::Straight}, 60.0, 0.1f, 8.0f);
    check(slow && slow->adjusted && slow->note == NoteValue{1, NoteFeel::Straight} && close(slow->hertz, 0.125),
          "volta de 16 s em um Rate que vai ate 0,1 Hz vira 8 s");

    const auto fast = fitNoteToRate({-5, NoteFeel::Straight}, 240.0, 0.1f, 5.0f);
    check(fast && fast->adjusted && fast->hertz <= 5.0, "rapida demais vira a nota mais longa que cabe");

    check(!fitNoteToTime(kQuarter, 0.0, 0.02, 0.6) && !fitNoteToTime(kQuarter, 120.0, 0.6, 0.02)
              && !fitNoteToTime(kQuarter, 120.0, 0.51, 0.52) && !fitNoteToRate(kQuarter, 120.0, 0.0, 5.0)
              && !fitNoteToTime({9, NoteFeel::Straight}, 120.0, 0.0, 100.0),
          "BPM, faixa ou nota invalidos: nada");
}

const GearControl* findControl(const GearModel& gear, const std::string& parameterId)
{
    const auto it = std::find_if(gear.controls.begin(), gear.controls.end(),
                                 [&](const GearControl& control) { return control.parameterId == parameterId; });
    return it == gear.controls.end() ? nullptr : &*it;
}

// Monta o pedal de fábrica com alguns botões trocados.
void build(const GearLibrary& library, const std::string& id, const std::vector<std::pair<std::string, float>>& values, ModuleChain& chain)
{
    preset::apply(library.buildSignalChain({id}, "teste"), chain);
    for (std::size_t i = 0; i < chain.size(); ++i)
        for (const auto& [name, value] : values)
            if (Parameter* parameter = chain.moduleAt(i).findParameter(name)) parameter->setValue(value);
    chain.prepare(kSampleRate, 128);
}

struct Stereo
{
    std::vector<float> left, right;
};

Stereo run(ModuleChain& chain, const std::vector<float>& input)
{
    Stereo out;
    for (std::size_t start = 0; start < input.size(); start += 128)
    {
        std::vector<float> left(input.begin() + static_cast<std::ptrdiff_t>(start),
                                input.begin() + static_cast<std::ptrdiff_t>(std::min(start + 128, input.size())));
        std::vector<float> right(left);
        chain.processStereo(left, right);
        out.left.insert(out.left.end(), left.begin(), left.end());
        out.right.insert(out.right.end(), right.begin(), right.end());
    }
    return out;
}

// Uma nota curta entra em 0; a primeira repetição tem de sair na nota pedida.
void testEchoesLandOnTheNote()
{
    std::cout << "os ecos repetem na nota\n";
    const GearLibrary library;
    std::vector<float> input(static_cast<std::size_t>(0.9 * kSampleRate), 0.0f);
    for (std::size_t i = 0; i < 480; ++i)
        input[i] = static_cast<float>(0.3 * std::sin(std::numbers::pi * static_cast<double>(i) / 480.0)
                                      * std::sin(2.0 * std::numbers::pi * 400.0 * static_cast<double>(i) / kSampleRate));

    for (const std::string id : {"stomp.analog-echo", "rack.slapback", "rack.digital-delay", "rack.long-echo", "rack.ping-pong"})
    {
        const GearModel* gear = library.find(id);
        const GearControl* time = gear ? findControl(*gear, "time") : nullptr;
        if (!time)
        {
            check(false, id + " tem o botao Time");
            continue;
        }
        for (const NoteValue note : {kQuarter, kDottedEighth, kEighthTriplet})
        {
            const auto fit = fitNoteToTime(note, 120.0, time->minValue, time->maxValue);
            ModuleChain chain;
            build(library, id, {{"time", static_cast<float>(fit->seconds)}, {"feedback", 0.0f}, {"mix", 0.5f}}, chain);
            const Stereo out = run(chain, input);

            // Atraso que melhor casa a saída com a entrada, fora do som direto.
            double best = 0.0;
            std::size_t at = 0;
            for (std::size_t lag = 2400; lag + 480 < input.size(); ++lag)
            {
                double match = 0.0;
                for (std::size_t i = 0; i < 480; ++i)
                    match += static_cast<double>(input[i]) * static_cast<double>(out.left[lag + i] + out.right[lag + i]);
                if (std::abs(match) > best)
                {
                    best = std::abs(match);
                    at = lag;
                }
            }
            const double errorMs = 1000.0 * (static_cast<double>(at) / kSampleRate - fit->seconds);
            check(best > 1e-3 && std::abs(errorMs) < 5.0,
                  id + " em " + noteId(note) + " (erro de " + std::to_string(errorMs) + " ms)");
        }
    }
}

// Entrada periódica: se o LFO dá uma volta por nota, a saída se repete
// inteira a cada nota, e NÃO a cada meia nota.
void testModulationTurnsOncePerNote()
{
    std::cout << "a modulacao da uma volta por nota\n";
    const GearLibrary library;
    constexpr double kBpm = 120.0;
    std::vector<float> input(static_cast<std::size_t>(3.0 * kSampleRate));
    for (std::size_t i = 0; i < input.size(); ++i)
        input[i] = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * 400.0 * static_cast<double>(i) / kSampleRate)
                                      + 0.1 * std::sin(2.0 * std::numbers::pi * 1200.0 * static_cast<double>(i) / kSampleRate));

    for (const std::string id : {"stomp.orange-swirl", "stomp.silver-siren", "stomp.ensemble-chorus", "stomp.blue-chorus",
                                 "rack.stereo-chorus", "rack.auto-pan", "stomp.ring-modulator"})
    {
        const GearModel* gear = library.find(id);
        const GearControl* rate = gear ? findControl(*gear, "rate") : nullptr;
        // Auto Pan e Ring Modulator não listam knobs na receita; nenhum dos
        // dois recusa 2 Hz.
        const double low = rate ? rate->minValue : 0.01, high = rate ? rate->maxValue : 20.0;
        const auto fit = fitNoteToRate(kQuarter, kBpm, low, high);
        // No Ring Modulator, o modo Resonator (2): o Ring tem um segundo
        // oscilador, cuja onda não fecha junto com a volta do LFO.
        std::vector<std::pair<std::string, float>> values{{"rate", static_cast<float>(fit->hertz)}, {"depth", 0.5f}};
        if (id == "stomp.ring-modulator") values.emplace_back("mode", 2.0f);
        ModuleChain chain;
        build(library, id, values, chain);
        const Stereo out = run(chain, input);

        const auto difference = [&](double seconds) {
            const auto lag = static_cast<std::size_t>(std::lround(seconds * kSampleRate));
            const std::size_t start = static_cast<std::size_t>(1.5 * kSampleRate);
            double changed = 0.0, total = 0.0;
            for (std::size_t i = start; i + lag < out.left.size(); ++i)
            {
                changed += std::pow(static_cast<double>(out.left[i + lag] - out.left[i]), 2.0);
                total += std::pow(static_cast<double>(out.left[i]), 2.0);
            }
            return std::sqrt(changed / total);
        };
        const double whole = difference(fit->seconds), half = difference(fit->seconds / 2.0);
        check(!fit->adjusted && whole < 0.02 && half > 0.1,
              id + " (muda " + std::to_string(whole) + " em uma volta, " + std::to_string(half) + " em meia)");
    }
}
}

int main()
{
    testDurations();
    testIds();
    testFit();
    testEchoesLandOnTheNote();
    testModulationTurnsOncePerNote();
    return reportResults();
}
