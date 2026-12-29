// Testes dos efeitos estéreo (Marco 15).
//
// O critério do plano: testar os canais separados, a correlação entre eles e
// a soma mono. O risco é o cancelamento: um efeito "largo" que some quando
// alguém escuta numa caixa só.
//
// A medida principal usa ruído filtrado (parecido com o espectro de uma
// guitarra, sem notas): ruído atrasado não se correlaciona com o original,
// então a soma mono de dois canais independentes perde exatamente 3 dB.
// Perder mais que isso é sinal de cancelamento.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "Delay.h"
#include "GainProcessor.h"
#include "ModuleChain.h"
#include "ParallelMarker.h"
#include "StereoEffects.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr std::size_t kBlock = 128;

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

template <class Module>
void runStereo(Module& module, std::vector<float>& left, std::vector<float>& right)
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

template <class Module>
void runMono(Module& module, std::vector<float>& signal)
{
    for (std::size_t start = 0; start < signal.size(); start += kBlock)
    {
        const std::size_t end = std::min(signal.size(), start + kBlock);
        std::vector<float> block(signal.begin() + static_cast<long>(start), signal.begin() + static_cast<long>(end));
        module.process(block);
        std::copy(block.begin(), block.end(), signal.begin() + static_cast<long>(start));
    }
}

// Energia a partir de `from`, para ignorar o começo (eco ainda vazio).
double energy(const std::vector<float>& signal, std::size_t from)
{
    double sum = 0;
    for (std::size_t i = from; i < signal.size(); ++i) sum += double(signal[i]) * signal[i];
    return sum;
}

double correlation(const std::vector<float>& a, const std::vector<float>& b, std::size_t from)
{
    double ab = 0;
    for (std::size_t i = from; i < a.size(); ++i) ab += double(a[i]) * b[i];
    return ab / std::sqrt(energy(a, from) * energy(b, from));
}

struct Measure
{
    double correlation = 0;
    double monoLossDb = 0;  // soma mono (L+R)/2 contra a média dos canais
    double differenceDb = 0;  // L−R contra L
};

template <class Module>
Measure measure(Module& module, const std::vector<float>& input)
{
    std::vector<float> left = input, right = input;
    runStereo(module, left, right);
    const std::size_t from = input.size() / 2;
    std::vector<float> mono(left.size()), side(left.size());
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        mono[i] = 0.5f * (left[i] + right[i]);
        side[i] = left[i] - right[i];
    }
    Measure result;
    result.correlation = correlation(left, right, from);
    result.monoLossDb = 10 * std::log10(energy(mono, from) / (0.5 * (energy(left, from) + energy(right, from))));
    result.differenceDb = 10 * std::log10(energy(side, from) / energy(left, from));
    return result;
}

template <class Module>
void setParameter(Module& module, const std::string& id, float value)
{
    for (std::size_t i = 0; i < module.parameterCount(); ++i)
        if (module.parameterAt(i).id() == id) module.parameterAt(i).setValue(value);
}

template <class Module>
Module prepared(std::initializer_list<std::pair<const char*, float>> values = {})
{
    Module module;
    for (const auto& [id, value] : values) setParameter(module, id, value);
    module.prepare(kSampleRate, static_cast<int>(kBlock));
    return module;
}

// Canais diferentes, correlação positiva e soma mono sem buraco.
template <class Module>
void checkWide(const char* label, std::initializer_list<std::pair<const char*, float>> values)
{
    auto module = prepared<Module>(values);
    const auto input = noise(static_cast<std::size_t>(kSampleRate * 3));
    const Measure m = measure(module, input);
    std::cout << "  " << label << ": correlacao " << m.correlation << ", soma mono " << m.monoLossDb
              << " dB, diferenca L-R " << m.differenceDb << " dB\n";
    check(m.differenceDb > -20.0, std::string(label) + ": L e R sao diferentes");
    // Ecos e caudas de ruído são independentes: perto de 0 é o esperado.
    // Negativa de verdade seria um lado invertido.
    check(m.correlation > -0.1 && m.correlation < 0.97, std::string(label) + ": correlacao entre -0,1 e 0,97");
    check(m.monoLossDb > -3.5, std::string(label) + ": soma mono perde no maximo 3,5 dB");
}

