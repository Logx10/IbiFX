// Auditoria do Analog Echo: tempo, nível e largura de banda de cada
// repetição, e o que acontece ao girar Time com a cauda soando. Compara a
// receita anterior (Delay digital) com a atual.
//
//   ibifx_echo_audit <pasta-nova>

#include <algorithm>
#include <cmath>
#include <complex>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include "Fft.h"
#include "GearLibrary.h"
#include "ModuleChain.h"
#include "Serialization.h"
#include "WavFile.h"
#include "offline.h"

namespace
{
namespace fs = std::filesystem;
constexpr double kRate = 48000.0;

void configure(ModuleChain& chain, const GearLibrary& library, bool historical, float time, float feedback, float mix)
{
    Preset recipe = library.buildSignalChain({"stomp.analog-echo"}, "Analog Echo");
    if (historical) recipe.modules.front().type = "Delay";
    preset::apply(recipe, chain);
    chain.moduleAt(0).findParameter("time")->setValue(time);
    chain.moduleAt(0).findParameter("feedback")->setValue(feedback);
    chain.moduleAt(0).findParameter("mix")->setValue(mix);
}

// Energia acima de 6 kHz relativa à total num trecho: só degraus chegam lá
// com um tom de 220 Hz.
double highShareDb(const std::vector<float>& s, std::size_t begin, std::size_t end)
{
    const double a = std::exp(-2.0 * std::numbers::pi * 6000.0 / kRate);
    double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0, high = 0.0, total = 0.0;
    for (std::size_t i = begin; i < end; ++i)
    {
        const double first = a * (y1 + s[i] - x1);
        x1 = s[i];
        y1 = first;
        const double second = a * (y2 + first - x2);
        x2 = first;
        y2 = second;
        high += second * second;
        total += static_cast<double>(s[i]) * s[i];
    }
    return 10.0 * std::log10(std::max(high, 1e-30) / std::max(total, 1e-30));
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2) throw std::runtime_error("uso: ibifx_echo_audit <pasta-nova>");
        const GearLibrary library;
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");

        std::ofstream repeats(directory / "repeticoes.csv");
        repeats << "receita,repeticao,tempo_ms,nivel_relativo_db,banda_3db_hz\n" << std::fixed << std::setprecision(2);
        constexpr float time = 0.32f, feedback = 0.38f;
        for (bool historical : {true, false})
        {
            ModuleChain chain;
            configure(chain, library, historical, time, feedback, 1.0f);
            WavFile input;
            input.sampleRate = kRate;
            auto& x = input.channels.emplace_back(static_cast<std::size_t>(1.8 * kRate), 0.0f);
            x[0] = 0.5f;
            const auto y = offline::processFile(input, chain, 128).channels.front();
            Fft fft;
            constexpr std::size_t window = 4096;
            fft.prepare(window);
            double firstEnergy = 0.0;
            for (int k = 1; k <= 4; ++k)
            {
                const auto center = static_cast<std::size_t>(k * time * kRate);
                std::size_t peak = center - 2000;
                for (std::size_t i = center - 2000; i < center + 2000; ++i)
                    if (std::abs(y[i]) > std::abs(y[peak])) peak = i;
                std::vector<Fft::Complex> spectrum(window);
                double energy = 0.0;
                for (std::size_t i = 0; i < window; ++i)
                {
                    const float v = y[center - window / 2 + i];
                    spectrum[i] = v;
                    energy += static_cast<double>(v) * v;
                }
                fft.forward(spectrum);
                const double binHz = kRate / window;
                double reference = 0.0;
                int count = 0;
                for (std::size_t b = static_cast<std::size_t>(100.0 / binHz); b < static_cast<std::size_t>(300.0 / binHz); ++b)
                {
                    reference += std::abs(spectrum[b]);
                    ++count;
                }
                reference /= count;
                double band = 0.0;
                for (std::size_t b = static_cast<std::size_t>(300.0 / binHz); b < window / 2; ++b)
                    if (std::abs(spectrum[b]) < reference / std::numbers::sqrt2)
                    {
                        band = static_cast<double>(b) * binHz;
                        break;
                    }
                if (k == 1) firstEnergy = energy;
                repeats << (historical ? "anterior" : "revisado") << ',' << k << ','
                        << static_cast<double>(peak) / kRate * 1000.0 << ',' << 10.0 * std::log10(energy / firstEnergy) << ','
                        << band << '\n';
            }
        }

        // Tom de 220 Hz por 0,5 s; em 0,8 s o Time passa de 0,32 para 0,2537 s,
        // meio ciclo de defasagem entre as duas leituras.
        std::ofstream moves(directory / "time-na-cauda.csv");
        moves << "receita,variacao_antes,salto_na_troca,agudos_na_troca_db\n" << std::fixed << std::setprecision(4);
        for (bool historical : {true, false})
        {
            ModuleChain chain;
            configure(chain, library, historical, time, feedback, 0.5f);
            chain.prepare(kRate, 128);
            double before = 0.0, after = 0.0, previous = 0.0;
            WavFile out{{{}}, kRate};
            for (int block = 0; block < 1125; ++block)
            {
                if (block == 300) chain.moduleAt(0).findParameter("time")->setValue(0.2537f);
                std::vector<float> samples(128);
                for (std::size_t i = 0; i < samples.size(); ++i)
                {
                    const double t = static_cast<double>(block * 128 + static_cast<int>(i)) / kRate;
                    samples[i] = t < 0.5 ? static_cast<float>(0.3 * std::sin(2.0 * std::numbers::pi * 220.0 * t)) : 0.0f;
                }
                chain.process(samples);
                for (float s : samples)
                {
                    const double jump = std::abs(s - previous);
                    if (block >= 150 && block < 300) before = std::max(before, jump);
                    if (block >= 300) after = std::max(after, jump);
                    previous = s;
                }
                out.channels.front().insert(out.channels.front().end(), samples.begin(), samples.end());
            }
            // Salto entre a última amostra antes da troca e a primeira depois,
            // contra a variação entre as duas amostras anteriores.
            const auto& o = out.channels.front();
            (void)before;
            (void)after;
            moves << (historical ? "anterior" : "revisado") << ',' << std::abs(o[38399] - o[38398]) << ','
                  << std::abs(o[38400] - o[38399]) << ',' << highShareDb(o, 37200, 39600) << '\n';
            wav::write((directory / (std::string(historical ? "anterior" : "revisado") + "-time-na-cauda.wav")).string(), out);
        }
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
