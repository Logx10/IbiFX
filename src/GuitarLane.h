#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "RealtimeSlot.h"

// GuitarLane — a pista da guitarra ao lado da música: grava a guitarra SECA
// junto com a posição da faixa e a toca de volta no lugar da entrada.
//
// POR QUE SECA, E ANTES DA CADEIA
// O mesmo motivo do DiLooper e do ReampRecorder: a tomada passa pelos pedais e
// pelo amp de agora, então dá para trocar o timbre depois de gravar. A
// diferença para o DiLooper é a posição: aqui a tomada tem lugar na música.
//
// POSIÇÕES
// Tudo é contado em amostras da faixa como ela está tocando. A posição pode
// ser negativa: a contagem antes do começo da música também é gravada, e com
// ela a nota que a pessoa adianta um pouco.
//
// A CADEIA ATRASA, E A TOMADA SAI ANTES
// Os módulos com latência declarada soltam o som algumas amostras depois.
// process() lê a tomada adiantada nesse tanto, para ela sair junto da música.
//
// NADA É CORTADO DE VERDADE
// O começo e o fim de um Clip só dizem o que toca; as amostras ficam inteiras.
// Nas bordas há um fade curto para não estalar. Dois pedaços encostados se
// cruzam em vez de sumir e voltar: cortar no meio de uma nota, sem mexer em mais
// nada, não muda o som.
class GuitarLane
{
public:
    struct Clip
    {
        std::shared_ptr<const std::vector<float>> samples;
        std::int64_t origin = 0;          // posição de samples[0]
        std::int64_t start = 0, end = 0;  // trecho que toca
    };
    struct Recording
    {
        std::vector<float> samples;
        std::int64_t start = 0;  // posição de samples[0]
    };
    // O bloco no relógio da música.
    struct Block
    {
        std::int64_t position = 0;  // do primeiro frame
        std::int64_t entry = 0;     // onde a música entra (igual a position fora da contagem)
        bool rolling = false;       // tocando ou contando
        std::int64_t loopStart = 0, loopEnd = 0;  // iguais = sem repetição
        std::size_t chainLatency = 0;
    };

    // Só com o áudio parado.
    void prepare(double sampleRate);

    // --- controle ----------------------------------------------------------
    // Os pedaços que tocam no lugar da guitarra, em ordem e sem se sobrepor;
    // vazio volta à guitarra ao vivo.
    void play(std::vector<Clip> clips);
    // Quanto adiantar a tomada, em amostras (negativo atrasa).
    void setAdvance(std::int64_t samples);

    // Começa no primeiro bloco em que o transporte andar. Aloca `capacity`.
    void startRecording(std::size_t capacity);
    // O que foi gravado; vazio se nada foi.
    Recording stopRecording();
    bool isRecording() const;
    // Verdadeiro quando não cabe mais nada: hora de chamar stopRecording().
    bool isFull() const;
    std::size_t recordedSamples() const;

    // --- thread de áudio ---------------------------------------------------
    void process(float* mono, std::size_t frames, const Block& block);

private:
    struct Capture
    {
        std::vector<float> samples;
        std::atomic<std::size_t> count{0};
        std::int64_t start = 0;  // escrito pelo áudio antes do primeiro count
    };

    // Um pedaço e se ele encosta no anterior e no seguinte.
    struct Placed
    {
        Clip clip;
        bool joinsBefore = false, joinsAfter = false;
    };
    float sampleAt(const std::vector<Placed>& clips, std::int64_t position) const;
    float sampleOf(const Placed& placed, std::int64_t position) const;

    std::int64_t m_fade = 240;
    float m_mixStep = 1.0f / 144.0f;
    std::atomic<std::int64_t> m_advance{0};

    RealtimeSlot<const std::vector<Placed>> m_clips;
    RealtimeSlot<Capture> m_capture;

    // Só o áudio: quanto da tomada está no lugar da guitarra, e onde ela lê.
    float m_mix = 0.0f;
    std::int64_t m_read = 0;
};
