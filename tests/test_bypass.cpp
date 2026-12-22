#include "Delay.h"
#include "GainProcessor.h"
#include "ModuleChain.h"
#include "ParallelMarker.h"
#include "Reverb.h"
#include "test_helpers.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace
{
struct CountingDelay : Delay
{
    int calls = 0;
    void process(std::vector<float>& samples) override
    {
        ++calls;
        Delay::process(samples);
    }
};

CountingDelay& addDelay(ModuleChain& chain, float feedback = 0.5f)
{
    auto delay = std::make_unique<CountingDelay>();
    delay->setTime(0.1f);
    delay->setMix(0.5f);
    delay->setFeedback(feedback);
    auto& result = *delay;
    chain.add(std::move(delay));
    return result;
}

void toggle(ModuleChain& chain, bool bypassed, std::size_t slot = 0)
{
    check(chain.pushCommand({Command::Type::SetBypass, slot, 0, bypassed ? 1.0f : 0.0f}),
          "pedido de bypass aceito");
}

void sineAndReversal()
{
    ModuleChain chain;
    auto gain = std::make_unique<GainProcessor>();
    gain->setGain(3);
    chain.add(std::move(gain));
    chain.prepare(48000, 32);
    toggle(chain, true);
    std::vector<float> signal;
    int frame = 0;
    bool valid = true;
    for (int frames : {32, 128, 256})
    {
        signal.resize(frames);
        for (int i = 0; i < frames; ++i)
            signal[i] = 0.1f * std::cos((frame + i) * 0.03f);
        const auto dry = signal;
        chain.process(signal);
        for (int i = 0; i < frames; ++i)
        {
            const float mix = std::max(0.0f, 1 - (++frame) / 240.0f);
            valid &= std::abs(signal[i] - dry[i] * (1 + 2 * mix)) < 0.00001f;
        }
    }
    check(valid, "seno segue rampa de 5 ms nos tres blocos");
    toggle(chain, false);
    signal.assign(100, 0.25f);
    chain.process(signal);
    const float last = signal.back();
    toggle(chain, true);
    signal.assign(256, 0.25f);
    chain.process(signal);
    check(signal.front() < last && last - signal.front() < 0.003f && signal.back() == 0.25f,
          "inverte a rampa a partir do valor em curso");
    chain.setBypassSettings({BypassMode::Hard});
    toggle(chain, false);
    signal.assign(1, 0.25f);
    chain.process(signal);
    check(signal.front() == 0.75f, "hard aplica a mudanca na primeira amostra");
}

void delayTrails()
{
    ModuleChain chain;
    auto& delay = addDelay(chain);
    chain.prepare(1000, 64);
    std::vector<float> signal{1};
    chain.process(signal);
    toggle(chain, true);
    signal.assign(350, 0);
    std::fill(signal.begin() + 10, signal.end(), 0.2f);
    chain.process(signal);
    bool exact = true;
    for (int i = 10; i < 350; ++i)
    {
        const float echo = i == 99 ? 0.5f : i == 199 ? 0.25f : i == 299 ? 0.125f : 0;
        exact &= std::abs(signal[i] - 0.2f - echo) < 1e-6f;
    }
    check(exact, "mantem os ecos, sem dobrar o seco nem realimentar a nova entrada");
    signal.assign(3000, 0);
    chain.process(signal);
    const auto calls = delay.calls;
    signal.assign(256, 0.25f);
    chain.process(signal);
    check(calls == delay.calls && signal.front() == 0.25f, "suspende depois de silencio sustentado");
    toggle(chain, false);
    signal.assign(512, 0);
    chain.process(signal);
    check(std::all_of(signal.begin(), signal.end(), [](float x) { return x == 0; }),
          "nenhum eco dormente volta ao religar");
}

void cutoffAndTimeout()
{
    for (auto mode : {BypassMode::Hard, BypassMode::Smooth, BypassMode::Trails})
    {
        ModuleChain chain;
        auto& delay = addDelay(chain, 0.95f);
        chain.setBypassSettings({mode, false, 1});
        chain.prepare(1000, 128);
        std::vector<float> signal(100, 1);
        chain.process(signal);
        toggle(chain, true);
        signal.assign(1100, 0);
        chain.process(signal);
        if (mode == BypassMode::Trails)
            check(signal[990] > 0.2f && signal[1000] > signal[1001] && signal[1004] == 0,
                  "limite de 1 s termina em rampa mesmo com feedback alto");
        else
            check((mode == BypassMode::Hard ? signal.front() == 0 : signal.front() > 0)
                  && signal[4] == 0 && signal.back() == 0, "corte imediato ou suave sem trails");
        const int calls = delay.calls;
        signal.assign(256, 0);
        chain.process(signal);
        check(delay.calls == calls, "efeito suspenso");
        toggle(chain, false);
        chain.process(signal);
        check(std::all_of(signal.begin(), signal.end(), [](float x) { return x == 0; }),
              "reset impede retomada de feedback congelado");
    }
}

void stereoTrails()
{
    ModuleChain chain;
    using Kind = ParallelMarker::Kind;
    auto split = std::make_unique<ParallelMarker>(Kind::Split);
    split->setPan(-1);
    chain.add(std::move(split));
    chain.add(std::make_unique<ParallelMarker>(Kind::Merge));
    addDelay(chain);
    chain.prepare(1000, 128);
    std::vector<float> l{1}, r(128);
    chain.processStereo(l, r);
    toggle(chain, true, 2);
    l.assign(128, 0);
    chain.processStereo(l, r);
    check(l[99] == 0.5f && std::all_of(r.begin(), r.end(), [](float x) { return x == 0; }),
          "delay apos Merge conserva apenas o canal excitado");
    toggle(chain, false, 2);
    l.assign(128, 0);
    chain.processStereo(l, r);
    check(l[71] == 0.25f && r[71] == 0, "retomada durante a cauda conserva o tempo do eco");
}

void reverbTrails()
{
    ModuleChain chain;
    chain.add(std::make_unique<Reverb>());
    chain.prepare(48000, 128);
    std::vector<float> signal{1};
    chain.process(signal);
    toggle(chain, true);
    signal.assign(48000, 0);
    chain.process(signal);
    double early = 0, late = 0;
    for (int i = 0; i < 12000; ++i)
    {
        early += signal[i] * signal[i];
        late += signal[i + 36000] * signal[i + 36000];
    }
    check(early > 0 && late < early * 0.001, "reverb continua e decai em silencio");
}
}

int main()
{
    sineAndReversal();
    delayTrails();
    cutoffAndTimeout();
    stereoTrails();
    reverbTrails();
    return reportResults();
}
