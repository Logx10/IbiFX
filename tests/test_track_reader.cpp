// Testes do TrackReader — MP3, FLAC e WAV viram a mesma faixa mono.
//
// tests/data/tom.mp3 e tom.flac: 1 s de 440 Hz a 44,1 kHz, estéreo, com o
// lado direito na metade do volume. Gerados com o ffmpeg.
//
// A infra de verificação vive em test_helpers.h.

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "TrackReader.h"
#include "WavFile.h"
#include "test_helpers.h"

namespace
{
namespace fs = std::filesystem;

const fs::path kData = IBIFX_TEST_DATA;

struct Tone
{
    double peak = 0.0, hertz = 0.0;
};

// Pico e frequência (pelas subidas por zero) do meio do arquivo.
Tone measure(const std::vector<float>& samples, double sampleRate)
{
    const std::size_t from = samples.size() / 4, to = 3 * samples.size() / 4;
    double peak = 0.0;
    std::size_t first = 0, last = 0;
    int cycles = -1;
    for (std::size_t i = from; i < to; ++i)
    {
        peak = std::max(peak, std::fabs(static_cast<double>(samples[i])));
        if (samples[i - 1] < 0.0f && samples[i] >= 0.0f)
        {
            if (cycles < 0) first = i;
            last = i;
            ++cycles;
        }
    }
    return {peak, cycles > 0 ? cycles * sampleRate / static_cast<double>(last - first) : 0.0};
}

bool throws(const fs::path& path)
{
    try
    {
        trackreader::read(path);
    }
    catch (const std::runtime_error&)
    {
        return true;
    }
    return false;
}

void testDecodes()
{
    std::cout << "mp3 e flac\n";
    const auto flac = trackreader::read(kData / "tom.flac"), mp3 = trackreader::read(kData / "tom.mp3");
    check(flac.sampleRate == 44100.0 && flac.samples.size() == 44100, "flac: 1 s a 44,1 kHz");
    // O MP3 completa o ultimo quadro com silencio.
    check(mp3.sampleRate == 44100.0 && mp3.samples.size() >= 44100 && mp3.samples.size() < 44100 + 4 * 1152, "mp3: 1 s e o resto do quadro");

    const auto side = [](const BackingTrackPlayer::Source& source) { return measure(source.difference, source.sampleRate).peak; };
    check(flac.difference.size() == flac.samples.size() && mp3.difference.size() == mp3.samples.size(), "os dois lados vieram");

    const Tone a = measure(flac.samples, flac.sampleRate), b = measure(mp3.samples, mp3.sampleRate);
    check(std::fabs(a.hertz - 440.0) < 0.5 && std::fabs(b.hertz - 440.0) < 0.5, "440 Hz nos dois");
    check(a.peak > 0.1 && std::fabs(b.peak / a.peak - 1.0) < 0.05, "mesmo volume nos dois");

    // Direita na metade da esquerda: centro 0,75 e diferenca -0,5.
    check(std::fabs(side(flac) / a.peak - 0.5 / 0.75) < 0.01 && std::fabs(side(mp3) / b.peak - 0.5 / 0.75) < 0.05, "diferenca entre os lados");

    // O mesmo audio em .wav tem de dar a mesma media dos canais.
    const fs::path wavPath = fs::temp_directory_path() / "ibifx_test_track_reader.WAV";
    WavFile file;
    file.sampleRate = 44100.0;
    file.channels.assign(2, std::vector<float>(44100));
    for (std::size_t i = 0; i < 44100; ++i)
    {
        file.channels[0][i] = flac.samples[i] / 0.75f;
        file.channels[1][i] = 0.5f * file.channels[0][i];
    }
    wav::write(wavPath.string(), file);
    const auto wave = trackreader::read(wavPath);
    float worst = 0.0f;
    for (std::size_t i = 0; i < wave.samples.size(); ++i) worst = std::max(worst, std::fabs(wave.samples[i] - flac.samples[i]));
    check(wave.samples.size() == 44100 && worst < 1e-4f, "wav (extensao em maiusculas) igual ao flac");
    float worstSide = wave.difference.size() == flac.difference.size() ? 0.0f : 1.0f;
    for (std::size_t i = 0; i < std::min(wave.difference.size(), flac.difference.size()); ++i)
        worstSide = std::max(worstSide, std::fabs(wave.difference[i] - flac.difference[i]));
    check(worstSide < 2e-4f, "e com a mesma diferenca");
    file.channels[1] = file.channels[0];
    wav::write(wavPath.string(), file);
    check(trackreader::read(wavPath).difference.empty(), "dois lados iguais contam como mono");
    fs::remove(wavPath);
}

void testRejects()
{
    std::cout << "arquivos recusados\n";
    check(trackreader::isSupported("a.MP3") && trackreader::isSupported("b.flac") && !trackreader::isSupported("c.m4a")
              && !trackreader::isSupported("mp3"),
          "extensoes");
    check(throws(kData / "nao-existe.mp3"), "arquivo que nao existe");
    check(throws("musica.ogg"), "formato fora da lista");

    const fs::path fake = fs::temp_directory_path() / "ibifx_test_falso.mp3";
    std::ofstream(fake, std::ios::binary) << std::string(5000, 'x');
    check(throws(fake), "texto com nome de mp3");
    std::ofstream(fake, std::ios::binary | std::ios::trunc).flush();
    check(throws(fake), "arquivo vazio");
    fs::remove(fake);
}
}

int main()
{
    testDecodes();
    testRejects();
    return reportResults();
}