void testWideAndMonoSafe()
{
    std::cout << "canais separados, correlacao e soma mono\n";
    checkWide<StereoChorus>("chorus", {});
    checkWide<StereoChorus>("chorus so molhado", {{"mix", 1.0f}, {"depth", 1.0f}});
    checkWide<StereoChorus>("chorus voz 1", {{"voice", 1.0f}});
    checkWide<StereoChorus>("chorus voz 1 so molhado", {{"mix", 1.0f}, {"depth", 1.0f}, {"voice", 1.0f}});
    checkWide<PingPongDelay>("ping-pong", {});
    checkWide<PingPongDelay>("ping-pong so molhado", {{"mix", 1.0f}, {"feedback", 0.7f}});
    checkWide<StereoHall>("hall", {});
    checkWide<StereoHall>("hall so molhado", {{"mix", 1.0f}});
}

// Sem polaridade invertida: um impulso não pode sair negativo de um lado e
// positivo do outro no mesmo instante. Basta conferir que a soma mono de um
// trecho tocado não some, também com acorde (onde o ruído não pega fase).
void testChordMonoSum()
{
    std::cout << "acorde somado em mono\n";
    std::vector<float> chord(static_cast<std::size_t>(kSampleRate * 2));
    for (std::size_t i = 0; i < chord.size(); ++i)
    {
        const double t = double(i) / kSampleRate;
        chord[i] = float(0.2 * (std::sin(6.2832 * 196 * t) + std::sin(6.2832 * 246.9 * t) + std::sin(6.2832 * 293.7 * t)));
    }
    // Notas paradas num efeito 100% molhado podem chegar em fases opostas nos
    // dois lados (acontece em qualquer reverb ou chorus estéreo). Na mistura
    // de fábrica o seco segura o centro.
    auto chorus = prepared<StereoChorus>();
    const Measure c = measure(chorus, chord);
    auto hall = prepared<StereoHall>();
    const Measure h = measure(hall, chord);
    auto delay = prepared<PingPongDelay>();
    const Measure d = measure(delay, chord);
    std::cout << "  chorus " << c.monoLossDb << " dB, hall " << h.monoLossDb << " dB, ping-pong "
              << d.monoLossDb << " dB\n";
    check(c.monoLossDb > -3.5, "chorus: acorde nao cancela em mono");
    check(h.monoLossDb > -3.5, "hall: acorde nao cancela em mono");
    check(d.monoLossDb > -3.5, "ping-pong: acorde nao cancela em mono");
}

template <class Module>
void checkNarrow(const char* label)
{
    auto module = prepared<Module>({{"width", 0.0f}, {"mix", 1.0f}});
    std::vector<float> left = noise(48000), right = left;
    runStereo(module, left, right);
    float worst = 0;
    for (std::size_t i = 0; i < left.size(); ++i) worst = std::max(worst, std::abs(left[i] - right[i]));
    check(worst == 0.0f, std::string(label) + ": width 0 deixa L igual a R");
}

void testWidthZeroIsMono()
{
    std::cout << "width 0\n";
    checkNarrow<StereoChorus>("chorus");
    checkNarrow<StereoHall>("hall");
}

template <class Module>
void checkDry(const char* label)
{
    auto module = prepared<Module>({{"mix", 0.0f}});
    const auto input = noise(24000);
    std::vector<float> left = input, right = input;
    runStereo(module, left, right);
    float worst = 0;
    for (std::size_t i = 0; i < left.size(); ++i)
        worst = std::max({worst, std::abs(left[i] - input[i]), std::abs(right[i] - input[i])});
    check(worst < 1e-6f, std::string(label) + ": mix 0 devolve o seco nos dois lados");
}

