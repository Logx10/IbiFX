// Testes do ChannelStrip: neutro não mexe no som, o gate fecha abaixo do
// threshold, o compressor tira o excesso pela razão e o medidor mostra, o
// EQ e o Output aplicam ganho, L e R andam juntos e nada explode.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "ChannelStrip.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;
constexpr int kBlock = 256;

std::vector<float> sine(double frequency, double amplitude, std::size_t length)
{
    std::vector<float> signal(length);
    for (std::size_t i = 0; i < length; ++i)
        signal[i] = static_cast<float>(amplitude * std::sin(kTwoPi * frequency * static_cast<double>(i) / kSampleRate));
    return signal;
}

double rmsDb(const std::vector<float>& signal, std::size_t from, std::size_t to = 0)
{
    if (to == 0) to = signal.size();
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(signal[i]) * signal[i];
    return 10.0 * std::log10(std::max(sum / static_cast<double>(to - from), 1e-30));
}

void set(AudioModule& module, const char* id, float value)
{
    module.findParameter(id)->setValue(value);
}

// Processa em blocos, como a cadeia faria.
void runMono(ChannelStrip& strip, std::vector<float>& signal)
{
    std::vector<float> block;
    for (std::size_t start = 0; start < signal.size(); start += kBlock)
    {
        const std::size_t end = std::min(signal.size(), start + kBlock);
        block.assign(signal.begin() + static_cast<long>(start), signal.begin() + static_cast<long>(end));
        strip.process(block);
        std::copy(block.begin(), block.end(), signal.begin() + static_cast<long>(start));
    }
}

void runStereo(ChannelStrip& strip, std::vector<float>& left, std::vector<float>& right)
{
    std::vector<float> l, r;
    for (std::size_t start = 0; start < left.size(); start += kBlock)
    {
        const std::size_t end = std::min(left.size(), start + kBlock);
        l.assign(left.begin() + static_cast<long>(start), left.begin() + static_cast<long>(end));
        r.assign(right.begin() + static_cast<long>(start), right.begin() + static_cast<long>(end));
        strip.processStereo(l, r);
        std::copy(l.begin(), l.end(), left.begin() + static_cast<long>(start));
        std::copy(r.begin(), r.end(), right.begin() + static_cast<long>(start));
    }
}

void near(double actual, double expected, double tolerance, const std::string& message)
{
    check(std::abs(actual - expected) <= tolerance, message + " (" + std::to_string(actual) + ")");
}
}

