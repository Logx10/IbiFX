#include "NamDiagnostics.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "NamModel.h"
#include "json.hpp"

namespace namdiag
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

// Número com vírgula decimal, para o texto em português.
std::string decimal(double value, int digits)
{
    char text[64];
    std::snprintf(text, sizeof(text), "%.*f", digits, value);
    std::string result = text;
    std::replace(result.begin(), result.end(), '.', ',');
    return result;
}

std::string kilohertz(double rate)
{
    const double khz = rate / 1000.0;
    return decimal(khz, std::abs(khz - std::round(khz)) < 1e-9 ? 0 : 1) + " kHz";
}

std::string percent(double fraction)
{
    return decimal(fraction * 100.0, fraction < 0.1 ? 1 : 0) + "%";
}

// Notas de guitarra sintéticas: harmônicos decaindo, um ataque a cada 250 ms.
// O custo do NAM quase não depende do sinal, mas um sinal parecido com o real
// evita caminhos especiais para silêncio.
void fill(std::vector<float>& block, double rate, std::size_t& position)
{
    for (float& sample : block)
    {
        const double t = static_cast<double>(position++) / rate;
        const double local = std::fmod(t, 0.25);
        const double envelope = std::exp(-local * 9.0);
        double value = 0.0;
        for (int harmonic = 1; harmonic <= 6; ++harmonic)
            value += std::sin(2.0 * kPi * 110.0 * harmonic * t) / harmonic;
        sample = static_cast<float>(0.25 * envelope * value);
    }
}

Report measure(NamModel& model, double engineRate, int blockSize, double seconds)
{
    if (!(engineRate > 0.0) || blockSize <= 0 || !(seconds > 0.0))
        throw std::invalid_argument("a análise NAM precisa de taxa, bloco e duração positivos");
    model.prepare(engineRate, blockSize);

    std::vector<float> block(static_cast<std::size_t>(blockSize));
    std::size_t position = 0;
    // Aquecimento fora da medição: caches, páginas e o primeiro bloco do core.
    const std::size_t warmBlocks = std::max<std::size_t>(4, static_cast<std::size_t>(0.05 * engineRate / blockSize));
    for (std::size_t i = 0; i < warmBlocks; ++i)
    {
        fill(block, engineRate, position);
        model.process(block);
    }

    using Clock = std::chrono::steady_clock;
    const std::size_t blocks = std::max<std::size_t>(8, static_cast<std::size_t>(seconds * engineRate / blockSize));
    double total = 0.0;
    double worst = 0.0;
    for (std::size_t i = 0; i < blocks; ++i)
    {
        fill(block, engineRate, position);
        const auto start = Clock::now();
        model.process(block);
        const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
        total += elapsed;
        worst = std::max(worst, elapsed);
    }

    const double blockSeconds = blockSize / engineRate;
    Report report;
    report.summary = model.summary();
    report.engineRate = engineRate;
    report.blockSize = blockSize;
    report.processingRate = model.processingRate();
    report.resampled = model.resampled();
    report.latencySamples = model.latencySamples();
    report.load = total / (static_cast<double>(blocks) * blockSeconds);
    report.worstBlock = worst / blockSeconds;
    report.correctedSamples = model.correctedSamples();

    const namfile::Summary& summary = report.summary;
    if (summary.sampleRate <= 0.0)
        report.notes.push_back("O arquivo não informa a taxa de treino; o modelo roda a " + kilohertz(engineRate)
                               + ", a do motor.");
    if (report.resampled)
        report.notes.push_back("Treinado a " + kilohertz(report.processingRate) + ": o IbiFX converte de "
                               + kilohertz(engineRate) + " e volta, com " + std::to_string(report.latencySamples)
                               + " amostras (" + decimal(report.latencySamples * 1000.0 / engineRate, 2)
                               + " ms) de atraso.");
    if (report.load >= 0.5)
        report.notes.push_back("Pesado: usa " + percent(report.load)
                               + " de um núcleo. Com outros efeitos, o áudio pode falhar; um bloco maior ajuda.");
    else if (report.load >= 0.2)
        report.notes.push_back("Custo moderado: " + percent(report.load) + " de um núcleo.");
    if (summary.sizes.size() > 1)
    {
        std::string sizes;
        for (std::size_t i = 0; i < summary.sizes.size(); ++i)
            sizes += (i == 0 ? "" : ", ") + std::to_string(summary.sizes[i]);
        report.notes.push_back("O arquivo traz " + std::to_string(summary.sizes.size()) + " tamanhos (" + sizes
                               + " pesos); o IbiFX usa o maior.");
    }
    if (!summary.loudness)
        report.notes.push_back("O arquivo não traz o volume medido no treino (loudness).");
    if (report.correctedSamples > 0)
        report.notes.push_back("A saída do modelo teve " + std::to_string(report.correctedSamples)
                               + " amostras inválidas ou acima de +24 dBFS, corrigidas.");
    return report;
}
}

