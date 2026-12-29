// Testes do BackingTrackPlayer — Fase 16.
//
// Grava arquivos de verdade num diretório temporário, pelo mesmo motivo de
// test_cabinet.cpp e test_wav_file.cpp: exercitar a leitura de arquivo
// real, não só a mistura em memória.
//
// A infra de verificação vive em test_helpers.h.

#include <cstdint>
#include <utility>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "BackingTrackPlayer.h"
#include "WavFile.h"
#include "test_helpers.h"

namespace
{
// PCM de 16 bits tem passo de 1/32768, cerca de 3e-5. A tolerância padrão
// de checkClose (1e-6) é apertada demais para uma ida e volta pelo disco —
// o erro esperado não é bug, é a resolução do formato (mesmo raciocínio de
// test_wav_file.cpp).
constexpr float kPcm16Tolerance = 1e-4f;

void checkCloseWav(float actual, float expected, const std::string& description)
{
    if (std::fabs(actual - expected) <= kPcm16Tolerance)
    {
        std::cout << "  ok      " << description << "\n";
    }
    else
    {
        std::cout << "  FALHOU  " << description
                  << "  (esperado " << expected << ", obtido " << actual << ")\n";
        ++failures;
    }
}

std::filesystem::path tempPath(const std::string& name)
{
    return std::filesystem::temp_directory_path() / ("ibifx_test_backing_" + name);
}

void removeIfExists(const std::filesystem::path& path)
{
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

std::filesystem::path writeMonoFile(const std::string& name, double sampleRate,
                                     const std::vector<float>& samples)
{
    const std::filesystem::path path = tempPath(name);

    WavFile file;
    file.sampleRate = sampleRate;
    file.channels = {samples};

    wav::write(path.string(), file);
    return path;
}
}

// ---------------------------------------------------------------------

// Sem nada carregado, process() não altera o buffer.
void testUnloadedPlayerIsSilent()
{
    std::cout << "sem arquivo carregado, fica em silencio\n";

    BackingTrackPlayer player;
    player.prepare(1000.0);

    std::vector<float> buffer = {0.3f, 0.3f, 0.3f};
    player.process(buffer, 0);

    checkClose(buffer[0], 0.3f, "amostra 0 intocada");
    checkClose(buffer[1], 0.3f, "amostra 1 intocada");
    checkClose(buffer[2], 0.3f, "amostra 2 intocada");
    check(!player.isLoaded(), "isLoaded() e falso");
}

// Carregar preenche isLoaded(), lengthSamples() e lengthSeconds()
// corretamente.
void testLoadReportsLength()
{
    std::cout << "carregar relata o tamanho certo\n";

    const auto path = writeMonoFile("length.wav", 1000.0, {1.0f, 2.0f, 3.0f, 4.0f, 5.0f});

    BackingTrackPlayer player;
    player.prepare(1000.0);
    player.load(path.string());

    check(player.isLoaded(), "isLoaded() e verdadeiro");
    check(player.lengthSamples() == 5, "5 amostras");
    checkClose(static_cast<float>(player.lengthSeconds()), 0.005f, "5 amostras a 1000 Hz sao 5 ms");

    removeIfExists(path);
}

// process() soma a amostra certa de cada posição — e SOMA, não substitui.
void testProcessAddsCorrectSamples()
{
    std::cout << "process soma a amostra certa, sem substituir\n";

    const auto path = writeMonoFile("samples.wav", 1000.0, {0.1f, 0.2f, 0.3f, 0.4f});

    BackingTrackPlayer player;
    player.prepare(1000.0);
    player.load(path.string());

    std::vector<float> buffer = {1.0f, 1.0f, 1.0f, 1.0f};
    player.process(buffer, 0);

    checkCloseWav(buffer[0], 1.1f, "1.0 + 0.1");
    checkCloseWav(buffer[1], 1.2f, "1.0 + 0.2");
    checkCloseWav(buffer[2], 1.3f, "1.0 + 0.3");
    checkCloseWav(buffer[3], 1.4f, "1.0 + 0.4");

    removeIfExists(path);
}

// Pedir um trecho que começa no meio do arquivo começa exatamente dali —
// mesma ideia de posição absoluta do Metronome.
void testProcessStartsAtGivenPosition()
{
    std::cout << "process comeca na posicao pedida, nao do zero\n";

    const auto path = writeMonoFile("offset.wav", 1000.0, {0.1f, 0.2f, 0.3f, 0.4f, 0.5f});

    BackingTrackPlayer player;
    player.prepare(1000.0);
    player.load(path.string());

    std::vector<float> buffer = {0.0f, 0.0f};
    player.process(buffer, 3);   // pede as amostras 3 e 4 do arquivo

    checkCloseWav(buffer[0], 0.4f, "amostra 3 do arquivo");
    checkCloseWav(buffer[1], 0.5f, "amostra 4 do arquivo");

    removeIfExists(path);
}

// Depois do fim do arquivo, sem loop nenhum, fica em silêncio — não
// trava, não repete a última amostra.
void testProcessPastEndIsSilent()
{
    std::cout << "depois do fim do arquivo, silencio\n";

    const auto path = writeMonoFile("short.wav", 1000.0, {0.5f, 0.5f});

    BackingTrackPlayer player;
    player.prepare(1000.0);
    player.load(path.string());

    std::vector<float> buffer = {0.2f, 0.2f, 0.2f, 0.2f};
    player.process(buffer, 0);   // arquivo tem só 2 amostras, buffer pede 4

    checkCloseWav(buffer[0], 0.7f, "amostra 0 do arquivo somada");
    checkCloseWav(buffer[1], 0.7f, "amostra 1 do arquivo somada");
    checkClose(buffer[2], 0.2f, "depois do fim: intocado (silencio)");
    checkClose(buffer[3], 0.2f, "depois do fim: intocado (silencio)");

    removeIfExists(path);
}

// Estéreo é reduzido à média dos canais, mesma convenção de IRLoader.
void testStereoFileIsAveragedToMono()
{
    std::cout << "arquivo estereo vira mono pela media\n";

    const std::filesystem::path path = tempPath("stereo.wav");

    WavFile file;
    file.sampleRate = 1000.0;
    file.channels = {{1.0f, 0.0f}, {0.0f, 1.0f}};
    wav::write(path.string(), file);

    BackingTrackPlayer player;
    player.prepare(1000.0);
    player.load(path.string());

    std::vector<float> buffer = {0.0f, 0.0f};
    player.process(buffer, 0);

    checkCloseWav(buffer[0], 0.5f, "(1.0 + 0.0) / 2");
    checkCloseWav(buffer[1], 0.5f, "(0.0 + 1.0) / 2");

    removeIfExists(path);
}

// Volume escala a amplitude.
void testVolumeScalesAmplitude()
{
    std::cout << "volume escala a amplitude\n";

    const auto path = writeMonoFile("volume.wav", 1000.0, {1.0f, 1.0f});

    BackingTrackPlayer player;
    player.prepare(1000.0);
    player.load(path.string());
    player.setVolume(0.25f);

    std::vector<float> buffer = {0.0f, 0.0f};
    player.process(buffer, 0);

    checkCloseWav(buffer[0], 0.25f, "volume 0.25 aplicado");
    checkClose(player.volume(), 0.25f, "getter reflete o setter");

    removeIfExists(path);
}

// Um WAV de 44,1 kHz precisa tocar com a mesma duração num motor de 48 kHz.
// A conversão também precisa ser refeita da fonte original se o dispositivo
// trocar de taxa depois que a faixa já foi carregada.
void testMismatchedSampleRateResamples()
{
    std::cout << "sample rate diferente e convertido sem mudar a duracao\n";

    const auto path = writeMonoFile("outrarate.wav", 44100.0,
                                     std::vector<float>(4410, 0.25f));

    BackingTrackPlayer player;
    player.prepare(48000.0);
    player.load(path.string());

    check(player.isLoaded(), "faixa carregada");
    check(player.lengthSamples() == 4800, "0,1 s virou 4800 amostras");
    checkClose(static_cast<float>(player.lengthSeconds()), 0.1f, "duracao preservada");

    std::vector<float> middle(1, 0.0f);
    player.process(middle, 2400);
    checkCloseWav(middle[0], 0.25f, "amplitude preservada no meio da faixa");

    player.prepare(44100.0);
    check(player.lengthSamples() == 4410, "mudanca de taxa usa a fonte original");
    checkClose(static_cast<float>(player.lengthSeconds()), 0.1f, "duracao continua igual");

    removeIfExists(path);
}

// Arquivo inexistente lança com a mensagem de wav::read, sem precisar de
// tratamento próprio.
void testMissingFileThrows()
{
    std::cout << "arquivo inexistente lanca\n";

    BackingTrackPlayer player;
    player.prepare(48000.0);

    bool lancou = false;
    try
    {
        player.load("/definitivamente/nao/existe/backing.wav");
    }
    catch (const std::runtime_error&)
    {
        lancou = true;
    }

    check(lancou, "arquivo inexistente lanca");
}

// Velocidade de estudo: a 0,5 a faixa dura o dobro e a nota continua a
// mesma (o número de cruzamentos por zero por segundo não muda).
void testSpeedKeepsPitch()
{
    std::cout << "velocidade muda a duracao sem mudar o tom\n";

    std::vector<float> tone(48000);
    for (std::size_t i = 0; i < tone.size(); ++i)
        tone[i] = 0.5f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 220.0 * static_cast<double>(i) / 48000.0));
    const auto path = writeMonoFile("velocidade.wav", 48000.0, tone);

    BackingTrackPlayer player;
    player.prepare(48000.0);
    player.load(path.string());
    player.setSpeed(0.5);
    check(player.lengthSamples() == 96000, "metade da velocidade dura o dobro");

    std::vector<float> middle(48000, 0.0f);
    player.process(middle, 24000);
    int crossings = 0;
    for (std::size_t i = 1; i < middle.size(); ++i)
        if ((middle[i - 1] < 0.0f) != (middle[i] < 0.0f)) ++crossings;
    check(crossings > 430 && crossings < 450, "220 Hz continua 220 Hz (" + std::to_string(crossings) + " cruzamentos)");
    float peak = 0.0f;
    for (float x : middle) peak = std::max(peak, std::abs(x));
    check(peak > 0.4f && peak < 0.6f, "nivel preservado");

    player.setSpeed(1.0);
    check(player.lengthSamples() == 48000, "voltar a 1,0 devolve a faixa original");
    player.setSpeed(3.0);
    checkClose(static_cast<float>(player.speed()), 1.25f, "velocidade limitada a 1,25");

    removeIfExists(path);
}

