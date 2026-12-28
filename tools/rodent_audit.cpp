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
#include "Serialization.h"
#include "WavFile.h"
#include "offline.h"

namespace
{
namespace fs = std::filesystem;

Preset recipe(const GearLibrary& library, float distortion, float filter, const char* amp, bool historical)
{
    std::vector<std::string> items{"stomp.black-rodent"};
    if (amp != nullptr) items.insert(items.end(), {amp, "cab.factory.brit-4x12"});
    Preset result = library.buildSignalChain(items, historical ? "Black Rodent historico" : "Black Rodent revisado");
    // Esta auditoria é a da rede do esquema: sem a voz ajustada depois por medição.
    result.modules[0].parameters = {{"distortion", distortion}};
    result.modules[1].parameters = {{"position", filter}};
    if (historical)
    {
        result.modules.erase(result.modules.begin());
        result.modules.insert(result.modules.begin(), {
            {"HighPass", false, {{"frequency", 150.0f}}, {}},
            {"Gain", false, {{"gain", 1.0f + 7.0f * distortion}}, {}},
            {"Clipper", false, {{"threshold", 0.4f}}, {}},
        });
        result.modules[4].parameters[0].second = 2.0f;
        result.chainItems[0].moduleCount = 5;
    }
    return result;
}

WavFile render(const Preset& saved, const WavFile& input)
{
    ModuleChain chain;
    preset::apply(saved, chain);
    return offline::processFile(input, chain, 128);
}

WavFile sine(double hz, double amplitude)
{
    WavFile input;
    input.sampleRate = 48000.0;
    auto& samples = input.channels.emplace_back(48000);
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = static_cast<float>(amplitude * std::sin(2.0 * std::numbers::pi * hz * i / 48000.0));
    return input;
}

double rms(const std::vector<float>& samples, std::size_t start)
{
    double energy = 0.0;
    for (std::size_t i = start; i < samples.size(); ++i)
        energy += static_cast<double>(samples[i]) * samples[i];
    return std::sqrt(energy / static_cast<double>(samples.size() - start));
}

double peak(const std::vector<float>& samples)
{
    double value = 0.0;
    for (float sample : samples) value = std::max(value, std::abs(static_cast<double>(sample)));
    return value;
}

double db(double ratio)
{
    return 20.0 * std::log10(ratio);
}

double amplitudeAt(const std::vector<float>& samples, double hz)
{
    const std::size_t start = samples.size() / 2;
    double real = 0.0;
    double imag = 0.0;
    for (std::size_t i = start; i < samples.size(); ++i)
    {
        const double phase = 2.0 * std::numbers::pi * hz * i / 48000.0;
        real += samples[i] * std::cos(phase);
        imag += samples[i] * std::sin(phase);
    }
    return 2.0 * std::hypot(real, imag) / (samples.size() - start);
}

double aliasesDb(const std::vector<float>& samples)
{
    // A senoide de 7 kHz se repete a cada 48 amostras. Nessa janela os
    // produtos dobrados aparecem nos múltiplos de 1 kHz fora de 7/14/21 kHz.
    double power = 0.0;
    for (int bin = 1; bin < 24; ++bin)
    {
        if (bin % 7 == 0) continue;
        const double alias = amplitudeAt(samples, 1000.0 * bin);
        power += alias * alias;
    }
    return db(std::sqrt(power) / amplitudeAt(samples, 7000.0));
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 3) throw std::runtime_error("uso: ibifx_rodent_audit <di-mono.wav> <pasta-nova>");
        const WavFile input = wav::read(argv[1]);
        if (input.channelCount() != 1 || input.channels.front().empty())
            throw std::runtime_error("use uma DI mono com audio");
        if (rms(input.channels.front(), 0) <= 0.0)
            throw std::runtime_error("a DI esta em silencio");
        GearLibrary library;
        library.scanImpulseResponses("irs");
        if (library.find("cab.factory.brit-4x12") == nullptr)
            throw std::runtime_error("execute da raiz do projeto para encontrar a IR Factory");

