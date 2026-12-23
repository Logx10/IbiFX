// Testes do Cabinet com dois microfones e da análise da mistura.
//
// As IRs são gravadas em arquivos temporários, como em test_cabinet.cpp,
// para exercitar a carga de verdade. Cada IR é um ruído determinístico com
// decaimento: tem energia em toda a faixa, como a de um gabinete.

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <string>
#include <vector>

#include "Cabinet.h"
#include "IRLoader.h"
#include "MicBlend.h"
#include "ModuleChain.h"
#include "Preset.h"
#include "Serialization.h"
#include "WavFile.h"
#include "test_helpers.h"

namespace
{
constexpr double kRate = 48000.0;

std::filesystem::path tempPath(const std::string& name)
{
    return std::filesystem::temp_directory_path() / ("ibifx_test_dual_mic_" + name);
}

std::vector<float> noiseIr(unsigned seed, std::size_t length = 2048)
{
    std::vector<float> taps(length);
    unsigned state = seed;
    for (std::size_t i = 0; i < length; ++i)
    {
        state = state * 1664525u + 1013904223u;
        const float noise = static_cast<float>(state >> 8) / static_cast<float>(1u << 24) * 2.0f - 1.0f;
        taps[i] = noise * std::exp(-static_cast<float>(i) / 300.0f);
    }
    return taps;
}

std::vector<float> shifted(const std::vector<float>& taps, std::size_t samples)
{
    std::vector<float> result(taps.size() + samples, 0.0f);
    std::copy(taps.begin(), taps.end(), result.begin() + static_cast<std::ptrdiff_t>(samples));
    return result;
}

std::string writeIr(const std::string& name, const std::vector<float>& taps)
{
    const auto path = tempPath(name);
    WavFile file;
    file.sampleRate = kRate;
    file.channels = {taps};
    wav::write(path.string(), file);
    return path.string();
}

std::vector<float> normalized(std::vector<float> taps)
{
    normalizeImpulseResponseLevel(taps, kRate);
    return taps;
}

std::vector<float> impulseThrough(Cabinet& cabinet, std::size_t length)
{
    std::vector<float> buffer(length, 0.0f);
    buffer[0] = 1.0f;
    cabinet.process(buffer);
    return buffer;
}

float maxError(const std::vector<float>& actual, const std::vector<float>& expected)
{
    float worst = 0.0f;
    for (std::size_t i = 0; i < actual.size(); ++i)
        worst = std::max(worst, std::fabs(actual[i] - (i < expected.size() ? expected[i] : 0.0f)));
    return worst;
}

void set(Cabinet& cabinet, const std::string& id, float value)
{
    cabinet.findParameter(id)->setValue(value);
}

// Prepara e zera as rampas com os valores atuais.
void ready(Cabinet& cabinet)
{
    cabinet.prepare(kRate, 512);
    cabinet.reset();
}
}

void testBlendPicksEachMicrophone()
{
    std::cout << "blend 0 e so o mic A, 1 e so o mic B\n";

    const auto a = noiseIr(1), b = noiseIr(2);
    const auto pathA = writeIr("a.wav", a), pathB = writeIr("b.wav", b);

    for (const float blend : {0.0f, 1.0f})
    {
        Cabinet cabinet;
        cabinet.loadImpulseResponseFile(pathA);
        cabinet.loadSecondImpulseResponseFile(pathB);
        set(cabinet, "blend", blend);
        ready(cabinet);
        const auto expected = normalized(blend == 0.0f ? a : b);
        check(maxError(impulseThrough(cabinet, 2048), expected) < 1e-4f,
              blend == 0.0f ? "so o mic A" : "so o mic B");
    }

    Cabinet half;
    half.loadImpulseResponseFile(pathA);
    half.loadSecondImpulseResponseFile(pathB);
    ready(half);
    const auto na = normalized(a), nb = normalized(b);
    std::vector<float> expected(na.size());
    for (std::size_t i = 0; i < na.size(); ++i) expected[i] = 0.5f * na[i] + 0.5f * nb[i];
    check(maxError(impulseThrough(half, 2048), expected) < 1e-4f, "blend 0,5 e a media dos dois");
}

void testWithoutSecondMicNothingChanges()
{
    std::cout << "sem mic B, os controles novos nao mudam nada\n";

    const auto a = noiseIr(3);
    const auto path = writeIr("so-a.wav", a);
    Cabinet cabinet;
    cabinet.loadImpulseResponseFile(path);
    set(cabinet, "blend", 1.0f);
    set(cabinet, "offset", 0.7f);
    set(cabinet, "invert", 1.0f);
    ready(cabinet);
    check(!cabinet.hasSecondMicrophone(), "um microfone");
    check(!cabinet.micBlendReport(), "sem relatorio");
    check(maxError(impulseThrough(cabinet, 2048), normalized(a)) < 1e-4f, "saida = mic A");
}

