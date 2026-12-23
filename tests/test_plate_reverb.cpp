// Testes do PlateReverb: a cauda acompanha o Decay, o estéreo abre sem
// cancelar na soma mono, Width 0 junta os lados, Mix 0 é seco, reset apaga
// a cauda, e nada explode com entrada absurda ou parâmetros girando.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "PlateReverb.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr std::size_t kBlock = 128;

void set(AudioModule& module, const char* id, float value)
{
    module.findParameter(id)->setValue(value);
}

// Ruído com espectro parecido com o de uma guitarra.
std::vector<float> noise(std::size_t frames, unsigned seed = 7)
{
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> uniform(-1.0f, 1.0f);
    std::vector<float> signal(frames);
    float low = 0.0f;
    for (float& sample : signal)
    {
        low += 0.2f * (uniform(random) - low);
        sample = 0.5f * low;
    }
    return signal;
}

void runStereo(AudioModule& module, std::vector<float>& left, std::vector<float>& right)
{
    for (std::size_t start = 0; start < left.size(); start += kBlock)
    {
        const std::size_t end = std::min(left.size(), start + kBlock);
        std::vector<float> l(left.begin() + static_cast<long>(start), left.begin() + static_cast<long>(end));
        std::vector<float> r(right.begin() + static_cast<long>(start), right.begin() + static_cast<long>(end));
        module.processStereo(l, r);
        std::copy(l.begin(), l.end(), left.begin() + static_cast<long>(start));
        std::copy(r.begin(), r.end(), right.begin() + static_cast<long>(start));
    }
}

void runMono(AudioModule& module, std::vector<float>& signal)
{
    for (std::size_t start = 0; start < signal.size(); start += kBlock)
    {
        const std::size_t end = std::min(signal.size(), start + kBlock);
        std::vector<float> block(signal.begin() + static_cast<long>(start), signal.begin() + static_cast<long>(end));
        module.process(block);
        std::copy(block.begin(), block.end(), signal.begin() + static_cast<long>(start));
    }
}

double energy(const std::vector<float>& signal, std::size_t from, std::size_t to)
{
    double sum = 0;
    for (std::size_t i = from; i < std::min(to, signal.size()); ++i) sum += double(signal[i]) * signal[i];
    return sum;
}

double energy(const std::vector<float>& signal, std::size_t from = 0)
{
    return energy(signal, from, signal.size());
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

// RT60 medido: rajada de ruído, depois a reta do envelope em dB entre -5 e
// -35 dB abaixo do início da cauda (T30), extrapolada para 60 dB.
double measureRt60(float decay)
{
    PlateReverb plate;
    set(plate, "mix", 1.0f);
    set(plate, "predelay", 0.0f);
    set(plate, "decay", decay);
    set(plate, "damping", 20000.0f);
    plate.prepare(kSampleRate, static_cast<int>(kBlock));
    const std::size_t burst = 4800;
    const auto frames = static_cast<std::size_t>(kSampleRate * (decay * 2.0 + 0.5));
    std::vector<float> signal(frames, 0.0f);
    const auto excitation = noise(burst, 3);
    std::copy(excitation.begin(), excitation.end(), signal.begin());
    runMono(plate, signal);

    const std::size_t window = 960;  // 20 ms
    std::vector<double> times, levels;
    double reference = 0;
    for (std::size_t start = burst; start + window <= signal.size(); start += window)
    {
        const double level = 10 * std::log10(energy(signal, start, start + window) / window + 1e-30);
        if (start == burst) reference = level;
        const double relative = level - reference;
        if (relative < -35.0) break;
        if (relative <= -5.0)
        {
            times.push_back(static_cast<double>(start) / kSampleRate);
            levels.push_back(relative);
        }
    }
    if (times.size() < 3) return 0;
    // Mínimos quadrados: dB por segundo.
    double mt = 0, ml = 0;
    for (std::size_t i = 0; i < times.size(); ++i) { mt += times[i]; ml += levels[i]; }
    mt /= static_cast<double>(times.size());
    ml /= static_cast<double>(times.size());
    double num = 0, den = 0;
    for (std::size_t i = 0; i < times.size(); ++i)
    {
        num += (times[i] - mt) * (levels[i] - ml);
        den += (times[i] - mt) * (times[i] - mt);
    }
    const double slope = num / den;
    return slope < 0 ? -60.0 / slope : 0;
}
} // namespace

