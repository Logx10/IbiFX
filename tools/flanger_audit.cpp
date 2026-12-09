// Auditoria do Silver Siren: faixa de atraso pela posição do primeiro vale
// do pente, ressonância com Color e estabilidade nos ajustes extremos.
//
//   ibifx_flanger_audit <pasta-nova> <di-mono.wav>
//
// Os vales são medidos como caixa-preta: ruído branco na entrada e a razão
// entre os espectros de saída e entrada em janelas de Hann de 2048 amostras
// a cada 10 ms.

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
constexpr std::size_t kWindow = 2048;
constexpr std::size_t kHop = 480;

float gRange = 0.7f;

void configure(ModuleChain& chain, const GearLibrary& library, float rate, float color)
{
    preset::apply(library.buildSignalChain({"stomp.silver-siren"}, "Silver Siren"), chain);
    chain.moduleAt(0).findParameter("rate")->setValue(rate);
    chain.moduleAt(0).findParameter("range")->setValue(gRange);
    chain.moduleAt(0).findParameter("color")->setValue(color);
}

struct Frame
{
    double time = 0.0;
    double lowNotch = 0.0, highNotch = 0.0;
    double peakDb = -200.0, deepestDb = 0.0;
};

std::vector<Frame> track(const GearLibrary& library, float rate, float feedback, double seconds)
{
    // O LFO parte da mesma fase a cada reset: a média de várias realizações
    // de ruído na mesma janela de tempo limpa a estimativa da resposta.
    constexpr int kRuns = 24;
    const auto total = static_cast<std::size_t>(seconds * kRate);
    const auto first = static_cast<std::size_t>(0.5 * kRate);
    const std::size_t frameCount = total > first + kWindow ? (total - first - kWindow) / kHop : 0;
    std::vector<std::vector<double>> num(frameCount, std::vector<double>(kWindow / 2, 0.0));
    std::vector<std::vector<double>> den = num;
    Fft fft;
    fft.prepare(kWindow);
    std::uint32_t seed = 7;
    for (int run = 0; run < kRuns; ++run)
    {
        std::vector<float> input(total);
        for (float& x : input)
        {
            seed = seed * 1664525u + 1013904223u;
            x = 0.1f * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
        }
        ModuleChain chain;
        configure(chain, library, rate, feedback);
        WavFile file;
        file.sampleRate = kRate;
        file.channels.push_back(input);
        const auto output = offline::processFile(file, chain, 128).channels.front();
        for (std::size_t f = 0; f < frameCount; ++f)
        {
            const std::size_t start = first + f * kHop;
            std::vector<Fft::Complex> x(kWindow), y(kWindow);
            for (std::size_t i = 0; i < kWindow; ++i)
            {
                const float w = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / kWindow));
                x[i] = w * input[start + i];
                y[i] = w * output[start + i];
            }
            fft.forward(x);
            fft.forward(y);
            for (std::size_t k = 0; k < kWindow / 2; ++k)
            {
                num[f][k] += std::norm(y[k]);
                den[f][k] += std::norm(x[k]);
            }
        }
    }

    std::vector<Frame> frames;
    const double binHz = kRate / static_cast<double>(kWindow);
    const auto low = static_cast<std::size_t>(30.0 / binHz) + 1;
    const auto high = static_cast<std::size_t>(8000.0 / binHz);
    for (std::size_t f = 0; f < frameCount; ++f)
    {
        std::vector<double> response(kWindow / 2, 0.0);
        for (std::size_t k = 1; k < kWindow / 2; ++k)
            response[k] = 10.0 * std::log10(std::max(num[f][k], 1e-30) / std::max(den[f][k], 1e-30));
        Frame frame;
        frame.time = static_cast<double>(first + f * kHop + kWindow / 2) / kRate;
        std::vector<std::pair<double, std::size_t>> minima;
        for (std::size_t k = low; k < high; ++k)
        {
            frame.peakDb = std::max(frame.peakDb, response[k]);
            if (response[k] < response[k - 1] && response[k] <= response[k + 1] && response[k] < -3.0)
                minima.push_back({response[k], k});
        }
        // No pente, o primeiro vale fica em 1/(2·atraso) e o segundo no triplo.
        if (minima.size() < 2) continue;
        frame.lowNotch = static_cast<double>(minima[0].second) * binHz;
        frame.highNotch = static_cast<double>(minima[1].second) * binHz;
        double deepest = 0.0;
        for (const auto& m : minima) deepest = std::min(deepest, m.first);
        frame.deepestDb = deepest;
        frames.push_back(frame);
    }
    return frames;
}

