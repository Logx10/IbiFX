#pragma once

#include <filesystem>

#include "BackingTrackPlayer.h"

// Lê uma faixa de prática: .wav, .mp3 ou .flac.
//
// O .wav passa pelo leitor do projeto (WavFile.h). MP3 e FLAC usam os
// decodificadores que já vêm no miniaudio (dr_mp3 e dr_flac); por isso este
// arquivo fica na camada de plataforma, e o núcleo continua sem conhecer a
// biblioteca.
//
// Roda fora da thread de áudio: decodificar uma música leva bem menos de um
// segundo, mas aloca e lê disco. Lança std::runtime_error se o formato não for
// aceito, se o arquivo estiver corrompido ou vazio, ou se passar do limite de
// duração.
namespace trackreader
{
// Um MP3 pequeno pode virar muita memória: o limite vale para MP3 e FLAC.
inline constexpr double kMaxSeconds = 30.0 * 60.0;

bool isSupported(const std::filesystem::path& path);

BackingTrackPlayer::Source read(const std::filesystem::path& path);
}