void testMixZeroIsDry()
{
    std::cout << "mix 0\n";
    checkDry<StereoChorus>("chorus");
    checkDry<PingPongDelay>("ping-pong");
    checkDry<StereoHall>("hall");
}

// A saída mono (caminhos paralelos, motor mono) é a mesma conta do estéreo.
void testMonoPathMatchesStereo()
{
    std::cout << "caminho mono igual ao estereo somado\n";
    const auto input = noise(24000);

    auto checkAverage = [&](auto stereo, auto mono, const char* label) {
        std::vector<float> left = input, right = input, single = input;
        runStereo(stereo, left, right);
        runMono(mono, single);
        float worst = 0;
        for (std::size_t i = 0; i < input.size(); ++i)
            worst = std::max(worst, std::abs(single[i] - 0.5f * (left[i] + right[i])));
        check(worst < 1e-5f, std::string(label) + ": mono e a media de L e R");
    };
    checkAverage(prepared<StereoChorus>(), prepared<StereoChorus>(), "chorus");
    checkAverage(prepared<StereoChorus>({{"voice", 1.0f}}), prepared<StereoChorus>({{"voice", 1.0f}}), "chorus voz 1");
    checkAverage(prepared<StereoHall>(), prepared<StereoHall>(), "hall");

    // No ping-pong os ecos não se sobrepõem: o mono soma os dois lados.
    auto stereo = prepared<PingPongDelay>();
    auto mono = prepared<PingPongDelay>();
    std::vector<float> left = input, right = input, single = input;
    runStereo(stereo, left, right);
    runMono(mono, single);
    float worst = 0;
    for (std::size_t i = 0; i < input.size(); ++i)
        worst = std::max(worst, std::abs(single[i] - (left[i] + right[i] - input[i] * (1 - 0.35f))));
    check(worst < 1e-5f, "ping-pong: mono soma os ecos dos dois lados");

    auto stereoVoice = prepared<PingPongDelay>({{"voice", 1.0f}});
    auto monoVoice = prepared<PingPongDelay>({{"voice", 1.0f}});
    left = right = single = input;
    runStereo(stereoVoice, left, right);
    runMono(monoVoice, single);
    worst = 0;
    const float dry = std::cos(0.5f * 3.14159265f * 0.35f);
    for (std::size_t i = 0; i < input.size(); ++i)
        worst = std::max(worst, std::abs(single[i] - (left[i] + right[i] - input[i] * dry)));
    check(worst < 1e-5f, "ping-pong voz 1: mono soma os ecos dos dois lados");
}

