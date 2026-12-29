#pragma once

#include "LiveEngine.h"
#include "RigBindings.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <set>
#include <thread>
#include <vector>

// A guitarra gravada por cima da música: as tomadas, a montagem e a exportação.
// O áudio em si é da GuitarLane; aqui é tudo thread de controle.
//
// TOMADA E MONTAGEM
// Tomada é o que foi gravado. Montagem é o que toca: uma fila de pedaços, cada
// um de uma tomada. Cortar, apagar e trocar mexem só na montagem, e tudo pode
// ser desfeito.
//
// NO DISCO
// Cada gravação vira um .wav com a guitarra seca, que nunca é alterado, e um
// .json ao lado com as tomadas tiradas dele. A montagem fica num .json por
// música. Abrir a mesma música de novo traz tudo de volta. Descartar uma tomada
// tira só a anotação: o .wav fica.
class GuitarTrack
{
public:
    using Json = RigBindings::Json;

    // Duração somada das gravações que ficam na memória.
    static constexpr double kMaxSeconds = 30.0 * 60.0;

    GuitarTrack(LiveEngine& live, std::filesystem::path folder);
    ~GuitarTrack();
    GuitarTrack(const GuitarTrack&) = delete;
    GuitarTrack& operator=(const GuitarTrack&) = delete;

    // songSeconds: na velocidade normal. Só com o áudio parado e nada gravando.
    void openSong(const std::string& name, double songSeconds);
    // Depois de mudar a velocidade ou reabrir o dispositivo, que pode trazer
    // outra taxa: republica a tomada escolhida.
    void refresh();

    // countInBeats: contagem, se a música estiver parada. base: caminho sem
    // extensão dos arquivos desta gravação.
    void record(int countInBeats, const std::filesystem::path& base);
    // Fecha a gravação, para a música e escolhe a tomada nova.
    void finish();
    bool isRecording() const;

    // Comandos da tela: place, split, trim, trimHere, erase, remove, undo, redo,
    // listen, offset, cancelExport.
    void command(const std::string& name, const Json& request);
    Json wave(int id) const;
    // Também fecha a gravação que encheu.
    Json state();

    // Refaz a guitarra (e a música, se music) por uma cópia do rig, fora do
    // tempo real, sem parar o som. base: como em record().
    void startExport(const Json& rig, bool music, const std::filesystem::path& base);

private:
    // Em amostras da música, na velocidade em que foi gravada.
    struct Take
    {
        int id = 0;  // o número que a pessoa vê; não se repete na música
        std::int64_t origin = 0;         // posição da primeira amostra da gravação
        std::int64_t from = 0, to = 0;   // até onde o corte pode abrir
        std::int64_t start = 0, end = 0; // o que entra na montagem
    };
    struct Piece
    {
        int id = 0, take = 0;
        std::int64_t start = 0, end = 0;
        bool operator==(const Piece&) const = default;
    };
    // Tudo o que desfazer traz de volta. Uma montagem só tem pedaços de uma
    // velocidade: a 70% e a 100% a música tem tamanhos diferentes.
    struct Montage
    {
        double speed = 1.0;
        std::vector<Piece> pieces;  // em ordem, sem se sobrepor
        std::set<int> removed;      // tomadas descartadas
        bool operator==(const Montage&) const = default;
    };
    struct Recording
    {
        std::shared_ptr<const std::vector<float>> samples;
        double speed = 1.0;
        std::filesystem::path file;  // .wav
        std::vector<Take> takes;
    };
    struct Export
    {
        std::thread thread;
        std::atomic<double> progress{0.0};
        std::atomic<bool> cancel{false}, done{false};
        std::string file, error;  // lidos só depois de done
    };

    std::pair<const Recording*, const Take*> find(int id) const;
    // Aplica uma mudança na montagem: guarda a anterior, toca e grava em disco.
    template <class Change>
    void edit(const Change& change);
    // Põe [start, end) da tomada na montagem, no lugar do que houver ali.
    void place(Montage& montage, const Recording& recording, const Take& take, std::int64_t start, std::int64_t end);
    std::vector<GuitarLane::Clip> clips() const;
    std::int64_t position() const;
    std::filesystem::path montagePath() const;
    void saveMontage() const;
    void loadMontage();
    void addTakes(Recording& recording, std::int64_t start);
    void save(const Recording& recording) const;
    void load(const std::filesystem::path& file);
    void publish();
    double usedSeconds() const;
    std::int64_t samples(double seconds) const;
    double seconds(std::int64_t samples) const;

    LiveEngine& m_live;
    std::filesystem::path m_folder;
    double m_rate = 48000.0;
    std::string m_song;
    double m_songSeconds = 0.0;
    std::vector<Recording> m_recordings;
    int m_nextId = 1, m_nextPiece = 1;
    Montage m_montage;
    std::vector<Montage> m_undo, m_redo;
    bool m_listen = true;
    double m_offsetMs = 0.0;

    // A gravação em curso.
    std::filesystem::path m_base;
    std::int64_t m_loopStart = 0, m_loopEnd = 0, m_roundTrip = 0, m_entry = 0;
    std::int64_t m_countIn = 0;  // amostras de contagem antes de a música entrar

    std::unique_ptr<Export> m_export;
};
