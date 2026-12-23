// Testes do Saturator e do BitCrusher: o saturador cria harmônicos que
// crescem com o Drive, a assimetria traz os pares, o Tone escurece e Mix 0 é
// seco; o bitcrusher quantiza no degrau certo, segura amostras na taxa
// pedida e Mix 0 é seco. Os dois aguentam lixo na entrada e parâmetros
// girando sem estalo.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "HarmonicEffects.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;
constexpr std::size_t kBlock = 128;

void set(AudioModule& module, const char* id, float value)
{
    module.findParameter(id)->setValue(value);
}

std::vector<float> sine(double frequency, double amplitude, std::size_t length)
{
    std::vector<float> signal(length);
    for (std::size_t i = 0; i < length; ++i)
        signal[i] = static_cast<float>(amplitude * std::sin(kTwoPi * frequency * double(i) / kSampleRate));
    return signal;
}

std::vector<float> noise(std::size_t frames, unsigned seed = 7)
{
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> uniform(-0.5f, 0.5f);
    std::vector<float> signal(frames);
    for (float& sample : signal) sample = uniform(random);
    return signal;
}

void run(AudioModule& module, std::vector<float>& signal)
{
    for (std::size_t start = 0; start < signal.size(); start += kBlock)
    {
        const std::size_t end = std::min(signal.size(), start + kBlock);
        std::vector<float> block(signal.begin() + static_cast<long>(start), signal.begin() + static_cast<long>(end));
        module.process(block);
        std::copy(block.begin(), block.end(), signal.begin() + static_cast<long>(start));
    }
}

// Amplitude de uma frequência (Goertzel), da amostra `from` em diante.
double amplitudeAt(const std::vector<float>& signal, double frequency, std::size_t from)
{
    double re = 0, im = 0;
    for (std::size_t i = from; i < signal.size(); ++i)
    {
        const double phase = kTwoPi * frequency * double(i) / kSampleRate;
        re += signal[i] * std::cos(phase);
        im += signal[i] * std::sin(phase);
    }
    return 2.0 * std::sqrt(re * re + im * im) / double(signal.size() - from);
}

// Energia dos harmônicos 2..10 sobre a fundamental.
double harmonicRatio(const std::vector<float>& signal, double fundamental, std::size_t from)
{
    double sum = 0;
    for (int k = 2; k <= 10; ++k)
    {
        const double a = amplitudeAt(signal, fundamental * k, from);
        sum += a * a;
    }
    return std::sqrt(sum) / amplitudeAt(signal, fundamental, from);
}

bool allFinite(const std::vector<float>& signal)
{
    return std::all_of(signal.begin(), signal.end(), [](float x) { return std::isfinite(x); });
}

float peak(const std::vector<float>& signal)
{
    float value = 0.0f;
    for (float x : signal) value = std::max(value, std::abs(x));
    return value;
}

// Maior diferença entre amostras vizinhas.
float maxStep(const std::vector<float>& signal)
{
    float value = 0.0f;
    for (std::size_t i = 1; i < signal.size(); ++i) value = std::max(value, std::abs(signal[i] - signal[i - 1]));
    return value;
}

std::vector<float> saturate(float drive, float asymmetry, float tone, std::vector<float> signal)
{
    Saturator saturator;
    set(saturator, "drive", drive);
    set(saturator, "asymmetry", asymmetry);
    set(saturator, "tone", tone);
    saturator.prepare(kSampleRate, static_cast<int>(kBlock));
    run(saturator, signal);
    return signal;
}
} // namespace

