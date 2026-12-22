// Auditoria do Orange Swirl: posição dos dois vales ao longo do LFO,
// velocidade, ressonância e nível com Feedback.
//
//   ibifx_phaser_audit <pasta-nova> <di-mono.wav>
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

void configure(ModuleChain& chain, const GearLibrary& library, float rate, float feedback)
{
    preset::apply(library.buildSignalChain({"stomp.orange-swirl"}, "Orange Swirl"), chain);
    chain.moduleAt(0).findParameter("rate")->setValue(rate);
    chain.moduleAt(0).findParameter("feedback")->setValue(feedback);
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

double percentile(std::vector<double> values, double p)
{
    std::sort(values.begin(), values.end());
    return values[static_cast<std::size_t>(p * static_cast<double>(values.size() - 1))];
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
        if (argc != 3) throw std::runtime_error("uso: ibifx_phaser_audit <pasta-nova> <di-mono.wav>");
        const GearLibrary library;
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        const WavFile di = wav::read(argv[2]);

        const auto defaults = library.find("stomp.orange-swirl")->modules.front().parameters;
        float defaultRate = 0.5f, defaultFeedback = 0.0f;
        for (const auto& [id, value] : defaults)
        {
            if (id == "rate") defaultRate = value;
            if (id == "feedback") defaultFeedback = value;
        }

        // Trajetória dos vales em dois períodos do LFO no Speed padrão.
        const auto frames = track(library, defaultRate, defaultFeedback, 0.5 + 2.0 / defaultRate);
        std::ofstream trajectory(directory / "vales-no-tempo.csv");
        trajectory << "tempo_s,vale_grave_hz,vale_agudo_hz\n" << std::fixed << std::setprecision(1);
        std::vector<double> low, high;
        for (const Frame& f : frames)
        {
            trajectory << f.time << ',' << f.lowNotch << ',' << f.highNotch << '\n';
            low.push_back(f.lowNotch);
            high.push_back(f.highNotch);
        }
        std::ofstream summary(directory / "vales-resumo.csv");
        summary << "vale,minimo_hz,p25_hz,mediana_hz,p75_hz,maximo_hz\n" << std::fixed << std::setprecision(0);
        for (const auto* values : {&low, &high})
            summary << (values == &low ? "grave" : "agudo") << ',' << percentile(*values, 0.0) << ','
                    << percentile(*values, 0.25) << ',' << percentile(*values, 0.5) << ','
                    << percentile(*values, 0.75) << ',' << percentile(*values, 1.0) << '\n';

        // Speed: período medido nos extremos e no padrão.
        std::ofstream speeds(directory / "velocidade.csv");
        speeds << "speed,periodo_medido_s,frequencia_medida_hz\n" << std::fixed << std::setprecision(3);
        const auto* model = library.find("stomp.orange-swirl");
        float minimum = 0.1f, maximum = 8.0f;
        ModuleChain probe;
        configure(probe, library, defaultRate, defaultFeedback);
        if (const auto* p = probe.moduleAt(0).findParameter("rate"))
        {
            minimum = p->minValue();
            maximum = p->maxValue();
        }
        (void)model;
        for (float speed : {minimum, defaultRate, maximum})
        {
            const double seconds = std::min(32.0, 0.5 + 3.0 / std::max(0.05f, speed));
            const double measured = period(track(library, speed, defaultFeedback, seconds));
            speeds << speed << ',' << measured << ',' << 1.0 / measured << '\n';
        }

        // Feedback: maior ganho entre os vales, vale mais fundo e nível da DI.
        std::ofstream feedback(directory / "feedback.csv");
        feedback << "feedback,maior_ganho_db,vale_mais_fundo_db,rms_di_relativo_db\n" << std::fixed << std::setprecision(2);
        float maxFeedback = 0.7f;
        if (const auto* p = probe.moduleAt(0).findParameter("feedback")) maxFeedback = p->maxValue();
        double dry = 0.0;
        for (float x : di.channels.front()) dry += static_cast<double>(x) * x;
        for (float amount : {0.0f, 0.5f * maxFeedback, 0.417f, maxFeedback})
        {
            const auto fb = track(library, defaultRate, amount, 0.5 + 1.0 / defaultRate);
            double peak = -200.0, deepest = 0.0;
            for (const Frame& f : fb)
            {
                peak = std::max(peak, f.peakDb);
                deepest = std::min(deepest, f.deepestDb);
            }
            ModuleChain chain;
            configure(chain, library, defaultRate, amount);
            const auto out = offline::processFile(di, chain, 128).channels.front();
            double wet = 0.0;
            for (float x : out) wet += static_cast<double>(x) * x;
            feedback << amount << ',' << peak << ',' << deepest << ',' << 10.0 * std::log10(wet / dry) << '\n';
        }
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