void testInvertedTwinCancels()
{
    std::cout << "o mesmo microfone invertido cancela, e a analise percebe\n";

    const auto a = noiseIr(4);
    const auto pathA = writeIr("gemeo-a.wav", a), pathB = writeIr("gemeo-b.wav", a);
    Cabinet cabinet;
    cabinet.loadImpulseResponseFile(pathA);
    cabinet.loadSecondImpulseResponseFile(pathB);
    set(cabinet, "invert", 1.0f);
    ready(cabinet);
    check(maxError(impulseThrough(cabinet, 2048), {}) < 1e-5f, "silencio");

    const auto report = cabinet.micBlendReport();
    check(report.has_value(), "relatorio com dois microfones");
    check(report->correlation < -0.99f, "correlacao -1 (" + std::to_string(report->correlation) + ")");
    check(report->worstLossDb < -40.0f, "perda enorme (" + std::to_string(report->worstLossDb) + " dB)");
    // A sugestão é o ajuste a usar, não a mudança: as IRs são iguais, então
    // basta desfazer a inversão.
    check(!report->suggestedInvert && std::fabs(report->suggestedOffsetMs) < 1e-6f, "sugere desfazer a inversao");
    check(report->suggestedCorrelation > 0.99f, "e ai soma em fase");
}

void testDistanceIsFoundAndAligned()
{
    std::cout << "mic B mais longe: a analise acha o atraso e o alinhamento soma em fase\n";

    // B é A chegando 10 amostras depois: 0,208 ms, ~7 cm mais longe.
    const auto a = noiseIr(5);
    const auto b = shifted(a, 10);
    const auto pathA = writeIr("perto.wav", a), pathB = writeIr("longe.wav", b);
    Cabinet cabinet;
    cabinet.loadImpulseResponseFile(pathA);
    cabinet.loadSecondImpulseResponseFile(pathB);
    ready(cabinet);

    const auto before = cabinet.micBlendReport();
    check(before->worstLossDb < -10.0f, "sem alinhar ha cancelamento (" + std::to_string(before->worstLossDb) + " dB)");
    // Um atraso de 0,208 ms faz o primeiro vale em 1/(2·0,208 ms) = 2,4 kHz.
    check(before->worstLossHz > 1900.0f && before->worstLossHz < 3200.0f,
          "pior banda perto de 2,4 kHz (" + std::to_string(before->worstLossHz) + " Hz)");
    const float expectedMs = static_cast<float>(-10.0 / kRate * 1000.0);
    check(std::fabs(before->suggestedOffsetMs - expectedMs) <= 0.0051f,
          "sugere atrasar A em 0,21 ms (" + std::to_string(before->suggestedOffsetMs) + ")");
    check(!before->suggestedInvert, "sem inverter");

    // Aplicado o atraso exato, a saída é A atrasado: os dois coincidem.
    set(cabinet, "offset", expectedMs);
    ready(cabinet);
    check(maxError(impulseThrough(cabinet, 2100), normalized(b)) < 2e-4f, "saida = A atrasado 10 amostras");
    const auto after = cabinet.micBlendReport();
    check(after->worstLossDb > -0.1f, "alinhado, sem perda (" + std::to_string(after->worstLossDb) + " dB)");
    check(after->correlation > 0.99f, "correlacao 1");
}

void testCombDipIsReportedWhereItHappens()
{
    std::cout << "o pente cai na banda certa\n";

    // Dois microfones iguais, um 0,5 ms atrás: primeiro vale em 1 kHz.
    const auto a = noiseIr(6);
    const auto path = writeIr("pente.wav", a);
    Cabinet cabinet;
    cabinet.loadImpulseResponseFile(path);
    cabinet.loadSecondImpulseResponseFile(path);
    set(cabinet, "offset", 0.5f);
    ready(cabinet);
    const auto report = cabinet.micBlendReport();
    check(report->worstLossHz > 790.0f && report->worstLossHz < 1300.0f,
          "pior banda perto de 1 kHz (" + std::to_string(report->worstLossHz) + " Hz)");
    check(report->worstLossDb < -6.0f, "perda funda (" + std::to_string(report->worstLossDb) + " dB)");
    check(std::fabs(report->suggestedOffsetMs) < 1e-6f && !report->suggestedInvert, "sugere voltar a zero");
}