int main()
{
    // ------------------------------------------------------------ Saturator
    {
        Saturator saturator;
        check(std::string(saturator.name()) == "Saturator" && !saturator.isStereo(), "Saturator: nome e mono");
        // Sem prepare: funciona na taxa padrão, sem quebrar.
        auto signal = sine(220.0, 0.5, 4800);
        saturator.process(signal);
        check(allFinite(signal) && peak(signal) > 0.3f, "Saturator: processa antes do prepare");
    }
    {
        // Drive cria harmônicos, e mais Drive cria mais.
        const auto input = sine(500.0, 0.5, 48000);
        const double clean = harmonicRatio(input, 500.0, 4800);
        const double light = harmonicRatio(saturate(0.0f, 0.0f, 20000.0f, input), 500.0, 4800);
        const double heavy = harmonicRatio(saturate(24.0f, 0.0f, 20000.0f, input), 500.0, 4800);
        check(light > clean + 0.01, "Saturator: a curva cria harmônicos (" + std::to_string(light) + ")");
        check(heavy > 3.0 * light, "Saturator: mais Drive, mais harmônicos (" + std::to_string(heavy) + ")");
        // Simétrica: sem pares. Assimetria: aparece o 2º harmônico.
        const auto symmetric = saturate(12.0f, 0.0f, 20000.0f, input);
        const auto asymmetric = saturate(12.0f, 1.0f, 20000.0f, input);
        const double evenSym = amplitudeAt(symmetric, 1000.0, 4800) / amplitudeAt(symmetric, 500.0, 4800);
        const double evenAsym = amplitudeAt(asymmetric, 1000.0, 4800) / amplitudeAt(asymmetric, 500.0, 4800);
        check(evenSym < 1e-3, "Saturator: curva simétrica não gera 2º harmônico");
        check(evenAsym > 0.02, "Saturator: Asymmetry gera 2º harmônico (" + std::to_string(evenAsym) + ")");
        // O DC da assimetria é removido.
        double mean = 0;
        for (std::size_t i = 24000; i < asymmetric.size(); ++i) mean += asymmetric[i];
        mean /= double(asymmetric.size() - 24000);
        check(std::abs(mean) < 0.01, "Saturator: o viés não deixa DC na saída (" + std::to_string(mean) + ")");
        // Tone escurece: o 7º harmônico cai bem com Tone em 1 kHz.
        const auto bright = saturate(24.0f, 0.0f, 20000.0f, input);
        const auto dark = saturate(24.0f, 0.0f, 1000.0f, input);
        check(amplitudeAt(dark, 3500.0, 4800) < 0.5 * amplitudeAt(bright, 3500.0, 4800), "Saturator: Tone baixo corta os agudos");
    }
    {
        // Normalizado: fundo de escala continua perto do fundo de escala.
        const auto full = sine(200.0, 1.0, 9600);
        for (float drive : {0.0f, 12.0f, 36.0f})
        {
            const float level = peak(saturate(drive, 0.0f, 20000.0f, full));
            check(level > 0.95f && level < 1.05f, "Saturator: pico de 1,0 sai perto de 1,0 com Drive " + std::to_string(int(drive)));
        }
    }
    {
        // Mix 0 é seco; Output ajusta o nível.
        Saturator saturator;
        set(saturator, "drive", 36.0f);
        set(saturator, "mix", 0.0f);
        saturator.prepare(kSampleRate, static_cast<int>(kBlock));
        const auto input = sine(300.0, 0.7, 9600);
        auto signal = input;
        run(saturator, signal);
        check(signal == input, "Saturator: Mix 0 é seco, amostra por amostra");
        Saturator quieter;
        set(quieter, "mix", 0.0f);
        set(quieter, "output", -6.0f);
        quieter.prepare(kSampleRate, static_cast<int>(kBlock));
        signal = input;
        run(quieter, signal);
        check(std::abs(peak(signal) / peak(input) - 0.501f) < 0.01f, "Saturator: Output -6 dB baixa à metade");
    }
    {
        // Lixo na entrada e 30 s de render.
        Saturator saturator;
        set(saturator, "drive", 36.0f);
        set(saturator, "asymmetry", 1.0f);
        set(saturator, "tone", 1000.0f);
        set(saturator, "output", 12.0f);
        saturator.prepare(kSampleRate, 512);
        auto signal = noise(static_cast<std::size_t>(kSampleRate * 30));
        signal[10] = std::numeric_limits<float>::quiet_NaN();
        signal[20] = std::numeric_limits<float>::infinity();
        signal[30] = 1e30f;
        run(saturator, signal);
        check(allFinite(signal), "Saturator: NaN e infinito saem finitos");
        check(peak(signal) < 8.0f, "Saturator: 30 s de render limitado (pico " + std::to_string(peak(signal)) + ")");
    }
    {
        // Cada parâmetro pulando entre os extremos no meio do som: o maior
        // degrau entre amostras não passa do que o próprio sinal tem parado
        // em qualquer um dos dois extremos (Drive alto já faz bordas íngremes).
        struct Jump { const char* id; float low, high; };
        for (const Jump jump : {Jump{"drive", 0.0f, 36.0f}, Jump{"asymmetry", 0.0f, 1.0f}, Jump{"tone", 1000.0f, 20000.0f},
                                Jump{"mix", 0.0f, 1.0f}, Jump{"output", -24.0f, 12.0f}})
        {
            auto render = [&](int mode) {
                Saturator saturator;
                set(saturator, jump.id, mode == 1 ? jump.high : jump.low);
                saturator.prepare(kSampleRate, static_cast<int>(kBlock));
                auto signal = sine(110.0, 0.3, 96000);
                for (std::size_t start = 0; start < signal.size(); start += kBlock)
                {
                    if (mode == 2) set(saturator, jump.id, (start / 4800) % 2 == 1 ? jump.high : jump.low);
                    std::vector<float> block(signal.begin() + static_cast<long>(start),
                                             signal.begin() + static_cast<long>(start + kBlock));
                    saturator.process(block);
                    std::copy(block.begin(), block.end(), signal.begin() + static_cast<long>(start));
                }
                return maxStep(signal);
            };
            const float steady = std::max(render(0), render(1));
            const float jumping = render(2);
            check(jumping <= 1.5f * steady + 1e-3f, std::string("Saturator: ") + jump.id + " pulando não dá estalo (" +
                                                       std::to_string(jumping) + " contra " + std::to_string(steady) + ")");
        }
    }

    // ----------------------------------------------------------- BitCrusher
    {
        BitCrusher crusher;
        check(std::string(crusher.name()) == "BitCrusher" && !crusher.isStereo(), "BitCrusher: nome e mono");
        auto signal = sine(220.0, 0.5, 4800);
        crusher.process(signal);
        check(allFinite(signal) && peak(signal) > 0.3f, "BitCrusher: processa antes do prepare");
    }
    {
        // 4 bits: todo valor é múltiplo de 1/8, e há poucos níveis.
        BitCrusher crusher;
        set(crusher, "bits", 4.0f);
        set(crusher, "rate", 48000.0f);
        crusher.prepare(kSampleRate, static_cast<int>(kBlock));
        const auto input = sine(220.0, 0.9, 9600);
        auto signal = input;
        run(crusher, signal);
        bool onGrid = true;
        std::vector<float> levels;
        for (float x : signal)
        {
            const float steps = x / 0.125f;
            onGrid = onGrid && std::abs(steps - std::round(steps)) < 1e-5f;
            if (std::find(levels.begin(), levels.end(), x) == levels.end()) levels.push_back(x);
        }
        check(onGrid, "BitCrusher: 4 bits caem em múltiplos de 1/8");
        check(levels.size() <= 17 && levels.size() >= 13, "BitCrusher: 4 bits dão ~15 níveis (" + std::to_string(levels.size()) + ")");
        float error = 0;
        for (std::size_t i = 0; i < input.size(); ++i) error = std::max(error, std::abs(signal[i] - input[i]));
        check(error <= 0.0625f + 1e-6f, "BitCrusher: erro de quantização até meio degrau");
        // Mais bits, menos erro.
        BitCrusher fine;
        set(fine, "bits", 12.0f);
        set(fine, "rate", 48000.0f);
        fine.prepare(kSampleRate, static_cast<int>(kBlock));
        auto fineSignal = input;
        run(fine, fineSignal);
        float fineError = 0;
        for (std::size_t i = 0; i < input.size(); ++i) fineError = std::max(fineError, std::abs(fineSignal[i] - input[i]));
        check(fineError < error / 50.0f, "BitCrusher: 12 bits erram muito menos que 4");
    }
    {
        // Rate 4800 Hz a 48 kHz: cada valor fica segurado 10 amostras.
        BitCrusher crusher;
        set(crusher, "bits", 24.0f);
        set(crusher, "rate", 4800.0f);
        crusher.prepare(kSampleRate, static_cast<int>(kBlock));
        auto signal = noise(48000);
        run(crusher, signal);
        std::size_t changes = 0, longestRun = 0, runLength = 1;
        for (std::size_t i = 1; i < signal.size(); ++i)
        {
            if (signal[i] != signal[i - 1])
            {
                ++changes;
                longestRun = std::max(longestRun, runLength);
                runLength = 1;
            }
            else
                ++runLength;
        }
        check(changes > 4700 && changes < 4900, "BitCrusher: 4800 capturas por segundo (" + std::to_string(changes) + ")");
        check(longestRun >= 9 && longestRun <= 11, "BitCrusher: cada amostra segura ~10 amostras");
    }
    {
        // Mix 0 é seco.
        BitCrusher crusher;
        set(crusher, "bits", 2.0f);
        set(crusher, "rate", 500.0f);
        set(crusher, "noise", 1.0f);
        set(crusher, "mix", 0.0f);
        crusher.prepare(kSampleRate, static_cast<int>(kBlock));
        const auto input = sine(300.0, 0.7, 9600);
        auto signal = input;
        run(crusher, signal);
        check(signal == input, "BitCrusher: Mix 0 é seco, amostra por amostra");
    }
    {
        // Noise soma chiado mesmo com silêncio na entrada (antes da quantização).
        BitCrusher crusher;
        set(crusher, "bits", 16.0f);
        set(crusher, "noise", 1.0f);
        crusher.prepare(kSampleRate, static_cast<int>(kBlock));
        std::vector<float> silence(9600, 0.0f);
        run(crusher, silence);
        check(peak(silence) > 0.01f && peak(silence) <= 0.11f, "BitCrusher: Noise gera chiado limitado");
        BitCrusher quiet;
        quiet.prepare(kSampleRate, static_cast<int>(kBlock));
        std::vector<float> zero(9600, 0.0f);
        run(quiet, zero);
        check(peak(zero) == 0.0f, "BitCrusher: sem Noise, silêncio sai silêncio");
    }
    {
        // Reset: a amostra segurada é esquecida.
        BitCrusher crusher;
        set(crusher, "rate", 500.0f);
        crusher.prepare(kSampleRate, static_cast<int>(kBlock));
        std::vector<float> loud(50, 0.8f);
        run(crusher, loud);
        crusher.reset();
        std::vector<float> silence(50, 0.0f);
        run(crusher, silence);
        check(peak(silence) == 0.0f, "BitCrusher: reset esquece a amostra segurada");
    }
    {
        // Lixo na entrada, 30 s de render e parâmetros girando.
        BitCrusher crusher;
        set(crusher, "bits", 1.0f);
        set(crusher, "noise", 1.0f);
        crusher.prepare(kSampleRate, 512);
        auto signal = noise(static_cast<std::size_t>(kSampleRate * 30));
        signal[0] = std::numeric_limits<float>::quiet_NaN();
        signal[1] = -std::numeric_limits<float>::infinity();
        run(crusher, signal);
        check(allFinite(signal), "BitCrusher: NaN e infinito saem finitos");
        check(peak(signal) <= 1.0f, "BitCrusher: 30 s de render limitado");

        BitCrusher sweeping;
        sweeping.prepare(kSampleRate, static_cast<int>(kBlock));
        auto tone = sine(110.0, 0.3, 96000);
        std::vector<float> mixOnly = tone;
        for (std::size_t start = 0; start < tone.size(); start += kBlock)
        {
            const bool high = (start / 4800) % 2 == 1;
            set(sweeping, "mix", high ? 0.0f : 1.0f);
            set(sweeping, "bits", high ? 24.0f : 6.0f);
            std::vector<float> block(tone.begin() + static_cast<long>(start), tone.begin() + static_cast<long>(start + kBlock));
            sweeping.process(block);
            std::copy(block.begin(), block.end(), tone.begin() + static_cast<long>(start));
        }
        // O maior degrau é um degrau de quantização (6 bits = 1/32) mais a
        // inclinação do seno, nunca o salto de um Mix que pulasse.
        check(maxStep(tone) < 0.06f, "BitCrusher: Mix e Bits girando não dão estalo (" + std::to_string(maxStep(tone)) + ")");

        // Mix de 0 para 1 sobre DC 0,5 com 1 bit (molhado = 1,0): rampa, não degrau.
        BitCrusher ramp;
        set(ramp, "bits", 1.0f);
        set(ramp, "mix", 0.0f);
        ramp.prepare(kSampleRate, static_cast<int>(kBlock));
        std::vector<float> dc(4800, 0.5f);
        run(ramp, dc);
        set(ramp, "mix", 1.0f);
        std::vector<float> after(4800, 0.5f);
        run(ramp, after);
        check(std::abs(dc.back() - 0.5f) < 1e-6f && std::abs(after.back() - 1.0f) < 1e-6f, "BitCrusher: Mix leva do seco ao molhado");
        check(std::abs(after.front() - 0.5f) < 0.01f && maxStep(after) < 0.01f, "BitCrusher: a troca de Mix é uma rampa");
    }
    return reportResults();
}
