#include "CallbackMonitor.h"
#include "ModuleProfiler.h"
#include "NamModel.h"
#include "GearLibrary.h"
#include "RigTransition.h"
#include "Preset.h"
#include "ModuleChain.h"
#include "PedalboardChain.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <stdexcept>
#include <string_view>
#include <iostream>
#include <thread>
#include <vector>

// Mede só processStereo. Geração da entrada, preparação e estatísticas
// ficam fora do intervalo cronometrado.
void baseline()
{
    using Clock = std::chrono::steady_clock;
    constexpr int frames = 128;
    constexpr int blocks = 20000;
    constexpr double rate = 48000;
    std::vector<float> signal(frames), left(frames), right(frames);
    for (int i = 0; i < frames; ++i)
        signal[i] = 0.05f * std::sin(2.0 * 3.141592653589793 * i / frames);

    for (bool pedals : {false, true})
    {
        ModuleChain chain;
        if (pedals) buildDefaultChain(chain);
        chain.prepare(rate, frames);
        chain.reset();
        std::vector<double> times(blocks);
        double total = 0;
        for (int block = -1000; block < blocks; ++block)
        {
            left = signal;
            const auto start = Clock::now();
            chain.processStereo(left, right);
            const auto end = Clock::now();
            if (block >= 0)
            {
                times[block] = std::chrono::duration<double, std::micro>(end - start).count();
                total += times[block];
            }
        }
        std::sort(times.begin(), times.end());
        std::cout << (pedals ? "pedaleira" : "vazia") << " (us) media=" << total / blocks
                  << " p95=" << times[blocks * 95 / 100 - 1]
                  << " p99=" << times[blocks * 99 / 100 - 1] << '\n';
    }
}