Report analyzeFile(const std::string& path, double engineRate, int blockSize, double seconds)
{
    NamModel model;
    model.loadModel(path);
    return measure(model, engineRate, blockSize, seconds);
}

Report analyzeText(std::string_view text, const std::string& label, double engineRate, int blockSize, double seconds)
{
    NamModel model;
    model.loadModelText(text, label);
    return measure(model, engineRate, blockSize, seconds);
}

std::string toJson(const Report& report)
{
    const namfile::Summary& summary = report.summary;
    const auto optional = [](const std::optional<double>& value) {
        return value ? nlohmann::json(*value) : nlohmann::json(nullptr);
    };
    nlohmann::json json = {
        {"name", summary.name},
        {"modeledBy", summary.modeledBy},
        {"gear", summary.gear},
        {"version", summary.version},
        {"architecture", summary.architecture},
        {"core", summary.core},
        {"modelRate", summary.sampleRate > 0.0 ? nlohmann::json(summary.sampleRate) : nlohmann::json(nullptr)},
        {"loudness", optional(summary.loudness)},
        {"inputLevel", optional(summary.inputLevel)},
        {"outputLevel", optional(summary.outputLevel)},
        {"validationEsr", optional(summary.validationEsr)},
        {"weights", summary.weights},
        {"sizes", summary.sizes},
        {"engineRate", report.engineRate},
        {"blockSize", report.blockSize},
        {"processingRate", report.processingRate},
        {"resampled", report.resampled},
        {"latency", report.latencySamples},
        {"load", report.load},
        {"worstBlock", report.worstBlock},
        {"corrected", report.correctedSamples},
        {"notes", report.notes},
        {"lines", describe(report)},
    };
    return json.dump();
}

std::vector<std::string> describe(const Report& report)
{
    const namfile::Summary& summary = report.summary;
    std::vector<std::string> lines;
    std::string title = summary.name.empty() ? "Modelo NAM" : summary.name;
    if (!summary.modeledBy.empty())
        title += ", por " + summary.modeledBy;
    lines.push_back(title);
    if (!summary.gear.empty())
        lines.push_back("Equipamento: " + summary.gear);

    std::string architecture = summary.core;
    if (summary.architecture != summary.core)
        architecture += " em " + summary.architecture;
    lines.push_back("Arquitetura: " + architecture + " · formato " + summary.version + " · "
                    + std::to_string(summary.weights) + " pesos");
    lines.push_back("Taxa: " + (summary.sampleRate > 0.0 ? kilohertz(summary.sampleRate) : std::string("não informada"))
                    + " · motor a " + kilohertz(report.engineRate) + ", bloco de " + std::to_string(report.blockSize));
    std::string levels;
    if (summary.loudness)
        levels += "loudness " + decimal(*summary.loudness, 1) + " dB";
    if (summary.inputLevel)
        levels += (levels.empty() ? "" : " · ") + std::string("entrada ") + decimal(*summary.inputLevel, 1) + " dBu";
    if (summary.outputLevel)
        levels += (levels.empty() ? "" : " · ") + std::string("saída ") + decimal(*summary.outputLevel, 1) + " dBu";
    if (summary.validationEsr)
        levels += (levels.empty() ? "" : " · ") + std::string("ESR ") + decimal(*summary.validationEsr, 4);
    if (!levels.empty())
        lines.push_back("Treino: " + levels);
    lines.push_back("Custo medido: " + percent(report.load) + " de um núcleo · pior bloco "
                    + percent(report.worstBlock) + " do prazo");
    for (const std::string& note : report.notes)
        lines.push_back(note);
    return lines;
}
}