// Período pelos cruzamentos ascendentes da trajetória do vale grave, em
// oitavas, pela média.
double period(const std::vector<Frame>& frames)
{
    std::vector<double> v;
    for (const Frame& f : frames) v.push_back(std::log2(f.lowNotch));
    double mean = 0.0;
    for (double x : v) mean += x;
    mean /= static_cast<double>(v.size());
    // Histerese de 0,3 oitava: a quantização dos bins não conta cruzamento duplo.
    std::vector<double> crossings;
    bool armed = false;
    for (std::size_t i = 1; i < v.size(); ++i)
    {
        if (v[i] < mean - 0.3) armed = true;
        if (armed && v[i - 1] < mean && v[i] >= mean)
        {
            const double fraction = (mean - v[i - 1]) / (v[i] - v[i - 1]);
            crossings.push_back(frames[i - 1].time + fraction * (frames[i].time - frames[i - 1].time));
            armed = false;
        }
    }
    if (crossings.size() < 2) return 0.0;
    return (crossings.back() - crossings.front()) / static_cast<double>(crossings.size() - 1);
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 3) throw std::runtime_error("uso: ibifx_flanger_audit <pasta-nova> <di-mono.wav>");
        const GearLibrary library;
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        const WavFile di = wav::read(argv[2]);

        // Faixa de atraso: primeiro vale em 1/(2·atraso), em Range 0, 0,7 e 1.
        std::ofstream delays(directory / "atraso.csv");
        delays << "range,vale_min_hz,vale_max_hz,atraso_min_ms,atraso_max_ms,segundo_sobre_primeiro,periodo_s,atraso_max_pelo_segundo_vale_ms\n"
               << std::fixed << std::setprecision(3);
        for (float range : {0.0f, 0.7f, 1.0f})
        {
            gRange = range;
            const auto frames = track(library, 0.3f, 0.0f, 0.5 + 2.0 / 0.3);
            double low = 1e9, high = 0.0, ratio = 0.0, secondLow = 1e9;
            for (const Frame& f : frames)
            {
                secondLow = std::min(secondLow, f.highNotch);
                low = std::min(low, f.lowNotch);
                high = std::max(high, f.lowNotch);
                ratio += f.highNotch / f.lowNotch;
            }
            delays << range << ',' << low << ',' << high << ',' << 1000.0 / (2.0 * high) << ','
                   << 1000.0 / (2.0 * low) << ',' << ratio / static_cast<double>(frames.size()) << ','
                   << (range > 0.0f ? period(frames) : 0.0) << ',' << 1500.0 / secondLow << '\n';
        }

        // Color: maior ganho, vale mais fundo e nível da DI, com Range padrão.
        gRange = 0.7f;
        std::ofstream colors(directory / "color.csv");
        colors << "color,maior_ganho_db,vale_mais_fundo_db,rms_di_relativo_db,pico_di_dbfs\n" << std::fixed << std::setprecision(2);
        double dry = 0.0;
        for (float x : di.channels.front()) dry += static_cast<double>(x) * x;
        for (float color : {0.0f, 0.5f, 0.9f})
        {
            const auto frames = track(library, 0.3f, color, 0.5 + 1.0 / 0.3);
            double peak = -200.0, deepest = 0.0;
            for (const Frame& f : frames)
            {
                peak = std::max(peak, f.peakDb);
                deepest = std::min(deepest, f.deepestDb);
            }
            ModuleChain chain;
            configure(chain, library, 0.3f, color);
            const auto out = offline::processFile(di, chain, 128).channels.front();
            double wet = 0.0, top = 0.0;
            for (float x : out)
            {
                wet += static_cast<double>(x) * x;
                top = std::max(top, std::abs(static_cast<double>(x)));
            }
            colors << color << ',' << peak << ',' << deepest << ',' << 10.0 * std::log10(wet / dry) << ','
                   << 20.0 * std::log10(top) << '\n';
        }

        // Ressonância por faixa com Range 0 (atraso fixo de 0,8 ms): maior
        // ganho dos picos do pente entre 1 e 4 kHz e entre 14 e 20 kHz, pela
        // resposta ao impulso. Sem filtros de BBD os picos teriam o mesmo
        // ganho em todo o espectro.
        std::ofstream bands(directory / "ressonancia-por-faixa.csv");
        bands << "color,pico_1_4khz_db,pico_14_20khz_db\n" << std::fixed << std::setprecision(2);
        for (float color : {0.0f, 0.5f, 0.9f})
        {
            gRange = 0.0f;
            ModuleChain chain;
            configure(chain, library, 0.3f, color);
            WavFile input;
            input.sampleRate = kRate;
            constexpr std::size_t length = 32768;
            auto& x = input.channels.emplace_back(length, 0.0f);
            x[0] = 1.0f;
            const auto y = offline::processFile(input, chain, 128).channels.front();
            Fft fft;
            fft.prepare(length);
            std::vector<Fft::Complex> spectrum(y.begin(), y.end());
            fft.forward(spectrum);
            const auto peak = [&](double low, double high) {
                double best = 0.0;
                for (auto b = static_cast<std::size_t>(low * length / kRate); b < static_cast<std::size_t>(high * length / kRate); ++b)
                    best = std::max(best, static_cast<double>(std::abs(spectrum[b])));
                return 20.0 * std::log10(best);
            };
            bands << color << ',' << peak(1000.0, 4000.0) << ',' << peak(14000.0, 20000.0) << '\n';
        }

        // Estabilidade: Color, Range e Rate no máximo, rajadas de ruído forte.
        std::ofstream stress(directory / "estabilidade.csv");
        stress << "teste,pico_saida,finito\n" << std::fixed << std::setprecision(3);
        {
            gRange = 1.0f;
            ModuleChain chain;
            configure(chain, library, 10.0f, 0.9f);
            chain.prepare(kRate, 128);
            std::uint32_t seed = 3;
            double top = 0.0;
            bool finite = true;
            for (int block = 0; block < 3750; ++block)
            {
                std::vector<float> samples(128);
                const float gain = block % 375 < 40 ? 1.0f : 0.0f;
                for (float& x : samples)
                {
                    seed = seed * 1664525u + 1013904223u;
                    x = gain * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
                }
                chain.process(samples);
                for (float x : samples)
                {
                    finite = finite && std::isfinite(x);
                    top = std::max(top, std::abs(static_cast<double>(x)));
                }
            }
            stress << "extremos-com-rajadas," << top << ',' << (finite ? "sim" : "nao") << '\n';
        }
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