        const fs::path directory = argv[2];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        fs::copy_file(argv[1], directory / "entrada.wav");
        std::ofstream tones(directory / "tons.csv");
        tones << "receita,distortion,filter,hz,entrada_pico,h1_ganho_db,h3_dbc,alias_dbc\n"
              << std::fixed << std::setprecision(3);
        for (bool historical : {true, false})
        {
            const char* label = historical ? "anterior" : "revisado";
            for (float drive : {0.0f, 0.35f, 1.0f})
            {
                const auto pedal = recipe(library, drive, 0.5f, nullptr, historical);
                for (double hz : {82.0, 220.0, 1000.0, 4000.0})
                {
                    for (double amplitude : {0.001, 0.03, 0.25})
                    {
                        const auto output = render(pedal, sine(hz, amplitude));
                        const auto& samples = output.channels.front();
                        const double fundamental = amplitudeAt(samples, hz);
                        tones << label << ',' << drive << ",0.5," << hz << ',' << amplitude << ','
                              << db(fundamental / amplitude) << ','
                              << db(amplitudeAt(samples, 3.0 * hz) / fundamental) << ",\n";
                    }
                }
            }
            const auto output = render(recipe(library, 1.0f, 0.0f, nullptr, historical), sine(7000.0, 0.25));
            const auto& samples = output.channels.front();
            const double fundamental = amplitudeAt(samples, 7000.0);
            tones << label << ",1,0,7000,0.25," << db(fundamental / 0.25) << ','
                  << db(amplitudeAt(samples, 21000.0) / fundamental) << ',' << aliasesDb(samples) << '\n';
        }

        std::ofstream levels(directory / "niveis.csv");
        levels << "amp,receita,rms_dbfs,pico_dbfs,ajuste_escuta_db\n" << std::fixed << std::setprecision(3);
        for (const char* amp : {"amp.american-clean", "amp.tweed-59"})
        {
            const auto updated = recipe(library, 0.35f, 0.5f, amp, false);
            const auto before = render(recipe(library, 0.35f, 0.5f, amp, true), input);
            const auto after = render(updated, input);
            const auto& oldSamples = before.channels.front();
            const auto& newSamples = after.channels.front();
            const double target = std::min({0.08, 0.9 * rms(oldSamples, 0) / peak(oldSamples),
                                           0.9 * rms(newSamples, 0) / peak(newSamples)});
            const double rawScale = 1.0 / std::max({1.0, peak(oldSamples), peak(newSamples)});
            WavFile comparison{{{}}, input.sampleRate};
            auto& combined = comparison.channels.front();
            for (const auto* output : {&before, &after})
            {
                const auto& samples = output->channels.front();
                const char* label = output == &before ? "anterior" : "revisado";
                if (output == &after)
                    combined.insert(combined.end(), static_cast<std::size_t>(input.sampleRate / 2), 0.0f);
                const double scale = target / rms(samples, 0);
                for (float sample : samples) combined.push_back(static_cast<float>(sample * scale));
                auto raw = *output;
                for (float& sample : raw.channels.front()) sample = static_cast<float>(sample * rawScale);
                wav::write((directory / (std::string(amp) + "-" + label + ".wav")).string(), raw);
                levels << amp << ',' << label << ',' << db(rms(samples, 0)) << ',' << db(peak(samples)) << ','
                       << db(scale) << '\n';
            }
            wav::write((directory / (std::string(amp) + "-comparativo.wav")).string(), comparison);
            std::ofstream presetFile(directory / (std::string(amp) + ".preset"));
            if (!(presetFile << preset::serialize(updated))) throw std::runtime_error("falha ao gravar preset");
        }
        if (!tones || !levels) throw std::runtime_error("falha ao gravar medicoes");
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
