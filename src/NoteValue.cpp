#include "NoteValue.h"

#include <cmath>

namespace
{
bool isValid(NoteValue note)
{
    return note.division >= kShortestNoteDivision && note.division <= kLongestNoteDivision;
}

bool isPositive(double value)
{
    return std::isfinite(value) && value > 0.0;
}

// Os limites dos botões são float: 0.6f é um pouco maior que 0.6 e 0.1f
// também. Sem folga, uma nota exatamente no limite poderia ser recusada.
constexpr double kRangeTolerance = 1e-6;
}

double noteBeats(NoteValue note)
{
    const double straight = 4.0 * std::ldexp(1.0, note.division);
    switch (note.feel)
    {
        case NoteFeel::Dotted: return straight * 1.5;
        case NoteFeel::Triplet: return straight * 2.0 / 3.0;
        case NoteFeel::Straight: break;
    }
    return straight;
}

double noteSeconds(NoteValue note, double bpm)
{
    return isPositive(bpm) ? noteBeats(note) * 60.0 / bpm : 0.0;
}

double noteHertz(NoteValue note, double bpm)
{
    return isPositive(bpm) ? bpm / (60.0 * noteBeats(note)) : 0.0;
}

std::string noteId(NoteValue note)
{
    const int size = 1 << std::abs(note.division);
    std::string id = note.division > 0 ? std::to_string(size) + "/1" : "1/" + std::to_string(size);
    if (note.feel == NoteFeel::Dotted) id += 'd';
    if (note.feel == NoteFeel::Triplet) id += 't';
    return id;
}

std::optional<NoteValue> parseNote(std::string_view id)
{
    // A tabela é pequena: comparar com todos os nomes possíveis garante que
    // só entra exatamente o que noteId() escreve.
    for (int division = kShortestNoteDivision; division <= kLongestNoteDivision; ++division)
        for (const NoteFeel feel : {NoteFeel::Straight, NoteFeel::Dotted, NoteFeel::Triplet})
            if (noteId({division, feel}) == id) return NoteValue{division, feel};
    return std::nullopt;
}

std::optional<NoteFit> fitNoteToTime(NoteValue note, double bpm, double minSeconds, double maxSeconds)
{
    if (!isValid(note) || !isPositive(bpm) || !std::isfinite(minSeconds) || !isPositive(maxSeconds)
        || minSeconds > maxSeconds)
        return std::nullopt;

    const double low = minSeconds * (1.0 - kRangeTolerance), high = maxSeconds * (1.0 + kRangeTolerance);
    NoteValue used = note;
    while (noteSeconds(used, bpm) > high && used.division > kShortestNoteDivision) --used.division;
    while (noteSeconds(used, bpm) < low && used.division < kLongestNoteDivision) ++used.division;

    const double seconds = noteSeconds(used, bpm);
    if (seconds < low || seconds > high) return std::nullopt;
    return NoteFit{used, seconds, 1.0 / seconds, used != note};
}

std::optional<NoteFit> fitNoteToRate(NoteValue note, double bpm, double minHertz, double maxHertz)
{
    if (!isPositive(minHertz) || !isPositive(maxHertz)) return std::nullopt;
    return fitNoteToTime(note, bpm, 1.0 / maxHertz, 1.0 / minHertz);
}