// Voz 1: uma cópia por lado, entre 8 e 16 ms, em sentidos opostos. O grave e o
// volume ficam; a voz 0 cancela o lá grave.
void testRackChorusVoice()
{
    std::cout << "chorus voz 1: atraso oposto, grave e volume\n";
    auto wet = prepared<StereoChorus>({{"rate", 1.0f}, {"depth", 1.0f}, {"mix", 1.0f}, {"voice", 1.0f}});
    const std::size_t spacing = 1200;
    std::vector<float> left(spacing * 40, 0.0f);
    for (std::size_t i = 0; i < left.size(); i += spacing) left[i] = 1.0f;
    std::vector<float> right = left;
    runStereo(wet, left, right);
    double shortest = 1e9, longest = 0, worstSum = 0;
    const auto delayMs = [&](const std::vector<float>& x, std::size_t start) {
        const auto first = x.begin() + static_cast<std::ptrdiff_t>(start);
        return double(std::max_element(first, first + static_cast<std::ptrdiff_t>(spacing)) - first) / kSampleRate * 1000.0;
    };
    for (std::size_t start = 0; start < left.size(); start += spacing)
    {
        const double l = delayMs(left, start), r = delayMs(right, start);
        shortest = std::min({shortest, l, r});
        longest = std::max({longest, l, r});
        // O LFO anda um pouco entre as duas leituras: folga de 0,2 ms.
        worstSum = std::max(worstSum, std::abs(l + r - 24.0));
    }
    check(shortest > 7.9 && shortest < 8.3 && longest > 15.7 && longest < 16.1, "a copia anda entre 8 e 16 ms");
    check(worstSum < 0.2, "quando um lado cresce, o outro diminui");

    const auto levelDb = [&](float voice, const std::vector<float>& input) {
        auto chorus = prepared<StereoChorus>({{"rate", 1.0f}, {"voice", voice}});
        std::vector<float> l = input, r = input;
        runStereo(chorus, l, r);
        return 10.0 * std::log10((energy(l, 4800) + energy(r, 4800)) / (2.0 * energy(input, 4800)));
    };
    std::vector<float> low(96000);
    for (std::size_t i = 0; i < low.size(); ++i) low[i] = float(0.3 * std::sin(6.2832 * 110.0 * double(i) / kSampleRate));
    check(levelDb(1.0f, low) > -2.0 && levelDb(0.0f, low) < -8.0, "o la grave passa na voz 1 e some na voz 0");
    check(std::abs(levelDb(1.0f, noise(96000))) < 0.7, "o volume nao muda ao ligar");
}

void testPingPongAlternates()
{
    std::cout << "ping-pong alterna os lados\n";
    auto delay = prepared<PingPongDelay>({{"time", 0.1f}, {"feedback", 0.5f}, {"mix", 1.0f}});
    std::vector<float> left(48000, 0.0f), right(48000, 0.0f);
    left[0] = right[0] = 1.0f;
    runStereo(delay, left, right);
    const std::size_t t = 4800;
    checkClose(left[t], 1.0f, "primeiro eco a esquerda, cheio");
    checkClose(right[t], 0.0f, "nada a direita no primeiro eco");
    checkClose(right[2 * t], 0.5f, "segundo eco a direita, com o feedback");
    checkClose(left[2 * t], 0.0f, "nada a esquerda no segundo eco");
    checkClose(left[3 * t], 0.25f, "terceiro eco de volta a esquerda");
    float stray = 0;
    for (std::size_t i = 1; i < left.size(); ++i)
        if (i % t != 0) stray = std::max({stray, std::abs(left[i]), std::abs(right[i])});
    check(stray == 0.0f, "nenhum som fora dos ecos");
}

