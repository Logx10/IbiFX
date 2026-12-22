// Auditoria do Rotovibe: vales e velocidade no modo Chorus ao longo da
// prancha, desafinação no modo Vibrato e nível da DI nos dois modos.
//
//   ibifx_rotovibe_audit <pasta-nova> <di-mono.wav>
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

float gIntensity = 0.7f;

// "rate" é a posição da prancha e "mode" é 0 (Chorus) ou 1 (Vibrato).
void configure(ModuleChain& chain, const GearLibrary& library, float position, float mode)
{
    preset::apply(library.buildSignalChain({"stomp.rotovibe"}, "Rotovibe"), chain);
    chain.moduleAt(0).findParameter("position")->setValue(position);
    chain.moduleAt(0).findParameter("intensity")->setValue(gIntensity);
    chain.moduleAt(0).findParameter("mode")->setValue(mode);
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
            if (response[k] < response[k - 1] && response[k] <= response[k + 1] && response[k] < -6.0)
                minima.push_back({response[k], k});
        }
        std::sort(minima.begin(), minima.end());
        if (minima.empty()) continue;
        // O segundo vale fica a mais de uma oitava do primeiro.
        const double a = static_cast<double>(minima[0].second) * binHz;
        double b = 0.0;
        for (std::size_t i = 1; i < minima.size() && b == 0.0; ++i)
        {
            const double candidate = static_cast<double>(minima[i].second) * binHz;
            if (std::abs(std::log2(candidate / a)) > 1.0) b = candidate;
        }
        if (b == 0.0) continue;
        frame.lowNotch = std::min(a, b);
        frame.highNotch = std::max(a, b);
        frame.deepestDb = minima[0].first;
        frames.push_back(frame);
    }
    return frames;
}

// Desafinação máxima de um seno de 1 kHz no modo Vibrato: fase demodulada
// em janelas de um período, derivada e convertida para cents.
double vibratoCents(const GearLibrary& library, float position, double seconds, double* periodOut = nullptr)
{
    WavFile input;
    input.sampleRate = kRate;
    auto& x = input.channels.emplace_back(static_cast<std::size_t>(seconds * kRate));
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * 1000.0 * static_cast<double>(i) / kRate));
    ModuleChain chain;
    configure(chain, library, position, 1.0f);
    const auto y = offline::processFile(input, chain, 128).channels.front();
    const std::size_t period = 48;
    double previous = 0.0, worst = 0.0;
    bool first = true;
    std::vector<std::pair<double, double>> track;
    for (std::size_t start = static_cast<std::size_t>(0.5 * kRate); start + period < y.size(); start += period)
    {
        std::complex<double> sum{};
        for (std::size_t i = start; i < start + period; ++i)
            sum += static_cast<double>(y[i]) * std::polar(1.0, -2.0 * std::numbers::pi * 1000.0 * static_cast<double>(i) / kRate);
        const double phase = std::arg(sum);
        if (!first)
        {
            double step = phase - previous;
            while (step > std::numbers::pi) step -= 2.0 * std::numbers::pi;
            while (step < -std::numbers::pi) step += 2.0 * std::numbers::pi;
            const double hz = step / (2.0 * std::numbers::pi) * kRate / static_cast<double>(period);
            worst = std::max(worst, std::abs(1200.0 * std::log2(1.0 + hz / 1000.0)));
            track.push_back({static_cast<double>(start) / kRate, hz});
        }
        previous = phase;
        first = false;
    }
    if (periodOut != nullptr)
    {
        // Período pelos cruzamentos ascendentes do desvio de frequência,
        // com histerese de 20% do maior desvio.
        double top = 0.0;
        for (const auto& [t, hz] : track) top = std::max(top, std::abs(hz));
        std::vector<double> crossings;
        bool armed = false;
        for (std::size_t i = 1; i < track.size(); ++i)
        {
            if (track[i].second < -0.2 * top) armed = true;
            if (armed && track[i - 1].second < 0.0 && track[i].second >= 0.0)
            {
                crossings.push_back(track[i].first);
                armed = false;
            }
        }
        *periodOut = crossings.size() >= 2
            ? (crossings.back() - crossings.front()) / static_cast<double>(crossings.size() - 1) : 0.0;
    }
    return worst;
}

}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 3) throw std::runtime_error("uso: ibifx_rotovibe_audit <pasta-nova> <di-mono.wav>");
        const GearLibrary library;
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        const WavFile di = wav::read(argv[2]);

        std::ofstream treadle(directory / "prancha.csv");
        treadle << "prancha,periodo_s,frequencia_hz,vale_grave_min_hz,vale_grave_max_hz,vale_agudo_min_hz,vale_agudo_max_hz,"
                   "vibrato_cents\n" << std::fixed << std::setprecision(3);
        for (float position : {0.0f, 0.35f, 1.0f})
        {
            const auto frames = track(library, position, 0.0f, 12.0);
            double lowMin = 1e9, lowMax = 0.0, highMin = 1e9, highMax = 0.0;
            for (const Frame& f : frames)
            {
                lowMin = std::min(lowMin, f.lowNotch);
                lowMax = std::max(lowMax, f.lowNotch);
                highMin = std::min(highMin, f.highNotch);
                highMax = std::max(highMax, f.highNotch);
            }
            double p = 0.0;
            const double cents = vibratoCents(library, position, 12.0, &p);
            treadle << position << ',' << p << ',' << (p > 0.0 ? 1.0 / p : 0.0) << ',' << lowMin << ',' << lowMax << ','
                    << highMin << ',' << highMax << ',' << cents << '\n';
        }

        std::ofstream intensity(directory / "intensity.csv");
        intensity << "intensity,vale_grave_min_hz,vale_grave_max_hz,vibrato_cents\n" << std::fixed << std::setprecision(3);
        for (float amount : {0.3f, 0.7f, 1.0f})
        {
            gIntensity = amount;
            const auto frames = track(library, 0.35f, 0.0f, 6.0);
            double lowMin = 1e9, lowMax = 0.0;
            for (const Frame& f : frames)
            {
                lowMin = std::min(lowMin, f.lowNotch);
                lowMax = std::max(lowMax, f.lowNotch);
            }
            intensity << amount << ',' << lowMin << ',' << lowMax << ',' << vibratoCents(library, 0.35f, 6.0) << '\n';
        }
        gIntensity = 0.7f;

        std::ofstream levels(directory / "nivel-di.csv");
        levels << "modo,rms_relativo_db\n" << std::fixed << std::setprecision(2);
        double dry = 0.0;
        for (float x : di.channels.front()) dry += static_cast<double>(x) * x;
        WavFile both{{{}}, di.sampleRate};
        for (float mode : {0.0f, 1.0f})
        {
            ModuleChain chain;
            configure(chain, library, 0.35f, mode);
            const auto out = offline::processFile(di, chain, 128).channels.front();
            double wet = 0.0;
            for (float x : out) wet += static_cast<double>(x) * x;
            levels << (mode < 0.5f ? "chorus" : "vibrato") << ',' << 10.0 * std::log10(wet / dry) << '\n';
            if (!both.channels.front().empty()) both.channels.front().insert(both.channels.front().end(), 24000, 0.0f);
            both.channels.front().insert(both.channels.front().end(), out.begin(), out.end());
        }
        wav::write((directory / "chorus-depois-vibrato.wav").string(), both);
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
