// Auditoria do Ensemble Chorus e do Blue Chorus: atraso e desafinação ao
// longo do LFO, nível com DI e comparação entre os dois pedais.
//
//   ibifx_chorus_audit <pasta-nova> <di-mono.wav>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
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

struct Settings
{
    float rate = 0.0f, depth = 0.0f, mix = 0.0f;
};

Settings defaults(const GearLibrary& library, const char* id)
{
    Settings s;
    for (const auto& [name, value] : library.find(id)->modules.front().parameters)
    {
        if (name == "rate") s.rate = value;
        if (name == "depth") s.depth = value;
        if (name == "mix") s.mix = value;
    }
    return s;
}

std::vector<float> render(const GearLibrary& library, const char* id, const Settings& s, const WavFile& input)
{
    ModuleChain chain;
    preset::apply(library.buildSignalChain({id}, id), chain);
    chain.moduleAt(0).findParameter("rate")->setValue(s.rate);
    chain.moduleAt(0).findParameter("depth")->setValue(s.depth);
    chain.moduleAt(0).findParameter("mix")->setValue(s.mix);
    return offline::processFile(input, chain, 128).channels.front();
}

// Impulsos a cada 10 ms com mix 1: o pico de cada um mostra o atraso, com
// interpolação parabólica entre amostras.
std::vector<double> delayTrace(const GearLibrary& library, const char* id, Settings s, double seconds)
{
    s.mix = 1.0f;
    const auto spacing = static_cast<std::size_t>(0.010 * kRate);
    WavFile input;
    input.sampleRate = kRate;
    auto& x = input.channels.emplace_back(static_cast<std::size_t>(seconds * kRate), 0.0f);
    for (std::size_t i = 0; i < x.size(); i += spacing) x[i] = 1.0f;
    const auto y = render(library, id, s, input);
    std::vector<double> delays;
    for (std::size_t start = 0; start + spacing <= y.size(); start += spacing)
    {
        std::size_t best = start + 1;
        for (std::size_t i = start + 1; i + 1 < start + spacing; ++i)
            if (y[i] > y[best]) best = i;
        const double a = y[best - 1], b = y[best], c = y[best + 1];
        const double offset = (a - 2.0 * b + c) != 0.0 ? 0.5 * (a - c) / (a - 2.0 * b + c) : 0.0;
        delays.push_back((static_cast<double>(best - start) + offset) / kRate * 1000.0);
    }
    return delays;
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 3) throw std::runtime_error("uso: ibifx_chorus_audit <pasta-nova> <di-mono.wav>");
        const GearLibrary library;
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        const WavFile di = wav::read(argv[2]);

        std::ofstream sweep(directory / "atraso.csv");
        sweep << "pedal,rate_hz,depth,atraso_min_ms,atraso_max_ms,desafinacao_max_cents,rms_di_relativo_db\n"
              << std::fixed << std::setprecision(3);
        double dry = 0.0;
        for (float x : di.channels.front()) dry += static_cast<double>(x) * x;
        for (const char* id : {"stomp.ensemble-chorus", "stomp.blue-chorus"})
        {
            const Settings s = defaults(library, id);
            const auto trace = delayTrace(library, id, s, 1.0 / s.rate + 0.1);
            double slope = 0.0;
            for (std::size_t i = 1; i < trace.size(); ++i)
                slope = std::max(slope, std::abs(trace[i] - trace[i - 1]) / 10.0); // ms por ms
            const auto out = render(library, id, s, di);
            double wet = 0.0;
            for (float x : out) wet += static_cast<double>(x) * x;
            sweep << id << ',' << s.rate << ',' << s.depth << ',' << *std::min_element(trace.begin(), trace.end()) << ','
                  << *std::max_element(trace.begin(), trace.end()) << ',' << 1200.0 * std::log2(1.0 + slope) << ','
                  << 10.0 * std::log10(wet / dry) << '\n';
        }

        // Com os mesmos controles, os dois pedais produzem o mesmo áudio.
        std::ofstream same(directory / "comparacao.csv");
        same << "ajuste,maior_diferenca_entre_pedais\n" << std::scientific << std::setprecision(3);
        const Settings blue = defaults(library, "stomp.blue-chorus");
        const auto a = render(library, "stomp.ensemble-chorus", blue, di);
        const auto b = render(library, "stomp.blue-chorus", blue, di);
        double difference = 0.0;
        for (std::size_t i = 0; i < a.size(); ++i) difference = std::max(difference, std::abs(static_cast<double>(a[i] - b[i])));
        same << "ensemble-com-ajustes-do-blue," << difference << '\n';

        WavFile out{{{}}, di.sampleRate};
        for (const char* id : {"stomp.ensemble-chorus", "stomp.blue-chorus"})
        {
            const auto y = render(library, id, defaults(library, id), di);
            if (!out.channels.front().empty()) out.channels.front().insert(out.channels.front().end(), 24000, 0.0f);
            out.channels.front().insert(out.channels.front().end(), y.begin(), y.end());
        }
        wav::write((directory / "ensemble-depois-blue.wav").string(), out);
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