int main()
{
    {
        ChannelStrip strip;
        check(strip.isStereo(), "declara-se estéreo");
        check(strip.latencySamples() == 0, "sem latência");
        check(std::string(strip.name()) == "ChannelStrip", "nome");
        check(strip.parameterCount() == 22, "22 parâmetros, como o original");
    }
    {
        // Tudo neutro (padrão: gate e comp desligados, EQ ligado em 0 dB):
        // a saída é a entrada.
        ChannelStrip strip;
        strip.prepare(kSampleRate, kBlock);
        auto signal = sine(440.0, 0.5, 9600);
        const auto original = signal;
        runMono(strip, signal);
        float error = 0.0f;
        for (std::size_t i = 0; i < signal.size(); ++i) error = std::max(error, std::abs(signal[i] - original[i]));
        check(error < 1e-5f, "neutro passa intacto (erro " + std::to_string(error) + ")");
        check(strip.gainReductionDb() == 0.0f, "neutro não reduz");
    }
    {
        // Gate: abaixo do threshold cai Range dB; acima passa.
        ChannelStrip strip;
        set(strip, "gate_on", 1.0f);
        set(strip, "gate_threshold", -40.0f);
        set(strip, "gate_range", 40.0f);
        set(strip, "gate_release", 50.0f);
        strip.prepare(kSampleRate, kBlock);
        auto quiet = sine(440.0, 0.001, 48000); // -60 dBFS
        runMono(strip, quiet);
        near(rmsDb(quiet, 24000) - rmsDb(sine(440.0, 0.001, 48000), 24000), -40.0, 1.0, "gate fecha 40 dB abaixo do threshold");
        check(strip.gainReductionDb() > 39.0f, "medidor mostra o gate fechado");
        auto loud = sine(440.0, 0.3, 24000);
        runMono(strip, loud);
        near(rmsDb(loud, 12000) - rmsDb(sine(440.0, 0.3, 24000), 12000), 0.0, 0.1, "gate abre acima do threshold");
    }
    {
        // Compressor: 0 dBFS de pico, threshold -20, 4:1 → tira 15 dB.
        ChannelStrip strip;
        set(strip, "comp_on", 1.0f);
        set(strip, "comp_threshold", -20.0f);
        set(strip, "comp_ratio", 4.0f);
        // Detector de pico sem RMS: ataque curto e release longo medem a curva estática.
        set(strip, "comp_attack", 1.0f);
        set(strip, "comp_release", 500.0f);
        strip.prepare(kSampleRate, kBlock);
        auto loud = sine(1000.0, 1.0, 48000);
        runMono(strip, loud);
        const double drop = rmsDb(loud, 24000) - rmsDb(sine(1000.0, 1.0, 48000), 24000);
        near(drop, -15.0, 1.0, "4:1 tira 3/4 do excesso");
        near(strip.gainReductionDb(), 15.0, 1.0, "medidor do compressor acompanha");
        check(strip.takeGainReductionDb() >= strip.gainReductionDb(), "pico do medidor");
        set(strip, "comp_release", 120.0f);
        auto quiet = sine(1000.0, 0.01, 48000);
        runMono(strip, quiet);
        near(rmsDb(quiet, 36000) - rmsDb(sine(1000.0, 0.01, 48000), 36000), 0.0, 0.1, "sinal baixo não comprime");

        set(strip, "comp_makeup", 10.0f);
        auto made = sine(1000.0, 1.0, 48000);
        runMono(strip, made);
        near(rmsDb(made, 24000) - rmsDb(sine(1000.0, 1.0, 48000), 24000), -5.0, 1.0, "makeup devolve 10 dB");
    }
    {
        // EQ: +12 dB de médio em 1 kHz; um tom longe da banda quase não muda.
        ChannelStrip strip;
        set(strip, "eq_mid_gain", 12.0f);
        set(strip, "eq_mid_freq", 1000.0f);
        strip.prepare(kSampleRate, kBlock);
        auto center = sine(1000.0, 0.1, 24000);
        runMono(strip, center);
        near(rmsDb(center, 12000) - rmsDb(sine(1000.0, 0.1, 24000), 12000), 12.0, 0.2, "médio sobe 12 dB no centro");
        strip.reset();
        auto far = sine(50.0, 0.1, 48000);
        runMono(strip, far);
        check(std::abs(rmsDb(far, 24000) - rmsDb(sine(50.0, 0.1, 48000), 24000)) < 0.5, "longe da banda fica quase igual");

        // Agudo e grave.
        ChannelStrip shelves;
        set(shelves, "eq_high_gain", 6.0f);
        set(shelves, "eq_low_gain", -6.0f);
        shelves.prepare(kSampleRate, kBlock);
        auto high = sine(16000.0, 0.1, 24000);
        runMono(shelves, high);
        near(rmsDb(high, 12000) - rmsDb(sine(16000.0, 0.1, 24000), 12000), 6.0, 0.5, "prateleira de agudo +6 dB");
        shelves.reset();
        auto low = sine(30.0, 0.1, 48000);
        runMono(shelves, low);
        near(rmsDb(low, 24000) - rmsDb(sine(30.0, 0.1, 48000), 24000), -6.0, 0.5, "prateleira de grave -6 dB");

        // Passa-altas em 200 Hz corta 50 Hz (12 dB/oitava: ~-24 dB).
        ChannelStrip hpf;
        set(hpf, "eq_hpf_on", 1.0f);
        set(hpf, "eq_hpf_freq", 200.0f);
        hpf.prepare(kSampleRate, kBlock);
        auto rumble = sine(50.0, 0.1, 48000);
        runMono(hpf, rumble);
        check(rmsDb(rumble, 24000) - rmsDb(sine(50.0, 0.1, 48000), 24000) < -20.0, "passa-altas corta o grave");

        // EQ desligado ignora as bandas.
        ChannelStrip off;
        set(off, "eq_mid_gain", 12.0f);
        set(off, "eq_on", 0.0f);
        off.prepare(kSampleRate, kBlock);
        auto passed = sine(1000.0, 0.1, 9600);
        const auto original = passed;
        runMono(off, passed);
        float error = 0.0f;
        for (std::size_t i = 0; i < passed.size(); ++i) error = std::max(error, std::abs(passed[i] - original[i]));
        check(error < 1e-6f, "EQ desligado passa intacto");
    }
    {
        // Input e Output.
        ChannelStrip strip;
        set(strip, "output", -6.0f);
        strip.prepare(kSampleRate, kBlock);
        auto signal = sine(440.0, 0.5, 9600);
        runMono(strip, signal);
        near(rmsDb(signal, 4800) - rmsDb(sine(440.0, 0.5, 9600), 4800), -6.0, 0.05, "output aplica -6 dB");
        set(strip, "input", 12.0f);
        auto again = sine(440.0, 0.1, 9600);
        runMono(strip, again);
        near(rmsDb(again, 4800) - rmsDb(sine(440.0, 0.1, 9600), 4800), 6.0, 0.05, "input soma ao output");
    }
    {
        // Estéreo ligado: um golpe só na esquerda abaixa os dois lados igual.
        ChannelStrip strip;
        set(strip, "comp_on", 1.0f);
        set(strip, "gate_on", 1.0f);
        strip.prepare(kSampleRate, kBlock);
        auto left = sine(1000.0, 1.0, 24000);
        auto right = sine(700.0, 0.05, 24000);
        runStereo(strip, left, right);
        const double leftDrop = rmsDb(left, 12000) - rmsDb(sine(1000.0, 1.0, 24000), 12000);
        const double rightDrop = rmsDb(right, 12000) - rmsDb(sine(700.0, 0.05, 24000), 12000);
        near(leftDrop, rightDrop, 0.05, "L e R caem juntos");
        check(rightDrop < -5.0, "o lado baixo também foi comprimido");

        // Mono pelo process() bate com L=R no estéreo.
        ChannelStrip a, b;
        for (ChannelStrip* s : {&a, &b})
        {
            set(*s, "comp_on", 1.0f);
            set(*s, "eq_high_gain", 4.0f);
            s->prepare(kSampleRate, kBlock);
        }
        auto mono = sine(500.0, 0.8, 9600);
        auto l = mono, r = mono;
        runMono(a, mono);
        runStereo(b, l, r);
        float error = 0.0f;
        for (std::size_t i = 0; i < mono.size(); ++i)
            error = std::max({error, std::abs(mono[i] - l[i]), std::abs(l[i] - r[i])});
        check(error < 1e-6f, "mono igual ao estéreo com L=R");
    }
    {
        // Chaves e knobs não estalam: ligar o compressor com 20 dB de makeup
        // e o EQ em +24 dB no meio de um seno não cria degrau.
        ChannelStrip strip;
        set(strip, "comp_makeup", 20.0f);
        set(strip, "comp_threshold", -60.0f);
        strip.prepare(kSampleRate, kBlock);
        // Um múltiplo de kBlock: o laço abaixo lê blocos inteiros, e 48000 não
        // é múltiplo de 256 (o último bloco lia 128 amostras além do fim).
        auto signal = sine(100.0, 0.1, 48128);
        std::vector<float> block;
        float maxStep = 0.0f, prev = 0.0f;
        for (std::size_t start = 0; start < signal.size(); start += kBlock)
        {
            if (start == 9600) set(strip, "comp_on", 1.0f);
            if (start == 19200) set(strip, "eq_low_gain", 24.0f);
            if (start == 28800) set(strip, "eq_hpf_on", 1.0f);
            if (start == 38400) set(strip, "eq_on", 0.0f);
            block.assign(signal.begin() + static_cast<long>(start), signal.begin() + static_cast<long>(start + kBlock));
            strip.process(block);
            for (float y : block)
            {
                maxStep = std::max(maxStep, std::abs(y - prev));
                prev = y;
            }
        }
        // Um seno de 100 Hz com 0,1 de pico, mesmo com +24 dB, anda no máximo ~0,02 por amostra.
        check(maxStep < 0.05f, "sem degrau ao mexer nas chaves (" + std::to_string(maxStep) + ")");
    }
    {
        // Seguro antes do prepare e com entrada inválida.
        ChannelStrip strip;
        set(strip, "comp_on", 1.0f);
        set(strip, "gate_on", 1.0f);
        std::vector<float> signal = {0.5f, NAN, INFINITY, -INFINITY, 0.25f, 1e30f, -1e30f, 0.0f};
        strip.process(signal);
        bool finite = true;
        for (float x : signal) finite = finite && std::isfinite(x);
        check(finite, "sem NaN/inf antes do prepare e com entrada inválida");
    }
    {
        // 30 s de render estéreo com tudo no máximo: limitado e finito.
        ChannelStrip strip;
        set(strip, "input", 24.0f);
        set(strip, "gate_on", 1.0f);
        set(strip, "comp_on", 1.0f);
        set(strip, "comp_ratio", 100.0f);
        set(strip, "comp_attack", 0.01f);
        set(strip, "comp_makeup", 40.0f);
        set(strip, "eq_hpf_on", 1.0f);
        set(strip, "eq_hpf_freq", 2000.0f);
        set(strip, "eq_low_gain", 24.0f);
        set(strip, "eq_mid_gain", 24.0f);
        set(strip, "eq_mid_q", 10.0f);
        set(strip, "eq_high_gain", 24.0f);
        set(strip, "eq_high_freq", 20000.0f);
        set(strip, "output", 24.0f);
        strip.prepare(kSampleRate, kBlock);
        std::vector<float> l(kBlock), r(kBlock);
        unsigned seed = 1;
        float peak = 0.0f;
        bool finite = true;
        const std::size_t blocks = static_cast<std::size_t>(30.0 * kSampleRate / kBlock);
        for (std::size_t b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < kBlock; ++i)
            {
                seed = seed * 1664525u + 1013904223u;
                const float noise = static_cast<float>(seed >> 8) / 16777216.0f * 2.0f - 1.0f;
                l[static_cast<std::size_t>(i)] = noise * (b % 200 < 100 ? 0.5f : 0.001f);
                r[static_cast<std::size_t>(i)] = -l[static_cast<std::size_t>(i)];
            }
            if (b % 500 == 0) set(strip, "eq_mid_freq", b % 1000 == 0 ? 200.0f : 6000.0f);
            strip.processStereo(l, r);
            for (std::size_t i = 0; i < l.size(); ++i)
            {
                finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
                peak = std::max({peak, std::abs(l[i]), std::abs(r[i])});
            }
        }
        check(finite, "30 s sem NaN/inf");
        check(peak < 1e4f, "30 s limitado (pico " + std::to_string(peak) + ")");
    }
    return reportResults();
}
