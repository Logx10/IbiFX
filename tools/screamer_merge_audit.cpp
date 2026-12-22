// Auditoria da consolidação do Green Screamer (rodada 1): cada variante
// anterior é salva como preset, reaberta pela migração e comparada com a
// versão migrada. Mede nível na frase DI, corte de agudos em sinal fraco,
// segundo harmônico e ganho de médios contra graves.
//
//   ibifx_screamer_merge_audit <pasta-nova> [frase-di-mono-48k.wav]

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include "GearLibrary.h"
#include "ModuleChain.h"
#include "Serialization.h"
#include "WavFile.h"
#include "offline.h"

namespace
{
namespace fs = std::filesystem;
constexpr double kRate = 48000.0;

struct Variant
{
    const char* id;
    const char* label;
    std::vector<Preset::ModuleState> modules;
};

Preset::ModuleState state(const char* type, std::vector<std::pair<std::string, float>> parameters)
{
    Preset::ModuleState module;
    module.type = type;
    module.parameters = std::move(parameters);
    return module;
}

// Receitas do catálogo antes da consolidação, com os valores padrão.
std::vector<Variant> variants()
{
    const auto clipper = [](float bias) {
        return std::vector{state("HighPass", {{"frequency", 400.0f}}),
                           state("AsymmetricClipper", {{"drive", 4.0f}, {"bias", bias}}),
                           state("LowPass", {{"frequency", 3000.0f}}), state("Gain", {{"gain", 1.2f}})};
    };
    return {{"stomp.green-screamer", "assimetrico", clipper(0.15f)},
            {"stomp.green-screamer-symmetric", "simetrico", clipper(0.0f)},
            {"stomp.green-screamer-808", "808-tone-simples",
             {state("HighPass", {{"frequency", 20.0f}}), state("ScreamerDrive", {{"drive", 0.25f}}),
              state("LowPass", {{"frequency", 3000.0f}}), state("Gain", {{"gain", 1.2f}})}},
            {"stomp.green-screamer-808-circuit", "808",
             {state("HighPass", {{"frequency", 20.0f}}), state("ScreamerDrive", {{"drive", 0.25f}}),
              state("ScreamerTone", {{"tone", 0.5f}}), state("Gain", {{"gain", 1.2f}})}}};
}

Preset historical(const Variant& variant)
{
    Preset preset;
    preset.name = variant.label;
    preset.modules = variant.modules;
    preset.chainItems.push_back({variant.id, variant.modules.size()});
    return preset;
}

std::vector<float> render(const Preset& preset, const WavFile& input)
{
    ModuleChain chain;
    preset::apply(preset, chain);
    return offline::processFile(input, chain, 128).channels.front();
}

WavFile sine(double hz, float amplitude)
{
    WavFile input;
    input.sampleRate = kRate;
    auto& x = input.channels.emplace_back(static_cast<std::size_t>(kRate));
    for (std::size_t n = 0; n < x.size(); ++n)
        x[n] = static_cast<float>(amplitude * std::sin(2.0 * std::numbers::pi * hz * n / kRate));
    return input;
}

// Amplitude do harmônico na metade final do sinal.
double harmonic(const std::vector<float>& y, double hz)
{
    double c = 0.0, s = 0.0;
    for (std::size_t n = y.size() / 2; n < y.size(); ++n)
    {
        const double phase = 2.0 * std::numbers::pi * hz * n / kRate;
        c += y[n] * std::cos(phase);
        s += y[n] * std::sin(phase);
    }
    return 2.0 * std::hypot(c, s) / static_cast<double>(y.size() - y.size() / 2);
}

double rmsDb(const std::vector<float>& y)
{
    double sum = 0.0;
    for (float v : y) sum += static_cast<double>(v) * v;
    return 10.0 * std::log10(std::max(sum / static_cast<double>(y.size()), 1e-30));
}

double gainDb(const Preset& preset, double hz, float amplitude)
{
    return 20.0 * std::log10(harmonic(render(preset, sine(hz, amplitude)), hz) / amplitude);
}

double h2Dbc(const Preset& preset)
{
    const auto y = render(preset, sine(1000.0, 0.25f));
    return 20.0 * std::log10(std::max(harmonic(y, 2000.0), 1e-12) / harmonic(y, 1000.0));
}

float parameter(const Preset& preset, std::size_t module, const char* id)
{
    for (const auto& [key, value] : preset.modules.at(module).parameters)
        if (key == id) return value;
    return NAN;
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc < 2 || argc > 3) throw std::runtime_error("uso: ibifx_screamer_merge_audit <pasta-nova> [frase-di.wav]");
        const WavFile di = argc == 3 ? wav::read(argv[2]) : offline::generateTestSignal(kRate, 4.0);
        if (di.channelCount() != 1 || di.sampleRate != kRate) throw std::runtime_error("use um WAV mono a 48 kHz");
        GearLibrary library;
        library.scanImpulseResponses("irs");
        if (library.find("cab.factory.brit-4x12") == nullptr)
            throw std::runtime_error("execute da raiz do projeto para localizar o gabinete Factory Brit 4x12");
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");

        const Preset rig = library.buildSignalChain({"amp.american-clean", "cab.factory.brit-4x12"}, "rig");
        const auto withRig = [&](Preset pedal) {
            pedal.modules.insert(pedal.modules.end(), rig.modules.begin(), rig.modules.end());
            pedal.chainItems.insert(pedal.chainItems.end(), rig.chainItems.begin(), rig.chainItems.end());
            return pedal;
        };

        std::ofstream out(directory / "migracao.csv");
        out << "variante,versao,drive,tone,level,rms_frase_dbfs,corte_4k_220_db,medios_graves_db,h2_dbc,"
               "rms_rig_dbfs\n"
            << std::fixed << std::setprecision(3);
        for (const Variant& variant : variants())
        {
            const Preset before = historical(variant);
            const Preset after = preset::deserialize(preset::serialize(before));
            if (after.chainItems.front().gearId != "stomp.green-screamer")
                throw std::runtime_error(std::string("migracao nao trocou o ID: ") + variant.id);

            WavFile ab{{{}}, kRate};
            for (const Preset* version : {&before, &after})
            {
                const bool migrated = version == &after;
                const auto pedal = render(*version, di);
                const auto amp = render(withRig(*version), di);
                const double cut = gainDb(*version, 4000.0, 0.002f) - gainDb(*version, 220.0, 0.002f);
                const double mids = gainDb(*version, 1000.0, 0.002f) - gainDb(*version, 82.0, 0.002f);
                out << variant.label << ',' << (migrated ? "migrado" : "anterior") << ','
                    << parameter(*version, 1, "drive") << ','
                    << (migrated ? parameter(*version, 2, "tone") : parameter(*version, 2, "frequency")) << ','
                    << parameter(*version, 3, "gain") << ',' << rmsDb(pedal) << ',' << cut << ',' << mids << ','
                    << h2Dbc(*version) << ',' << rmsDb(amp) << '\n';
                auto& sequence = ab.channels.front();
                if (migrated) sequence.insert(sequence.end(), static_cast<std::size_t>(0.5 * kRate), 0.0f);
                sequence.insert(sequence.end(), amp.begin(), amp.end());
            }
            // Nível preservado: a mudança de volume faz parte da migração.
            float peak = 0.0f;
            for (float v : ab.channels.front()) peak = std::max(peak, std::abs(v));
            if (peak > 0.99f)
                for (float& v : ab.channels.front()) v *= 0.99f / peak;
            wav::write((directory / (std::string(variant.label) + "-anterior-depois-migrado.wav")).string(), ab);
        }
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