int main()
{
    {
        PlateReverb plate;
        check(std::string(plate.name()) == "PlateReverb", "nome do módulo");
        check(plate.isStereo(), "módulo estéreo");
        check(plate.tailSilenceSeconds() > 0.0, "declara cauda para o bypass com rastro");
        // Antes do prepare(), não toca no sinal nem quebra.
        std::vector<float> l(64, 0.3f), r(64, -0.2f);
        plate.processStereo(l, r);
        std::vector<float> m(64, 0.1f);
        plate.process(m);
        check(l[10] == 0.3f && r[10] == -0.2f && m[10] == 0.1f, "sem prepare, passa direto");
    }
    {
        // A cauda acompanha o Decay (RT60).
        const double short1 = measureRt60(1.0f);
        const double long4 = measureRt60(4.0f);
        check(short1 > 0.6 && short1 < 1.5, "Decay 1 s mede RT60 perto de 1 s (" + std::to_string(short1) + ")");
        check(long4 > 2.6 && long4 < 5.5, "Decay 4 s mede RT60 perto de 4 s (" + std::to_string(long4) + ")");
        check(long4 > 2.5 * short1, "Decay maior, cauda proporcionalmente maior");
    }
    {
        // Estéreo largo, mas a soma mono não cancela.
        PlateReverb plate;
        set(plate, "mix", 1.0f);
        plate.prepare(kSampleRate, static_cast<int>(kBlock));
        auto left = noise(96000), right = left;
        runStereo(plate, left, right);
        const std::size_t from = 48000;
        double ab = 0;
        for (std::size_t i = from; i < left.size(); ++i) ab += double(left[i]) * right[i];
        const double correlation = ab / std::sqrt(energy(left, from) * energy(right, from));
        std::vector<float> mono(left.size());
        for (std::size_t i = 0; i < left.size(); ++i) mono[i] = 0.5f * (left[i] + right[i]);
        const double lossDb = 10 * std::log10(energy(mono, from) / (0.5 * (energy(left, from) + energy(right, from))));
        check(std::abs(correlation) < 0.5, "L e R descorrelacionados com Width 1 (" + std::to_string(correlation) + ")");
        check(lossDb > -4.5, "soma mono perde no máximo o esperado de caudas independentes (" + std::to_string(lossDb) + " dB)");
        check(allFinite(left) && allFinite(right), "saída finita");

        // process() mono entrega a mesma média da versão estéreo.
        PlateReverb monoPlate;
        set(monoPlate, "mix", 1.0f);
        monoPlate.prepare(kSampleRate, static_cast<int>(kBlock));
        auto signal = noise(96000);
        runMono(monoPlate, signal);
        float error = 0;
        for (std::size_t i = 0; i < signal.size(); ++i) error = std::max(error, std::abs(signal[i] - mono[i]));
        check(error < 1e-5f, "process() mono é a soma (L+R)/2 do estéreo");
    }
    {
        // Width 0: L igual a R, mesmo com entradas diferentes (mix 1).
        PlateReverb plate;
        set(plate, "mix", 1.0f);
        set(plate, "width", 0.0f);
        plate.prepare(kSampleRate, static_cast<int>(kBlock));
        auto left = noise(48000, 1), right = noise(48000, 2);
        runStereo(plate, left, right);
        float difference = 0;
        for (std::size_t i = 0; i < left.size(); ++i) difference = std::max(difference, std::abs(left[i] - right[i]));
        check(difference == 0.0f && energy(left) > 1.0, "Width 0 deixa L == R");
    }
    {
        // Mix 0 devolve o sinal seco intacto.
        PlateReverb plate;
        set(plate, "mix", 0.0f);
        plate.prepare(kSampleRate, static_cast<int>(kBlock));
        const auto originalLeft = noise(24000, 4), originalRight = noise(24000, 5);
        auto left = originalLeft, right = originalRight;
        runStereo(plate, left, right);
        check(left == originalLeft && right == originalRight, "Mix 0 é seco, amostra por amostra");
    }
    {
        // Reset apaga a cauda.
        PlateReverb plate;
        set(plate, "mix", 1.0f);
        set(plate, "decay", 10.0f);
        plate.prepare(kSampleRate, static_cast<int>(kBlock));
        auto left = noise(24000), right = left;
        runStereo(plate, left, right);
        std::vector<float> silentLeft(9600, 0.0f), silentRight(9600, 0.0f);
        PlateReverb ringing;
        set(ringing, "mix", 1.0f);
        set(ringing, "decay", 10.0f);
        ringing.prepare(kSampleRate, static_cast<int>(kBlock));
        auto l2 = noise(24000), r2 = l2;
        runStereo(ringing, l2, r2);
        std::vector<float> tailLeft(9600, 0.0f), tailRight(9600, 0.0f);
        runStereo(ringing, tailLeft, tailRight);
        check(energy(tailLeft) > 1.0, "sem reset, a cauda continua tocando");
        plate.reset();
        runStereo(plate, silentLeft, silentRight);
        check(peak(silentLeft) == 0.0f && peak(silentRight) == 0.0f, "depois do reset, silêncio absoluto");
    }
    {
        // Entrada absurda: NaN, infinito e +60 dB não envenenam a rede.
        PlateReverb plate;
        set(plate, "mix", 0.5f);
        set(plate, "decay", 20.0f);
        plate.prepare(kSampleRate, static_cast<int>(kBlock));
        auto left = noise(24000), right = noise(24000, 9);
        for (float& x : left) x *= 1000.0f;
        left[100] = std::numeric_limits<float>::quiet_NaN();
        right[200] = std::numeric_limits<float>::infinity();
        left[300] = -std::numeric_limits<float>::infinity();
        runStereo(plate, left, right);
        check(allFinite(left) && allFinite(right), "NaN e infinito na entrada saem finitos");
        std::vector<float> after(48000, 0.0f), afterRight(48000, 0.0f);
        runStereo(plate, after, afterRight);
        check(allFinite(after) && energy(after) > 0.0, "a cauda segue viva e finita depois do lixo");
        // Silêncio puro dá silêncio puro (sem ruído de denormais).
        PlateReverb quiet;
        quiet.prepare(kSampleRate, static_cast<int>(kBlock));
        std::vector<float> zl(48000, 0.0f), zr(48000, 0.0f);
        runStereo(quiet, zl, zr);
        check(peak(zl) == 0.0f && peak(zr) == 0.0f, "silêncio entra, silêncio sai");
    }
    {
        // Parâmetros girando no meio do som: nenhum salto fora do comum.
        // Referência: a maior diferença entre amostras vizinhas sem mexer.
        auto render = [](bool sweep) {
            PlateReverb plate;
            set(plate, "mix", 0.5f);
            plate.prepare(kSampleRate, static_cast<int>(kBlock));
            std::vector<float> left(96000), right(96000);
            for (std::size_t i = 0; i < left.size(); ++i)
                left[i] = right[i] = 0.25f * static_cast<float>(std::sin(6.283185307179586 * 110.0 * double(i) / kSampleRate));
            float maxStep = 0, previous = 0;
            for (std::size_t start = 0; start < left.size(); start += kBlock)
            {
                if (sweep)
                {
                    const bool high = (start / 4800) % 2 == 1;
                    set(plate, "mix", high ? 1.0f : 0.0f);
                    set(plate, "decay", high ? 20.0f : 0.1f);
                    set(plate, "size", high ? 1.0f : 0.0f);
                    set(plate, "damping", high ? 1000.0f : 20000.0f);
                    set(plate, "diffusion", high ? 0.0f : 1.0f);
                    set(plate, "width", high ? 0.0f : 1.0f);
                    set(plate, "lowcut", high ? 1000.0f : 20.0f);
                    set(plate, "predelay", high ? 40.0f : 10.0f);
                }
                std::vector<float> l(left.begin() + static_cast<long>(start), left.begin() + static_cast<long>(start + kBlock));
                std::vector<float> r = l;
                plate.processStereo(l, r);
                for (float x : l)
                {
                    maxStep = std::max(maxStep, std::abs(x - previous));
                    previous = x;
                }
            }
            return maxStep;
        };
        const float steady = render(false);
        const float swept = render(true);
        check(swept < 0.05f, "parâmetros girando não dão estalo (" + std::to_string(swept) + " contra " +
                                std::to_string(steady) + " parado)");
    }
    {
        // 30 s de ruído com a cauda mais longa e mais clara: continua limitado.
        PlateReverb plate;
        set(plate, "mix", 1.0f);
        set(plate, "decay", 20.0f);
        set(plate, "size", 1.0f);
        set(plate, "damping", 20000.0f);
        set(plate, "diffusion", 1.0f);
        plate.prepare(kSampleRate, 512);
        auto left = noise(static_cast<std::size_t>(kSampleRate * 30), 11), right = noise(left.size(), 12);
        runStereo(plate, left, right);
        check(allFinite(left) && allFinite(right), "30 s de render sem NaN");
        check(peak(left) < 8.0f && peak(right) < 8.0f, "30 s de render limitado (pico " + std::to_string(peak(left)) + ")");
    }
    {
        // Outras taxas: 44,1 kHz e 96 kHz também decaem e ficam finitos.
        for (double rate : {44100.0, 96000.0})
        {
            PlateReverb plate;
            set(plate, "mix", 1.0f);
            plate.prepare(rate, 256);
            std::vector<float> l(static_cast<std::size_t>(rate), 0.0f), r = l;
            l[0] = r[0] = 1.0f;
            runStereo(plate, l, r);
            check(allFinite(l) && energy(l) > 0.0, "impulso a " + std::to_string(int(rate)) + " Hz gera cauda finita");
        }
    }
    return reportResults();
}
