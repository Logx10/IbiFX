// Auditoria do Chapel Reverb e do Spring Room: RT60 por banda pela
// integração reversa de Schroeder, densidade de reflexões no início da
// cauda e atraso de grupo por banda (numa mola real os agudos andam mais
// devagar e chegam depois dos graves). Compara a receita anterior, com o
// Reverb compartilhado pelos racks, com a atual.
//
//   ibifx_reverb_audit <pasta-nova> [frase-di-mono-48k.wav]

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

// Passa-faixa de segunda ordem (RBJ, Q = 1,4) centrado em hz.
std::vector<double> band(const std::vector<float>& x, double hz)
{
    const double w0 = 2.0 * std::numbers::pi * hz / kRate;
    const double alpha = std::sin(w0) / (2.0 * 1.4);
    const double a0 = 1.0 + alpha;
    const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos(w0) / a0, a2 = (1.0 - alpha) / a0;
    std::vector<double> y(x.size());
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double v = b0 * x[i] + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x[i];
        y2 = y1;
        y1 = v;
        y[i] = v;
    }
    return y;
}

// RT60 pela reta entre -5 e -25 dB da curva de Schroeder, extrapolada.
double rt60(const std::vector<double>& y)
{
    std::vector<double> curve(y.size());
    double sum = 0.0;
    for (std::size_t i = y.size(); i-- > 0;)
    {
        sum += y[i] * y[i];
        curve[i] = sum;
    }
    const double total = curve.front();
    double t5 = -1.0, t25 = -1.0;
    for (std::size_t i = 0; i < curve.size(); ++i)
    {
        const double level = 10.0 * std::log10(std::max(curve[i] / total, 1e-30));
        if (t5 < 0.0 && level <= -5.0) t5 = static_cast<double>(i) / kRate;
        if (t25 < 0.0 && level <= -25.0)
        {
            t25 = static_cast<double>(i) / kRate;
            break;
        }
    }
    return t5 >= 0.0 && t25 > t5 ? 3.0 * (t25 - t5) : 0.0;
}

// Momento em que a energia da banda atinge metade do total.
double halfEnergyMs(const std::vector<double>& y)
{
    double total = 0.0;
    for (double v : y) total += v * v;
    double sum = 0.0;
    for (std::size_t i = 0; i < y.size(); ++i)
    {
        sum += y[i] * y[i];
        if (sum >= 0.5 * total) return static_cast<double>(i) / kRate * 1000.0;
    }
    return 0.0;
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc < 2 || argc > 3) throw std::runtime_error("uso: ibifx_reverb_audit <pasta-nova> [frase-di.wav]");
        const GearLibrary library;
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        const WavFile di = argc == 3 ? wav::read(argv[2]) : offline::generateTestSignal(kRate, 4.0);

        std::ofstream out(directory / "cauda.csv");
        out << "pedal,receita,rt60_250hz_s,rt60_1khz_s,rt60_4khz_s,picos_0_100ms,metade_energia_500hz_ms,"
               "metade_energia_4khz_ms,rms_molhado_frase_dbfs\n"
            << std::fixed << std::setprecision(3);
        for (const char* id : {"stomp.chapel-reverb", "stomp.spring-room"})
        {
            for (bool historical : {true, false})
            {
                Preset recipe = library.buildSignalChain({id}, id);
                if (historical) recipe.modules.front().type = "Reverb";
                ModuleChain chain;
                preset::apply(recipe, chain);
                chain.moduleAt(0).findParameter("mix")->setValue(1.0f);
                WavFile input;
                input.sampleRate = kRate;
                auto& x = input.channels.emplace_back(static_cast<std::size_t>(6.0 * kRate), 0.0f);
                x[0] = 1.0f;
                const auto y = offline::processFile(input, chain, 128).channels.front();
                const std::string label = std::string(id).substr(6) + (historical ? "-anterior" : "-revisado");
                wav::write((directory / (label + "-impulso.wav")).string(),
                           WavFile{{std::vector<float>(y.begin(), y.begin() + static_cast<std::ptrdiff_t>(3.0 * kRate))}, kRate});

                // Picos distintos nos primeiros 100 ms: amostras maiores que as
                // vizinhas e acima de 1% do maior valor.
                double top = 0.0;
                for (std::size_t i = 0; i < static_cast<std::size_t>(0.1 * kRate); ++i) top = std::max(top, std::abs(static_cast<double>(y[i])));
                int peaks = 0;
                for (std::size_t i = 1; i + 1 < static_cast<std::size_t>(0.1 * kRate); ++i)
                {
                    const double v = std::abs(static_cast<double>(y[i]));
                    if (v > 0.01 * top && v > std::abs(static_cast<double>(y[i - 1])) && v >= std::abs(static_cast<double>(y[i + 1])))
                        ++peaks;
                }

                // Molhado puro na frase, para comparar o nível.
                ModuleChain wetChain;
                preset::apply(recipe, wetChain);
                wetChain.moduleAt(0).findParameter("mix")->setValue(1.0f);
                const auto wet = offline::processFile(di, wetChain, 128).channels.front();
                double energy = 0.0;
                for (float v : wet) energy += static_cast<double>(v) * v;
                const double wetDb = 10.0 * std::log10(std::max(energy / static_cast<double>(wet.size()), 1e-30));

                // A frase com o Mix do catálogo, para ouvir.
                ModuleChain listen;
                preset::apply(recipe, listen);
                wav::write((directory / (label + "-frase.wav")).string(), offline::processFile(di, listen, 128));

                out << id << ',' << (historical ? "anterior" : "revisado") << ',' << rt60(band(y, 250.0)) << ','
                    << rt60(band(y, 1000.0)) << ',' << rt60(band(y, 4000.0)) << ',' << peaks << ','
                    << halfEnergyMs(band(y, 500.0)) << ',' << halfEnergyMs(band(y, 4000.0)) << ',' << wetDb << '\n';
            }
        }
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