namespace
{
using namespace std::literals;
constexpr std::string_view rigs[] = {
    "empty", "pedals", "amp_ir", "nam_ir", "nam_ir_fx", "dual_amp", "dual_nam", "crossfade"
};

// Compara a mesma entrada e a mesma cadeia com a coleta desligada,
// somente com a janela e com a medição adicional por módulo.
void measureMonitor()
{
    using Clock = std::chrono::steady_clock;
    constexpr int frames = 128, rate = 48000, blocks = 20000;
    for (const auto mode : {"off"sv, "window"sv, "slots"sv})
    {
        ModuleChain chain;
        buildDefaultChain(chain);
        chain.prepare(rate, frames);
        chain.reset();
        CallbackMonitor monitor;
        monitor.reset(rate);
        ModuleProfiler profiler;
        profiler.prepare(chain.size());
        profiler.enable(mode == "slots");
        std::vector<float> signal(frames), left(frames), right(frames);
        for (int i = 0; i < frames; ++i)
            signal[i] = 0.05f * std::sin(2 * 3.141592653589793 * i / frames);

        double total = 0;
        for (int block = -1000; block < blocks; ++block)
        {
            left = signal;
            const auto start = Clock::now();
            if (mode == "off")
                chain.processStereo(left, right);
            else
            {
                const auto begin = Clock::now();
                chain.processStereo(left, right, profiler.beginBlock());
                monitor.record(frames, std::chrono::duration<double, std::micro>(Clock::now() - begin).count());
            }
            const auto duration = Clock::now() - start;
            if (block >= 0) total += std::chrono::duration<double, std::micro>(duration).count();
        }
        std::cout << mode << " mean_us=" << total / blocks << '\n';
    }
}

void buildRig(ModuleChain& chain, std::string_view rig, const std::string& model)
{
    if (rig == "empty") return;
    if (rig == "pedals")
    {
        buildDefaultChain(chain);
        return;
    }

    const bool nam = rig.find("nam") != rig.npos;
    const bool dual = rig.starts_with("dual");
    Preset preset;
    auto& modules = preset.modules;
    auto append = [&](const char* type) -> Preset::ModuleState& {
        auto& state = modules.emplace_back();
        state.type = type;
        return state;
    };
    for (int lane = 0; lane < (dual ? 2 : 1); ++lane)
    {
        if (dual)
            append(lane ? "Branch" : "Split").parameters = {{"pan", lane ? 1.0f : -1.0f}};
        if (nam)
            append("NamModel").modelPath = model;
        else
        {
            const auto amp = GearLibrary().buildSignalChain({"amp.brit-800"}, "Brit");
            modules.insert(modules.end(), amp.modules.begin(), amp.modules.end());
        }
    }
    if (dual) append("Merge");
    else append("Cabinet").irPath = IBIFX_BENCH_IR;
    if (rig == "nam_ir_fx")
    {
        append("Delay");
        append("Reverb");
    }
    preset::apply(preset, chain);
}

// Mede a transição de produção. A carga e a publicação são feitas pelo
// controle antes da região cronometrada. Inclui o bloco final completo.
void measureTransitions(const std::string& model, bool trails)
{
    using Clock = std::chrono::steady_clock;
    constexpr int rate = 48000, frames = 128, repetitions = 10;
    std::vector<RigTransition::Request> requests;
    for (const auto& file : std::filesystem::directory_iterator(IBIFX_BENCH_PRESETS))
        if (file.path().extension() == ".ibifxpreset")
            requests.push_back({{}, file.path().string()});
    std::sort(requests.begin(), requests.end(), [](const auto& a, const auto& b) { return a.path < b.path; });

    ModuleChain reference;
    buildRig(reference, "nam_ir_fx", model);
    const auto nam = preset::capture("NAM + IR + Delay + Reverb", reference);
    requests.push_back({nam, {}});
    requests.push_back({nam, {}}); // duas instâncias simultâneas da cadeia mais pesada

    RigTransition rigs;
    preset::apply(nam, rigs.chain());
    rigs.chain().setBypassSettings({BypassMode::Trails, trails, 10});
    rigs.prepare(rate, frames, frames);
    std::vector<float> signal(frames), left(frames), right(frames);
    for (int i = 0; i < frames; ++i)
        signal[i] = 0.05f * std::sin(2 * 3.141592653589793 * i / frames);
    std::vector<double> times;
    double sum = 0;
    int late = 0;
    for (int run = 0; run < repetitions; ++run)
    {
        for (const auto& request : requests)
        {
            rigs.request(request);
            const auto deadline = Clock::now() + std::chrono::seconds(30);
            while (!rigs.awaitingAudio())
            {
                if (auto result = rigs.poll()) throw std::runtime_error(result->error);
                if (Clock::now() >= deadline) throw std::runtime_error("tempo de preparacao excedido");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            int tailBlocks = 0;
            while (rigs.busy() || (rigs.tailActive() && tailBlocks++ < 64))
            {
                left = signal;
                const auto start = Clock::now();
                rigs.process(left, &right);
                const auto us = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
                times.push_back(us);
                sum += us;
                if (us > 1e6 * frames / rate) ++late;
                for (int i = 0; i < frames; ++i)
                    if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                        throw std::runtime_error("saida nao finita");
                rigs.poll();
            }
        }
    }
    std::sort(times.begin(), times.end());
    const auto n = times.size();
    std::cout << "trocas=" << repetitions * requests.size() << " blocos=" << n
              << " media_us=" << sum / n << " p95_us=" << times[(95 * n - 1) / 100]
              << " p99_us=" << times[(99 * n - 1) / 100] << " pior_us=" << times.back()
              << " acima_do_prazo=" << late << '\n';
}

void measure(std::string_view rig, int rate, int frames, const std::string& model)
{
    using Clock = std::chrono::steady_clock;
    constexpr int blocks = 1000;
    const double budget = 1e6 * frames / rate;
    const bool fade = rig == "crossfade";
    ModuleChain chain, other;
    buildRig(chain, rig, model);
    chain.prepare(rate, frames);
    chain.reset();
    if (fade)
    {
        buildDefaultChain(other);
        other.prepare(rate, frames);
        other.reset();
    }

    std::vector<float> left(frames), right(frames), leftB(frames), rightB(frames);
    std::vector<double> times(blocks);
    double total = 0;
    int late = 0, phase = 0, step = 1;
    const int ramp = rate / 50;
    for (int block = -100; block < blocks; ++block)
    {
        for (int i = 0; i < frames; ++i)
            left[i] = 0.05f * std::sin(2 * 3.141592653589793 * 375 * (block * frames + i) / rate);

        const auto start = Clock::now();
        if (fade) std::copy(left.begin(), left.end(), leftB.begin());
        chain.processStereo(left, right);
        if (fade)
        {
            // Ensaio contínuo de sobreposição, sem tocar no motor ao vivo.
            other.processStereo(leftB, rightB);
            for (int i = 0; i < frames; ++i)
            {
                const float mix = static_cast<float>(phase) / ramp;
                left[i] += mix * (leftB[i] - left[i]);
                right[i] += mix * (rightB[i] - right[i]);
                phase += step;
                if (phase == ramp || !phase) step = -step;
            }
        }
        const double us = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        for (int i = 0; i < frames; ++i)
            if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                throw std::runtime_error("saida nao finita");
        if (block < 0) continue;
        times[block] = us;
        total += us;
        if (us > budget) ++late;
    }
    std::sort(times.begin(), times.end());
    std::cout << "ok," << budget << ',' << total / blocks << ',' << times[blocks * 95 / 100 - 1]
              << ',' << times[blocks * 99 / 100 - 1] << ',' << times.back() << ','
              << total * 100 / (blocks * budget) << ',' << late << '\n';
}
}

int main(int argc, char** argv)
{
    if (argc == 1)
    {
        baseline();
        return 0;
    }
    if (argc == 2 && argv[1] == "--monitor"sv)
    {
        measureMonitor();
        return 0;
    }
    if (argc <= 3 && (argv[1] == "--transitions"sv || argv[1] == "--trails"sv))
    {
        try
        {
            measureTransitions(argc == 3 ? argv[2] : IBIFX_BENCH_MODEL, argv[1] == "--trails"sv);
            return 0;
        }
        catch (const std::exception& error)
        {
            std::cerr << "transicao: " << error.what() << '\n';
            return 1;
        }
    }
    if (argc > 3 || argv[1] != "--matrix"sv)
    {
        std::cerr << "uso: ibifx_benchmark_chain [--monitor | --matrix [modelo.nam] | --transitions [modelo.nam] | --trails [modelo.nam]]\n";
        return 2;
    }

    const std::string model = argc == 3 ? argv[2] : IBIFX_BENCH_MODEL;
    std::cout << std::fixed << std::setprecision(4)
              << "rig,hz,frames,status,budget_us,mean_us,p95_us,p99_us,max_us,load_pct,late\n";
    for (int rate : {44100, 48000, 96000})
        for (int frames : {32, 64, 128, 256, 512})
            for (const auto rig : rigs)
            {
                std::cout << rig << ',' << rate << ',' << frames << ',';
                try
                {
                    measure(rig, rate, frames, model);
                }
                catch (const std::exception& e)
                {
                    std::cerr << rig << " " << rate << "/" << frames << ": " << e.what() << '\n';
                    return 1;
                }
            }
}