// Mais devagar, os dois lados usam os mesmos recortes: um lado que é metade do
// outro continua sendo metade, amostra por amostra.
void testSpeedKeepsTheStereoImage()
{
    std::cout << "velocidade preserva o estereo\n";
    BackingTrackPlayer::Source source{std::vector<float>(48000), std::vector<float>(48000), 44100.0};
    std::uint32_t noise = 1;
    for (std::size_t i = 0; i < source.samples.size(); ++i)
    {
        noise = noise * 1664525u + 1013904223u;
        source.samples[i] = 0.3f * (static_cast<float>(noise >> 8) / 8388608.0f - 1.0f);
        source.difference[i] = -0.5f * source.samples[i];
    }
    BackingTrackPlayer player;
    player.prepare(48000.0);
    player.adopt(player.prepareTrack(std::move(source)));
    const auto slow = player.renderAtSpeed(0.7);
    float worst = slow.difference.size() == slow.samples.size() ? 0.0f : 1.0f;
    for (std::size_t i = 0; i < std::min(slow.samples.size(), slow.difference.size()); ++i)
        worst = std::max(worst, std::abs(slow.difference[i] + 0.5f * slow.samples[i]));
    check(slow.samples.size() > 70000 && worst < 1e-5f, "a 70 %, a relacao entre os lados nao muda");
}

int main()
{
    std::cout << "\n=== testes do BackingTrackPlayer ===\n\n";

    testUnloadedPlayerIsSilent();
    testLoadReportsLength();
    testProcessAddsCorrectSamples();
    testProcessStartsAtGivenPosition();
    testProcessPastEndIsSilent();
    testStereoFileIsAveragedToMono();
    testVolumeScalesAmplitude();
    testMismatchedSampleRateResamples();
    testMissingFileThrows();
    testSpeedKeepsPitch();
    testSpeedKeepsTheStereoImage();

    return reportResults();
}
