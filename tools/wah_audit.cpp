// Auditoria do Chrome Wah: frequência, ganho e largura do pico ao longo do
// curso, nível com DI em cada posição e transições rápidas do pedal,
// inclusive em degraus de CC MIDI.
//
//   ibifx_wah_audit <pasta-nova> <di-mono.wav>
//
// Execute da raiz do projeto para encontrar a IR Factory.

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

double db(double ratio)
{
    return 20.0 * std::log10(std::max(ratio, 1e-12));
}

double rms(const std::vector<float>& s, std::size_t begin = 0, std::size_t end = SIZE_MAX)
{
    end = std::min(end, s.size());
    double energy = 0.0;
    for (std::size_t i = begin; i < end; ++i) energy += static_cast<double>(s[i]) * s[i];
    return end > begin ? std::sqrt(energy / static_cast<double>(end - begin)) : 0.0;
}

void wah(ModuleChain& chain, const GearLibrary& library, float position, float depth)
{
    preset::apply(library.buildSignalChain({"stomp.chrome-wah"}, "Chrome Wah"), chain);
    chain.moduleAt(0).findParameter("position")->setValue(position);
    chain.moduleAt(0).findParameter("depth")->setValue(depth);
}

double toneGainDb(ModuleChain& chain, double rate, double hz)
{
    chain.prepare(rate, 128);
    chain.reset();
    const auto total = static_cast<std::size_t>(rate * 0.3);
    std::vector<float> s(total);
    for (std::size_t i = 0; i < total; ++i)
        s[i] = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
    for (std::size_t start = 0; start < total; start += 128)
    {
        std::vector<float> block(s.begin() + static_cast<std::ptrdiff_t>(start),
                                 s.begin() + static_cast<std::ptrdiff_t>(std::min(start + 128, total)));
        chain.process(block);
        std::copy(block.begin(), block.end(), s.begin() + static_cast<std::ptrdiff_t>(start));
    }
    return db(rms(s, total / 2) * std::numbers::sqrt2 / 0.1);
}

// Fração da energia acima de 6 kHz num trecho: com um seno de 220 Hz na
// entrada, só degraus e estalos chegam lá.
double highBandShareDb(const std::vector<float>& s, double rate)
{
    // Passa-alta de segunda ordem (duas seções de um polo) em 6 kHz.
    const double a = std::exp(-2.0 * std::numbers::pi * 6000.0 / rate);
    double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0, high = 0.0, total = 0.0;
    for (float sample : s)
    {
        const double first = a * (y1 + sample - x1);
        x1 = sample;
        y1 = first;
        const double second = a * (y2 + first - x2);
        x2 = first;
        y2 = second;
        high += second * second;
        total += static_cast<double>(sample) * sample;
    }
    return 10.0 * std::log10(std::max(high, 1e-30) / std::max(total, 1e-30));
}