void testControlsRampWithoutClicks()
{
    std::cout << "girar os controles nao estala\n";

    const auto a = noiseIr(7), b = noiseIr(8);
    const auto pathA = writeIr("rampa-a.wav", a), pathB = writeIr("rampa-b.wav", b);
    Cabinet cabinet;
    cabinet.loadImpulseResponseFile(pathA);
    cabinet.loadSecondImpulseResponseFile(pathB);
    ready(cabinet);

    // Seno de 200 Hz; muda os três controles de uma vez no meio.
    std::vector<float> signal(48000);
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal[i] = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 200.0 * i / kRate));
    std::vector<float> output;
    float steady = 0.0f;
    for (std::size_t at = 0; at < signal.size(); at += 256)
    {
        if (at == 24064)
        {
            set(cabinet, "blend", 0.9f);
            set(cabinet, "offset", -0.8f);
            set(cabinet, "invert", 1.0f);
        }
        std::vector<float> block(signal.begin() + static_cast<std::ptrdiff_t>(at),
                                 signal.begin() + static_cast<std::ptrdiff_t>(std::min(at + 256, signal.size())));
        cabinet.process(block);
        output.insert(output.end(), block.begin(), block.end());
    }
    // O volume muda com a troca; o passo entre amostras na rampa não pode
    // passar do maior dos dois regimes, antes e depois.
    for (std::size_t i = 12000; i < 24064; ++i) steady = std::max(steady, std::fabs(output[i] - output[i - 1]));
    for (std::size_t i = 30000; i < 47000; ++i) steady = std::max(steady, std::fabs(output[i] - output[i - 1]));
    float change = 0.0f;
    for (std::size_t i = 24064; i < 26000; ++i) change = std::max(change, std::fabs(output[i] - output[i - 1]));
    check(change < 1.2f * steady, "o maior passo na troca fica dentro do normal (" + std::to_string(change)
                                      + " contra " + std::to_string(steady) + ")");
}

void testPresetKeepsTheSecondMicrophone()
{
    std::cout << "preset guarda o mic B, a copia leva e a ausencia e tolerada\n";

    const auto pathA = writeIr("preset-a.wav", noiseIr(9)), pathB = writeIr("preset-b.wav", noiseIr(10));
    ModuleChain chain;
    auto cabinet = std::make_unique<Cabinet>();
    cabinet->loadImpulseResponseFile(pathA);
    cabinet->loadSecondImpulseResponseFile(pathB);
    cabinet->findParameter("blend")->setValue(0.3f);
    cabinet->findParameter("offset")->setValue(-0.25f);
    chain.add(std::move(cabinet));

    const auto text = preset::serialize(preset::capture("Dois mics", chain));
    check(text.find("\nir2 " + pathB + "\n") != std::string::npos, "linha ir2 no arquivo");
    const auto loaded = preset::deserialize(text);
    check(loaded.modules[0].secondIrPath == pathB, "ir2 lido");

    ModuleChain restored;
    preset::apply(loaded, restored);
    const auto& back = static_cast<const Cabinet&>(restored.moduleAt(0));
    check(back.hasSecondMicrophone() && back.secondIrPath() == pathB, "mic B carregado");
    checkClose(back.findParameter("blend")->value(), 0.3f, "blend volta");
    checkClose(back.findParameter("offset")->value(), -0.25f, "offset volta");

    const auto copy = preset::cloneModule(back);
    check(static_cast<const Cabinet&>(*copy).secondIrPath() == pathB, "a copia estereo leva o mic B");

    // Arquivo do mic B sumiu: passa só o A e guarda o caminho.
    auto gone = loaded;
    gone.modules[0].secondIrPath = tempPath("sumiu.wav").string();
    std::vector<std::string> missing;
    ModuleChain partial;
    preset::apply(gone, partial, &missing);
    const auto& onlyA = static_cast<const Cabinet&>(partial.moduleAt(0));
    check(missing.size() == 1 && onlyA.secondImpulseResponseMissing() && !onlyA.hasSecondMicrophone(),
          "mic B ausente vira um microfone");
    check(preset::capture("x", partial).modules[0].secondIrPath == gone.modules[0].secondIrPath,
          "salvar de novo nao perde o caminho");
}

std::vector<float> convolve(const std::vector<float>& a, const std::vector<float>& b)
{
    std::vector<double> sum(a.size() + b.size() - 1, 0.0);
    for (std::size_t i = 0; i < a.size(); ++i)
        for (std::size_t j = 0; j < b.size(); ++j)
            sum[i + j] += static_cast<double>(a[i]) * b[j];
    return {sum.begin(), sum.end()};
}

float peak(const std::vector<float>& taps)
{
    float worst = 0.0f;
    for (float tap : taps) worst = std::max(worst, std::fabs(tap));
    return worst;
}