// Voz 1: Mix de potência igual, como no eco alternado da referência, e Time que
// cruza em vez de saltar.
void testPingPongVoice()
{
    std::cout << "ping-pong voz 1: niveis medidos na referencia e Time sem estalo\n";
    struct Level { float mix; double dryDb, echoDb; };
    for (const double rate : {44100.0, 48000.0, 96000.0})
        for (const Level& level : {Level{0.2f, -0.4, -10.2}, Level{0.5f, -3.0, -3.0}})
        {
            PingPongDelay delay;
            for (const auto& [id, value] : {std::pair{"time", 0.3f}, {"feedback", 0.5f}, {"mix", level.mix}, {"voice", 1.0f}})
                delay.findParameter(id)->setValue(value);
            delay.prepare(rate, kBlock);
            const auto t = static_cast<std::size_t>(std::lround(0.3 * rate));
            std::vector<float> left(4 * t, 0.0f), right(4 * t, 0.0f);
            left[0] = right[0] = 1.0f;
            runStereo(delay, left, right);
            const auto db = [](float x) { return 20.0 * std::log10(std::abs(x) + 1e-9); };
            check(std::abs(db(left[0]) - level.dryDb) < 0.15 && left[0] == right[0], "guitarra no nivel medido");
            check(std::abs(db(left[t]) - level.echoDb) < 0.15 && right[t] == 0.0f, "primeiro eco a esquerda, no nivel medido");
            check(std::abs(db(right[2 * t]) - level.echoDb + 6.02) < 0.15 && left[2 * t] == 0.0f, "segundo eco a direita");
        }

    // Um estalo é uma quina: aparece na segunda diferença entre amostras.
    const auto sharpest = [](float voice) {
        auto delay = prepared<PingPongDelay>({{"time", 0.25f}, {"feedback", 0.3f}, {"mix", 0.5f}, {"voice", voice}});
        float worst = 0.0f, last = 0.0f, before = 0.0f;
        for (int block = 0; block < 1500; ++block)
        {
            if (block > 600 && block % 60 == 0) delay.findParameter("time")->setValue(block % 120 == 0 ? 0.25f : 0.4137f);
            std::vector<float> left(kBlock), right;
            for (std::size_t i = 0; i < left.size(); ++i)
                left[i] = 0.3f * static_cast<float>(std::sin(6.283185307 * 330.0 * (block * double(kBlock) + double(i)) / kSampleRate));
            right = left;
            delay.processStereo(left, right);
            for (const float x : left)
            {
                if (block > 500) worst = std::max(worst, std::abs(x - 2.0f * last + before));
                before = last;
                last = x;
            }
        }
        return worst;
    };
    check(sharpest(0.0f) > 0.012f, "a voz antiga estala ao girar o Time");
    check(sharpest(1.0f) < 0.002f, "a voz 1 nao estala");

    // O tamanho do bloco e um reset não mudam a saída.
    const std::vector<float> input = noise(48000);
    auto whole = prepared<PingPongDelay>({{"voice", 1.0f}});
    std::vector<float> l = input, r = input;
    whole.processStereo(l, r);
    auto cut = prepared<PingPongDelay>({{"voice", 1.0f}});
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<float> a = input, b = input;
        runStereo(cut, a, b);
        check(a == l && b == r, pass == 0 ? "mesmo som em qualquer bloco" : "reset volta ao inicio");
        cut.reset();
    }
}

void testResetSilences()
{
    std::cout << "reset apaga caudas\n";
    auto hall = prepared<StereoHall>({{"mix", 1.0f}});
    auto delay = prepared<PingPongDelay>({{"mix", 1.0f}});
    auto chorus = prepared<StereoChorus>({{"mix", 1.0f}});
    std::vector<float> left = noise(9600), right = left;
    runStereo(hall, left, right);
    runStereo(delay, left, right);
    runStereo(chorus, left, right);
    hall.reset();
    delay.reset();
    chorus.reset();
    std::vector<float> l(9600, 0.0f), r(9600, 0.0f);
    runStereo(hall, l, r);
    runStereo(delay, l, r);
    runStereo(chorus, l, r);
    check(energy(l, 0) + energy(r, 0) == 0.0, "silencio depois do reset");
}

// ------------------------------------------------------------------ na cadeia

std::unique_ptr<GainProcessor> gain(float value)
{
    auto module = std::make_unique<GainProcessor>();
    module->setGain(value);
    return module;
}

std::pair<std::vector<float>, std::vector<float>> runChain(ModuleChain& chain, std::size_t frames)
{
    chain.prepare(kSampleRate, static_cast<int>(kBlock));
    const auto input = noise(frames);
    std::vector<float> left, right;
    std::vector<float> l, r;
    r.reserve(kBlock);
    for (std::size_t start = 0; start < frames; start += kBlock)
    {
        l.assign(input.begin() + static_cast<long>(start), input.begin() + static_cast<long>(start + kBlock));
        chain.processStereo(l, r);
        left.insert(left.end(), l.begin(), l.end());
        right.insert(right.end(), r.begin(), r.end());
    }
    return {left, right};
}