// Seno de 220 Hz com o pedal movido a cada bloco de 128 por `position`.
template <typename Position>
std::vector<float> sweep(const GearLibrary& library, double rate, double seconds, Position position)
{
    ModuleChain chain;
    wah(chain, library, position(0.0), 9.0f);
    chain.prepare(rate, 128);
    chain.reset();
    std::vector<float> out;
    const auto total = static_cast<std::size_t>(rate * seconds);
    for (std::size_t start = 0; start < total; start += 128)
    {
        chain.moduleAt(0).findParameter("position")->setValue(position(static_cast<double>(start) / rate));
        std::vector<float> block(128);
        for (std::size_t i = 0; i < block.size(); ++i)
            block[i] = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * 220.0 * static_cast<double>(start + i) / rate));
        chain.process(block);
        out.insert(out.end(), block.begin(), block.end());
    }
    return out;
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 3) throw std::runtime_error("uso: ibifx_wah_audit <pasta-nova> <di-mono.wav>");
        GearLibrary library;
        library.scanImpulseResponses("irs");
        if (library.find("cab.factory.brit-4x12") == nullptr)
            throw std::runtime_error("execute da raiz do projeto para encontrar a IR Factory");
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        const WavFile di = wav::read(argv[2]);
        if (di.channelCount() != 1) throw std::runtime_error("use uma DI mono");

        std::vector<double> grid;
        for (double f = 100.0; f <= 8000.0; f *= std::pow(2.0, 1.0 / 48.0)) grid.push_back(f);

        std::ofstream peaks(directory / "pico.csv");
        peaks << "taxa,depth_db,posicao,centro_nominal_hz,pico_hz,ganho_pico_db,largura_3db_oitavas,ganho_100hz_db\n"
              << std::fixed << std::setprecision(2);
        for (double rate : {44100.0, 48000.0, 96000.0})
            for (float depth : {6.0f, 9.0f, 12.0f})
                for (int step = 0; step <= 10; ++step)
                {
                    if (rate != 48000.0 && depth != 9.0f) continue;
                    const float position = static_cast<float>(step) / 10.0f;
                    ModuleChain chain;
    wah(chain, library, position, depth);
                    std::vector<double> response;
                    for (double f : grid) response.push_back(toneGainDb(chain, rate, f));
                    const auto top = std::max_element(response.begin(), response.end());
                    const auto index = static_cast<std::size_t>(top - response.begin());
                    std::size_t low = index, high = index;
                    while (low > 0 && response[low - 1] > *top - 3.0) --low;
                    while (high + 1 < response.size() && response[high + 1] > *top - 3.0) ++high;
                    const double nominal = 350.0 * std::pow(2200.0 / 350.0, position);
                    peaks << rate << ',' << depth << ',' << position << ',' << nominal << ',' << grid[index] << ','
                          << *top << ',' << std::log2(grid[high] / grid[low]) << ',' << response.front() << '\n';
                }

        // Nível da DI em cada posição, relativo à DI seca.
        std::ofstream levels(directory / "nivel-di.csv");
        levels << "posicao,rms_relativo_db\n" << std::fixed << std::setprecision(2);
        const double dry = rms(di.channels.front());
        for (int step = 0; step <= 4; ++step)
        {
            const float position = static_cast<float>(step) / 4.0f;
            ModuleChain chain;
    wah(chain, library, position, 9.0f);
            const auto out = offline::processFile(di, chain, 128).channels.front();
            levels << position << ',' << db(rms(out) / dry) << '\n';
        }

        // Transições: varredura suave a 5 Hz, a mesma em degraus de CC e
        // saltos instantâneos entre calcanhar e ponta a cada 100 ms.
        std::ofstream moves(directory / "transicoes.csv");
        moves << "movimento,energia_acima_6khz_db\n" << std::fixed << std::setprecision(2);
        const double rate = 48000.0;
        const auto smooth = [](double t) { return 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * 5.0 * t); };
        moves << "parado-no-meio," << highBandShareDb(sweep(library, rate, 2.0, [](double) { return 0.5f; }), rate) << '\n';
        moves << "varredura-5hz," << highBandShareDb(sweep(library, rate, 2.0, [&](double t) { return static_cast<float>(smooth(t)); }), rate) << '\n';
        moves << "varredura-5hz-cc," << highBandShareDb(sweep(library, rate, 2.0, [&](double t) {
                     return static_cast<float>(std::round(127.0 * smooth(t)) / 127.0); }), rate) << '\n';
        moves << "saltos-100ms," << highBandShareDb(sweep(library, rate, 2.0, [](double t) {
                     return static_cast<int>(t * 10.0) % 2 == 0 ? 0.0f : 1.0f; }), rate) << '\n';

        // Escuta: DI com o pedal balançando a 2 Hz, em American Clean e Brit 4x12.
        Preset rig = library.buildSignalChain({"stomp.chrome-wah", "amp.american-clean", "cab.factory.brit-4x12"}, "wah");
        ModuleChain chain;
        preset::apply(rig, chain);
        chain.prepare(di.sampleRate, 128);
        chain.reset();
        WavFile out{{{}}, di.sampleRate};
        const auto& source = di.channels.front();
        for (std::size_t start = 0; start < source.size(); start += 128)
        {
            const double t = static_cast<double>(start) / di.sampleRate;
            chain.moduleAt(0).findParameter("position")->setValue(
                static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * 2.0 * t)));
            std::vector<float> block(source.begin() + static_cast<std::ptrdiff_t>(start),
                                     source.begin() + static_cast<std::ptrdiff_t>(std::min(start + 128, source.size())));
            chain.process(block);
            out.channels.front().insert(out.channels.front().end(), block.begin(), block.end());
        }
        double maximum = 1.0;
        for (float x : out.channels.front()) maximum = std::max(maximum, std::abs(static_cast<double>(x)));
        for (float& x : out.channels.front()) x = static_cast<float>(x / maximum);
        wav::write((directory / "balanco-2hz-american-clean.wav").string(), out);
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