void testMicColorIsInSeries()
{
    std::cout << "timbre do mic entra em serie, no A e no B, e sai limpo\n";

    // Microfone: 4 ms de conteudo dentro de meio segundo de arquivo, como
    // nas bibliotecas de IR de microfone.
    std::vector<float> mic(24000, 0.0f);
    const auto body = noiseIr(21, 200);
    for (std::size_t i = 0; i < body.size(); ++i) mic[i] = body[i] * std::exp(-static_cast<float>(i) / 30.0f);
    const auto a = noiseIr(11), b = noiseIr(12);
    const auto pathA = writeIr("color-a.wav", a), pathB = writeIr("color-b.wav", b), pathMic = writeIr("color-mic.wav", mic);
    const auto micTaps = normalized(std::vector<float>(mic.begin(), mic.begin() + 400));

    Cabinet cabinet;
    cabinet.loadImpulseResponseFile(pathA);
    cabinet.loadMicImpulseResponseFile(pathMic);
    check(cabinet.hasMicColor() && cabinet.micIrPath() == pathMic, "timbre carregado");
    ready(cabinet);
    const auto expectedA = normalized(convolve(normalized(a), micTaps));
    const auto outA = impulseThrough(cabinet, 6000);
    check(maxError(outA, expectedA) < 0.01f * peak(expectedA), "A passa pela caixa e depois pelo mic");
    // Aparada: nada depois da caixa mais 50 ms.
    float tail = 0.0f;
    for (std::size_t i = a.size() + 2400; i < outA.size(); ++i) tail = std::max(tail, std::fabs(outA[i]));
    check(tail == 0.0f, "IR do mic aparada, sem cauda vazia");

    cabinet.loadSecondImpulseResponseFile(pathB);
    set(cabinet, "blend", 1.0f);
    ready(cabinet);
    const auto expectedB = normalized(convolve(normalized(b), micTaps));
    check(maxError(impulseThrough(cabinet, 6000), expectedB) < 0.01f * peak(expectedB), "o mic B tambem ganha o timbre");

    cabinet.clearMicImpulseResponse();
    set(cabinet, "blend", 0.0f);
    ready(cabinet);
    check(!cabinet.hasMicColor() && maxError(impulseThrough(cabinet, 4096), normalized(a)) < 1e-4f,
          "sem o timbre volta a caixa pura");

    // Preset: linha propria, copia e arquivo ausente.
    ModuleChain chain;
    auto colored = std::make_unique<Cabinet>();
    colored->loadImpulseResponseFile(pathA);
    colored->loadMicImpulseResponseFile(pathMic);
    chain.add(std::move(colored));
    const auto text = preset::serialize(preset::capture("Timbre", chain));
    check(text.find("\nirmic " + pathMic + "\n") != std::string::npos, "linha irmic no arquivo");
    const auto loaded = preset::deserialize(text);
    check(loaded.modules[0].micIrPath == pathMic, "irmic lido");
    ModuleChain restored;
    preset::apply(loaded, restored);
    const auto& back = static_cast<const Cabinet&>(restored.moduleAt(0));
    check(back.hasMicColor(), "timbre volta com o preset");
    check(static_cast<const Cabinet&>(*preset::cloneModule(back)).micIrPath() == pathMic, "a copia leva o timbre");

    auto gone = loaded;
    gone.modules[0].micIrPath = tempPath("sem-mic.wav").string();
    std::vector<std::string> missing;
    ModuleChain partial;
    preset::apply(gone, partial, &missing);
    const auto& plain = static_cast<const Cabinet&>(partial.moduleAt(0));
    check(missing.size() == 1 && plain.micImpulseResponseMissing() && !plain.hasMicColor(), "timbre ausente toca so a caixa");
    check(preset::capture("x", partial).modules[0].micIrPath == gone.modules[0].micIrPath, "salvar de novo guarda o caminho");
}

void testOldScenesGainTheNewControls()
{
    std::cout << "cena antiga do gabinete ganha os controles novos\n";

    const std::string text = "preset Antigo\nformat 3\nmodule Cabinet 0\nparam mix 0.8\n"
                             "scene 0 0 0 -1 0 \"A\"\nslot Cabinet 0 0 mix 0.5\nendScene\n";
    Preset loaded;
    try { loaded = preset::deserialize(text); }
    catch (const std::exception& error) { check(false, std::string("leu: ") + error.what()); return; }
    const auto& slot = loaded.scenes[0]->slots[0];
    check(slot.parameters.size() == 4, "quatro parametros");
    check(slot.parameters[0].first == "mix" && slot.parameters[0].second == 0.5f, "mix da cena mantido");
    check(slot.parameters[1].first == "blend" && slot.parameters[1].second == 0.5f, "blend no padrao");
    ModuleChain chain;
    preset::apply(loaded, chain);
    check(true, "aplica sem cena incompativel");
}

int main()
{
    testBlendPicksEachMicrophone();
    testWithoutSecondMicNothingChanges();
    testInvertedTwinCancels();
    testDistanceIsFoundAndAligned();
    testCombDipIsReportedWhereItHappens();
    testControlsRampWithoutClicks();
    testPresetKeepsTheSecondMicrophone();
    testOldScenesGainTheNewControls();
    testMicColorIsInSeries();
    return reportResults();
}
