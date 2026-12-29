// Testes do SpaceReverb pelas vozes novas do Room, do Hall e do Stereo Hall.
// Os alvos de duração, volume por faixa e distribuição da energia são de uma
// sala e de um salão de referência medidos com um impulso, não da nossa saída.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "Reverb.h"
#include "StereoEffects.h"
#include "test_helpers.h"

namespace
{
constexpr double kTwoPi = 2.0 * std::numbers::pi;
using Settings = std::vector<std::pair<const char*, float>>;

struct Stereo
{
    std::vector<float> left, right;
};

template <typename Module>
Module prepared(double rate, const Settings& settings)
{
    Module module;
    for (const auto& [id, value] : settings) module.findParameter(id)->setValue(value);
    module.prepare(rate, 128);
    return module;
}

Stereo render(AudioModule& module, Stereo signal, std::size_t block = 128)
{
    for (std::size_t start = 0; start < signal.left.size(); start += block)
    {
        const auto end = std::min(signal.left.size(), start + block);
        const auto a = static_cast<std::ptrdiff_t>(start), b = static_cast<std::ptrdiff_t>(end);
        std::vector<float> l(signal.left.begin() + a, signal.left.begin() + b);
        std::vector<float> r(signal.right.begin() + a, signal.right.begin() + b);
        module.processStereo(l, r);
        std::copy(l.begin(), l.end(), signal.left.begin() + a);
        std::copy(r.begin(), r.end(), signal.right.begin() + a);
    }
    return signal;
}

Stereo impulse(double seconds, double rate)
{
    Stereo signal;
    signal.left.assign(static_cast<std::size_t>(seconds * rate), 0.0f);
    signal.left[0] = 1.0f;
    signal.right = signal.left;
    return signal;
}

Stereo noise(std::size_t frames)
{
    std::mt19937 random(11);
    std::uniform_real_distribution<float> uniform(-0.4f, 0.4f);
    Stereo signal;
    for (std::size_t i = 0; i < frames; ++i) signal.left.push_back(uniform(random));
    signal.right = signal.left;
    return signal;
}

double decibels(double power)
{
    return 10.0 * std::log10(std::max(power, 1e-20));
}

double energy(const std::vector<float>& x, double fromMs, double toMs, double rate)
{
    double sum = 0.0;
    const auto end = std::min(x.size(), static_cast<std::size_t>(toMs * 0.001 * rate));
    for (auto i = static_cast<std::size_t>(fromMs * 0.001 * rate); i < end; ++i) sum += double(x[i]) * x[i];
    return sum;
}

// Passa-banda RBJ duas vezes, uma oitava.
std::vector<float> band(std::vector<float> x, double hz, double rate)
{
    const double w = kTwoPi * hz / rate, alpha = std::sin(w) / (2.0 * 1.414), a0 = 1.0 + alpha;
    for (int pass = 0; pass < 2; ++pass)
    {
        double z1 = 0.0, z2 = 0.0;
        for (float& sample : x)
        {
            const double in = sample, out = alpha / a0 * in + z1;
            z1 = 2.0 * std::cos(w) / a0 * out + z2;
            z2 = -alpha / a0 * in - (1.0 - alpha) / a0 * out;
            sample = static_cast<float>(out);
        }
    }
    return x;
}

// RT60 pela integral de Schroeder, de -5 a -25 dB.
double rt60(const std::vector<float>& response, double hz, double rate)
{
    const auto x = band(response, hz, rate);
    std::vector<double> left(x.size() + 1, 0.0);
    for (std::size_t i = x.size(); i-- > 0;) left[i] = left[i + 1] + double(x[i]) * x[i];
    std::size_t a = 0;
    while (a < x.size() && left[a] > left[0] * std::pow(10.0, -0.5)) ++a;
    std::size_t b = a;
    while (b < x.size() && left[b] > left[0] * std::pow(10.0, -2.5)) ++b;
    return 3.0 * static_cast<double>(b - a) / rate;
}

// Desvio em dB do espectro da cauda, de 150 a 650 ms, entre 500 e 1500 Hz.
// Ruído puro dá uns 5,6 dB; ressonância isolada passa muito disso.
double roughness(const std::vector<float>& x, double rate)
{
    const auto from = static_cast<std::size_t>(0.15 * rate), count = static_cast<std::size_t>(0.5 * rate);
    std::vector<double> levels;
    for (double hz = 500.0; hz < 1500.0; hz += 4.0)
    {
        const double c = 2.0 * std::cos(kTwoPi * hz / rate);
        double s1 = 0.0, s2 = 0.0;
        for (std::size_t i = 0; i < count; ++i)
        {
            const double window = 0.5 - 0.5 * std::cos(kTwoPi * double(i) / double(count));
            const double s = window * x[from + i] + c * s1 - s2;
            s2 = s1;
            s1 = s;
        }
        levels.push_back(decibels(s1 * s1 + s2 * s2 - c * s1 * s2));
    }
    double mean = 0.0, variance = 0.0;
    for (const double level : levels) mean += level / double(levels.size());
    for (const double level : levels) variance += (level - mean) * (level - mean) / double(levels.size());
    return std::sqrt(variance);
}

void testMatchesTheReference()
{
    struct Target
    {
        const char* name;
        float voice, decay, damping;
        std::array<double, 5> rt;      // 250, 500, 1000, 2000 e 4000 Hz
        std::array<double, 5> energy;  // 0-20, 20-80, 80-200, 200-400 e 400-800 ms, em dB
    };
    // Decay da referência em 40: 2,0 s na sala e 4,2 s no salão.
    const Target targets[] = {
        {"sala", 1.0f, 0.685f, 0.215f, {1.98, 2.00, 2.15, 1.85, 1.54}, {-9.1, -11.6, -13.0, -16.1, -22.5}},
        {"salão", 2.0f, 0.682f, 0.252f, {4.13, 4.35, 4.23, 3.89, 3.09}, {-8.7, -6.1, -7.1, -8.9, -11.5}}};
    constexpr std::array<double, 5> bands{250.0, 500.0, 1000.0, 2000.0, 4000.0};
    constexpr std::array<double, 6> edges{0.0, 20.0, 80.0, 200.0, 400.0, 800.0};
    for (const double rate : {44100.0, 48000.0, 96000.0})
        for (const Target& target : targets)
        {
            const std::string at = std::string(target.name) + " a " + std::to_string(static_cast<int>(rate)) + " Hz: ";
            auto module = prepared<Reverb>(rate, {{"voice", target.voice}, {"decay", target.decay}, {"damping", target.damping}, {"mix", 1.0f}});
            const auto out = render(module, impulse(4.0, rate));
            double worst = 0.0;
            for (std::size_t i = 0; i < bands.size(); ++i)
                worst = std::max(worst, std::abs(0.5 * (rt60(out.left, bands[i], rate) + rt60(out.right, bands[i], rate)) / target.rt[i] - 1.0));
            check(worst < 0.16, at + "duração por faixa a " + std::to_string(100.0 * worst) + "% da referência");
            worst = 0.0;
            // Um impulso de uma amostra espalha a energia até metade da taxa:
            // a 96 kHz, só metade dela cai na faixa medida a 48 kHz.
            const double scale = 0.5 * rate / 48000.0;
            for (std::size_t i = 0; i < target.energy.size(); ++i)
                worst = std::max(worst, std::abs(decibels(scale * (energy(out.left, edges[i], edges[i + 1], rate) + energy(out.right, edges[i], edges[i + 1], rate)))
                                                 - target.energy[i]));
            check(worst < 1.6, at + "energia no tempo a " + std::to_string(worst) + " dB da referência");
            check(roughness(out.left, rate) < 8.0, at + "cauda sem ressonância (" + std::to_string(roughness(out.left, rate)) + " dB)");
        }
    auto old = prepared<Reverb>(48000.0, {{"decay", 0.85f}, {"damping", 0.3f}, {"mix", 1.0f}});
    auto signal = impulse(1.0, 48000.0).left;
    old.process(signal);
    check(roughness(signal, 48000.0) > 10.0, "os quatro combs de antes soam metálicos (" + std::to_string(roughness(signal, 48000.0)) + " dB)");
    check(!old.isStereo() && old.latencySamples() == 0, "a voz antiga continua mono");
}

template <typename Module>
void testContract(const std::string& name, Settings base)
{
    const auto with = [&](Settings extra) {
        auto all = base;
        all.insert(all.end(), extra.begin(), extra.end());
        return all;
    };
    constexpr double rate = 48000.0;
    {
        auto module = prepared<Module>(rate, with({{"mix", 0.0f}}));
        const auto input = noise(24000);
        const auto out = render(module, input);
        check(module.isStereo() && out.left == input.left && out.right == input.right, name + ": Mix 0 é o seco, amostra por amostra");
    }
    {
        auto module = prepared<Module>(rate, with({{"mix", 1.0f}, {"decay", 0.98f}, {"damping", 0.0f}}));
        const auto out = render(module, impulse(12.0, rate));
        double lr = 0.0;
        std::vector<float> mid(out.left.size());
        for (std::size_t i = 0; i < mid.size(); ++i)
        {
            lr += double(out.left[i]) * out.right[i];
            mid[i] = 0.5f * (out.left[i] + out.right[i]);
        }
        const double l = energy(out.left, 0.0, 12000.0, rate), r = energy(out.right, 0.0, 12000.0, rate);
        check(std::abs(lr) / std::sqrt(l * r) < 0.2, name + ": as duas caudas não têm relação");
        check(std::abs(decibels(l / r)) < 1.0, name + ": os dois lados têm o mesmo volume");
        check(decibels(energy(mid, 0.0, 12000.0, rate) / l) > -4.5, name + ": a soma mono não cancela");
        check(energy(out.left, 8000.0, 9000.0, rate) < energy(out.left, 4000.0, 5000.0, rate), name + ": Decay no máximo ainda morre");
        auto mono = prepared<Module>(rate, with({{"mix", 1.0f}, {"decay", 0.98f}, {"damping", 0.0f}}));
        auto single = impulse(1.0, rate).left;
        mono.process(single);
        float difference = 0.0f;
        for (std::size_t i = 0; i < single.size(); ++i) difference = std::max(difference, std::abs(single[i] - mid[i]));
        check(difference < 1e-6f, name + ": em mono sai a média dos lados");
    }
    {
        // Potência igual: com seco e cauda sem relação, o volume não afunda no meio.
        auto a = prepared<Module>(rate, with({{"mix", 0.5f}}));
        const auto out = render(a, impulse(3.0, rate));
        check(std::abs(20.0 * std::log10(std::abs(out.left[0])) + 3.0) < 0.3, name + ": no meio do Mix o seco cai 3 dB");
    }
    {
        const auto input = noise(12000);
        auto a = prepared<Module>(rate, with({}));
        auto b = prepared<Module>(rate, with({}));
        const auto first = render(a, input, 128);
        check(first.left == render(b, input, 37).left, name + ": o tamanho do bloco não muda o som");
        a.reset();
        const auto again = render(a, input, 128);
        check(again.left == first.left && again.right == first.right, name + ": reset apaga a cauda");
    }
    for (const char* id : {"decay", "damping", "mix"})
    {
        // Seno grave, com cada botão pulando entre os extremos no meio do som.
        const auto steepest = [&](int mode) {
            auto module = prepared<Module>(rate, with({{id, mode == 1 ? 0.98f : 0.0f}}));
            float step = 0.0f, last = 0.0f;
            for (int block = 0; block < 750; ++block)
            {
                if (mode == 2) module.findParameter(id)->setValue((block / 40) % 2 == 1 ? 0.98f : 0.0f);
                std::vector<float> l(128), r;
                for (std::size_t i = 0; i < l.size(); ++i)
                    l[i] = 0.3f * static_cast<float>(std::sin(kTwoPi * 110.0 * (block * 128.0 + double(i)) / rate));
                r = l;
                module.processStereo(l, r);
                for (const float x : l) { step = std::max(step, std::abs(x - last)); last = x; }
            }
            return step;
        };
        const float steady = std::max(steepest(0), steepest(1)), jumping = steepest(2);
        check(jumping < 1.5f * steady + 1e-3f, name + ": " + id + " pulando não dá estalo (" + std::to_string(jumping) + " contra " + std::to_string(steady) + ")");
    }
    {
        auto module = prepared<Module>(rate, with({{"decay", 0.98f}, {"damping", 0.0f}, {"mix", 1.0f}}));
        auto input = noise(480000);
        input.left[5] = std::numeric_limits<float>::quiet_NaN();
        input.right[9] = std::numeric_limits<float>::infinity();
        const auto out = render(module, input, 512);
        float peak = 0.0f;
        bool finite = true;
        for (const float x : out.left) { finite = finite && std::isfinite(x); peak = std::max(peak, std::abs(x)); }
        check(finite && peak < 20.0f, name + ": lixo na entrada e Decay no máximo não explodem (pico " + std::to_string(peak) + ")");
    }
}
} // namespace

int main()
{
    std::cout << "\n=== testes do SpaceReverb ===\n\n";
    testMatchesTheReference();
    testContract<Reverb>("Room", {{"voice", 1.0f}, {"decay", 0.6f}, {"damping", 0.25f}, {"mix", 0.2f}});
    testContract<Reverb>("Hall", {{"voice", 2.0f}, {"decay", 0.65f}, {"damping", 0.25f}, {"mix", 0.25f}});
    testContract<StereoHall>("Stereo Hall", {{"voice", 1.0f}, {"decay", 0.6f}, {"damping", 0.35f}, {"mix", 0.22f}});
    {
        auto narrow = prepared<StereoHall>(48000.0, {{"voice", 1.0f}, {"width", 0.0f}, {"mix", 1.0f}});
        const auto out = render(narrow, noise(24000));
        check(out.left == out.right, "Stereo Hall: Width 0 junta os dois lados");
    }
    return reportResults();
}
