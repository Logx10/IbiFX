#pragma once

#include <optional>
#include <string>
#include <string_view>

// NoteValue — figuras musicais (semínima, colcheia pontuada, tercina...) e
// quanto cada uma dura num certo BPM.
//
// PARA QUE SERVE
// Um eco "no tempo da música" é só um eco cujo Time vale a duração de uma
// nota. Um chorus no tempo é um Rate em que uma volta do LFO dura uma nota.
// Este arquivo faz essa conta, e mais nada: os pedais não sabem o que é BPM,
// recebem segundos ou Hz como sempre receberam.
//
// A CONTA
// A batida é a semínima (1/4), como no MasterTransport e no Metronome:
//
//     segundos = batidas da nota × 60 / BPM
//
// O ponto multiplica por 3/2; a tercina, por 2/3 (três no lugar de duas).
// A 120 BPM: 1/4 = 500 ms, 1/8 pontuada = 375 ms, 1/8 = 250 ms, tercina de
// 1/8 = 167 ms.
enum class NoteFeel
{
    Straight,
    Dotted,
    Triplet
};

// division é o expoente: a figura vale 2^division semibreves. 0 = semibreve
// (1/1), -2 = semínima (1/4), -3 = colcheia (1/8); 1 e 2 são dois e quatro
// compassos de 4/4, úteis para modulação lenta.
struct NoteValue
{
    int division = -2;
    NoteFeel feel = NoteFeel::Straight;

    bool operator==(const NoteValue&) const = default;
};

inline constexpr int kLongestNoteDivision = 2;    // 4/1
inline constexpr int kShortestNoteDivision = -5;  // 1/32

// Duração em batidas (semínimas).
double noteBeats(NoteValue note);

// Duração em segundos, e quantas vezes por segundo a nota cabe (Hz). BPM
// inválido (zero, negativo, infinito, NaN) devolve 0 nas duas.
double noteSeconds(NoteValue note, double bpm);
double noteHertz(NoteValue note, double bpm);

// Texto estável, para guardar em preset: "1/4", "1/8d" (pontuada), "1/8t"
// (tercina), "2/1" (dois compassos). parseNote devolve nullopt para qualquer
// outra coisa.
std::string noteId(NoteValue note);
std::optional<NoteValue> parseNote(std::string_view id);

// A nota pedida, ou a mais próxima que cabe no botão do pedal.
struct NoteFit
{
    NoteValue note;       // a nota que será usada
    double seconds = 0.0;
    double hertz = 0.0;
    bool adjusted = false;  // true: não era a nota pedida, a tela avisa
};

// Ajusta a nota ao alcance do pedal dobrando ou cortando pela metade, porque
// metade e dobro continuam caindo na batida e mantêm o ponto ou a tercina.
// No Analog Echo (até 600 ms), a semínima a 80 BPM (750 ms) vira colcheia
// (375 ms). nullopt se o BPM ou a faixa forem inválidos, ou se nenhuma figura
// da tabela couber.
//
// fitNoteToTime recebe a faixa de um botão em segundos (Time); fitNoteToRate,
// a de um botão em Hz (Rate).
std::optional<NoteFit> fitNoteToTime(NoteValue note, double bpm, double minSeconds, double maxSeconds);
std::optional<NoteFit> fitNoteToRate(NoteValue note, double bpm, double minHertz, double maxHertz);