void testChainOpensStereo()
{
    std::cout << "a cadeia abre o estereo no efeito\n";
    // Ganho antes (mono), chorus estéreo, delay comum depois: o delay ganha
    // um clone para R e preserva a diferença entre os lados.
    ModuleChain chain;
    chain.add(gain(0.8f));
    chain.add(std::make_unique<StereoChorus>());
    chain.add(std::make_unique<Delay>());
    auto [left, right] = runChain(chain, 48000);
    double side = 0, total = 0;
    for (std::size_t i = 24000; i < left.size(); ++i)
    {
        side += double(left[i] - right[i]) * (left[i] - right[i]);
        total += double(left[i]) * left[i];
    }
    check(side > 0.01 * total, "L e R continuam diferentes depois do delay");

    // Sem efeito estéreo, a cadeia segue mono.
    ModuleChain plain;
    plain.add(gain(0.8f));
    plain.add(std::make_unique<Delay>());
    auto [pl, pr] = runChain(plain, 9600);
    check(pl == pr, "cadeia sem efeito estereo tem L igual a R");

    // O mesmo chorus sozinho dá o mesmo L/R que o módulo avulso.
    ModuleChain single;
    single.add(std::make_unique<StereoChorus>());
    auto [sl, sr] = runChain(single, 9600);
    auto loose = prepared<StereoChorus>();
    std::vector<float> ll = noise(9600), lr = ll;
    runStereo(loose, ll, lr);
    check(sl == ll && sr == lr, "na cadeia o efeito soa igual ao avulso");
}

void testBypassedEffectKeepsDry()
{
    std::cout << "efeito estereo desligado\n";
    ModuleChain chain;
    chain.add(std::make_unique<StereoHall>());
    chain.add(gain(0.5f));
    chain.setBypassed(0, true);
    auto [left, right] = runChain(chain, 9600);
    const auto input = noise(9600);
    float worst = 0;
    for (std::size_t i = 0; i < input.size(); ++i)
        worst = std::max({worst, std::abs(left[i] - 0.5f * input[i]), std::abs(right[i] - 0.5f * input[i])});
    check(worst < 1e-6f, "bypass: L = R = seco");
}

void testInsideLaneIsMono()
{
    std::cout << "efeito estereo dentro de um caminho paralelo\n";
    ModuleChain chain;
    chain.add(std::make_unique<ParallelMarker>(ParallelMarker::Kind::Split));
    chain.add(std::make_unique<StereoChorus>());
    chain.add(std::make_unique<ParallelMarker>(ParallelMarker::Kind::Branch));
    chain.add(gain(1.0f));
    chain.add(std::make_unique<ParallelMarker>(ParallelMarker::Kind::Merge));
    auto [left, right] = runChain(chain, 9600);
    check(left == right, "no caminho o efeito usa a saida mono");
    check(energy(left, 4800) > 0, "e o sinal passa");
}

void testTailRoute()
{
    std::cout << "rota da cauda na troca de rig\n";
    ModuleChain chorusFirst;
    chorusFirst.add(std::make_unique<StereoChorus>());
    chorusFirst.add(std::make_unique<Delay>());
    chorusFirst.prepare(kSampleRate, static_cast<int>(kBlock));
    const auto route = chorusFirst.tailRoute();
    check(route.first == 1 && route.stereo, "cauda no delay, ja em estereo");

    ModuleChain hallFirst;
    hallFirst.add(std::make_unique<StereoHall>());
    hallFirst.add(std::make_unique<Delay>());
    hallFirst.prepare(kSampleRate, static_cast<int>(kBlock));
    const auto hallRoute = hallFirst.tailRoute();
    check(hallRoute.first == 0 && !hallRoute.stereo, "cauda comeca no hall, que abre o estereo");
}
} // namespace

int main()
{
    testWideAndMonoSafe();
    testChordMonoSum();
    testWidthZeroIsMono();
    testMixZeroIsDry();
    testMonoPathMatchesStereo();
    testRackChorusVoice();
    testPingPongAlternates();
    testPingPongVoice();
    testResetSilences();
    testChainOpensStereo();
    testBypassedEffectKeepsDry();
    testInsideLaneIsMono();
    testTailRoute();
    return reportResults();
}
