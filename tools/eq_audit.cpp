// Auditoria do Seven Band EQ: resposta plana, ganho e centro de cada banda
// nos extremos e interação entre bandas vizinhas.
//
//   ibifx_eq_audit <pasta-nova>

#include <algorithm>
#include <array>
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

namespace
{
namespace fs = std::filesystem;
const char* kBands[] = {"band100", "band200", "band400", "band800", "band1600", "band3200", "band6400"};
constexpr double kCenters[] = {100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0, 6400.0};

// Ganho em dB de um seno estável, pela correlação na segunda metade de
// 0,5 s com janela de Hann.
double gainDb(ModuleChain& chain, double rate, double hz)
{
    chain.prepare(rate, 128);
    chain.reset();
    const auto total = static_cast<std::size_t>(rate / 2);
    std::vector<float> signal(total);
    for (std::size_t i = 0; i < total; ++i)
        signal[i] = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
    for (std::size_t start = 0; start < total; start += 128)
    {
        std::vector<float> block(signal.begin() + static_cast<std::ptrdiff_t>(start),
                                 signal.begin() + static_cast<std::ptrdiff_t>(std::min(start + 128, total)));
        chain.process(block);
        std::copy(block.begin(), block.end(), signal.begin() + static_cast<std::ptrdiff_t>(start));
    }
    double re = 0.0, im = 0.0;
    const std::size_t begin = total / 2;
    const double length = static_cast<double>(total - begin);
    for (std::size_t i = begin; i < total; ++i)
    {
        const double window = 1.0 - std::cos(2.0 * std::numbers::pi * static_cast<double>(i - begin) / length);
        const double phase = 2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate;
        re += window * signal[i] * std::cos(phase);
        im += window * signal[i] * std::sin(phase);
    }
    return 20.0 * std::log10(std::hypot(re, im) * 2.0 / length / 0.1);
}

void setAll(ModuleChain& chain, float bands, float level)
{
    for (const char* id : kBands) chain.moduleAt(0).findParameter(id)->setValue(bands);
    chain.moduleAt(0).findParameter("level")->setValue(level);
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2) throw std::runtime_error("uso: ibifx_eq_audit <pasta-nova>");
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        const GearLibrary library;
        ModuleChain chain;
        preset::apply(library.buildSignalChain({"stomp.seven-band"}, "Seven Band EQ"), chain);

        std::vector<double> grid;
        for (double f = 31.25; f <= 16000.0; f *= std::pow(2.0, 1.0 / 24.0)) grid.push_back(f);

        std::ofstream bands(directory / "bandas.csv");
        bands << "taxa,banda_hz,ganho_ajustado_db,ganho_no_centro_db,pico_db,frequencia_do_pico_hz,"
                 "largura_meio_ganho_oitavas\n" << std::fixed << std::setprecision(2);
        for (double rate : {44100.0, 48000.0, 96000.0})
        {
            setAll(chain, 0.0f, 0.0f);
            double flatWorst = 0.0;
            for (double f : grid) flatWorst = std::max(flatWorst, std::abs(gainDb(chain, rate, f)));
            bands << rate << ",plano,0," << flatWorst << ",,,\n";
            for (std::size_t b = 0; b < 7; ++b)
            {
                for (float setting : {15.0f, -15.0f})
                {
                    setAll(chain, 0.0f, 0.0f);
                    chain.moduleAt(0).findParameter(kBands[b])->setValue(setting);
                    double extreme = 0.0, where = 0.0;
                    std::vector<double> response;
                    for (double f : grid)
                    {
                        response.push_back(gainDb(chain, rate, f));
                        if (std::abs(response.back()) > std::abs(extreme)) { extreme = response.back(); where = f; }
                    }
                    // Largura em oitavas onde o ganho passa da metade do extremo, em dB.
                    double low = where, high = where;
                    for (std::size_t i = 0; i < grid.size(); ++i)
                        if (std::abs(response[i]) >= std::abs(extreme) / 2.0)
                        {
                            low = std::min(low, grid[i]);
                            high = std::max(high, grid[i]);
                        }
                    bands << rate << ',' << kCenters[b] << ',' << setting << ',' << gainDb(chain, rate, kCenters[b])
                          << ',' << extreme << ',' << where << ',' << std::log2(high / low) << '\n';
                }
            }
        }

        // Todas as bandas no mesmo extremo: a soma das vizinhas passa do ajuste.
        std::ofstream combined(directory / "todas-as-bandas.csv");
        combined << "ajuste_db,frequencia_hz,ganho_db\n" << std::fixed << std::setprecision(2);
        for (float setting : {15.0f, -15.0f, 6.0f})
        {
            setAll(chain, setting, 0.0f);
            for (double f : grid) combined << setting << ',' << f << ',' << gainDb(chain, 48000.0, f) << '\n';
        }

        // Erro contra a curva desenhada pelos sliders: interpolação linear em
        // dB por oitava entre os centros, de 100 Hz a 6,4 kHz.
        struct Curve
        {
            const char* name;
            std::array<float, 7> sliders;
        };
        const std::vector<Curve> curves{
            {"todas+15", {15, 15, 15, 15, 15, 15, 15}},
            {"todas-15", {-15, -15, -15, -15, -15, -15, -15}},
            {"todas+6", {6, 6, 6, 6, 6, 6, 6}},
            {"zigue-zague15", {15, -15, 15, -15, 15, -15, 15}},
            {"zigue-zague6", {6, -6, 6, -6, 6, -6, 6}},
            {"so-800+15", {0, 0, 0, 15, 0, 0, 0}},
            {"duas-vizinhas+15", {0, 0, 15, 15, 0, 0, 0}},
            {"sorriso", {12, 6, 0, -6, 0, 6, 12}},
            {"medios+8", {-4, 0, 6, 8, 6, 0, -4}},
        };
        std::ofstream errors(directory / "erros.csv");
        errors << "curva,taxa,erro_max_centros_db,erro_max_entre_centros_db\n" << std::fixed << std::setprecision(2);
        for (const Curve& curve : curves)
        {
            for (double rate : {44100.0, 48000.0, 96000.0})
            {
                for (std::size_t b = 0; b < 7; ++b) chain.moduleAt(0).findParameter(kBands[b])->setValue(curve.sliders[b]);
                chain.moduleAt(0).findParameter("level")->setValue(0.0f);
                double centers = 0.0, between = 0.0;
                for (std::size_t b = 0; b < 7; ++b)
                    centers = std::max(centers, std::abs(gainDb(chain, rate, kCenters[b]) - curve.sliders[b]));
                for (double f : grid)
                {
                    if (f < 100.0 || f > 6400.0) continue;
                    const double position = std::log2(f / 100.0);
                    const auto lower = std::min<std::size_t>(static_cast<std::size_t>(position), 5);
                    const double fraction = position - static_cast<double>(lower);
                    const double target = curve.sliders[lower] + fraction * (curve.sliders[lower + 1] - curve.sliders[lower]);
                    between = std::max(between, std::abs(gainDb(chain, rate, f) - target));
                }
                errors << curve.name << ',' << rate << ',' << centers << ',' << between << '\n';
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
