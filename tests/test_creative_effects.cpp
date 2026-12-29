// Testes do Ring Modulator, do Frequency Shifter e do Auto Pan: o anel gera
// soma e diferença, o shifter desloca com a imagem bem abaixo, e o auto pan
// alterna L/R com potência constante sem derrubar a soma mono.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "AutoPan.h"
#include "FrequencyShifter.h"
#include "ModulationEffects.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;
constexpr std::size_t kSecond = 48000;

std::vector<float> sine(double frequency, double amplitude, std::size_t length)
{
    std::vector<float> signal(length);
    for (std::size_t i = 0; i < length; ++i)
        signal[i] = static_cast<float>(amplitude * std::sin(kTwoPi * frequency * static_cast<double>(i) / kSampleRate));
    return signal;
}

std::vector<float> noise(std::size_t length, float amplitude, std::uint32_t seed = 12345)
{
    std::vector<float> signal(length);
    for (float& x : signal)
    {
        seed = seed * 1664525u + 1013904223u;
        x = amplitude * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
    }
    return signal;
}

// Amplitude de uma senoide de frequência f em count amostras a partir de from
// (DFT de um ponto). Com count = 1 s, frequências inteiras são ortogonais.
double amplitudeAt(const std::vector<float>& x, std::size_t from, std::size_t count, double f)
{
    double re = 0.0, im = 0.0;
    for (std::size_t n = 0; n < count; ++n)
    {
        const double angle = kTwoPi * f * static_cast<double>(n) / kSampleRate;
        re += x[from + n] * std::cos(angle);
        im += x[from + n] * std::sin(angle);
    }
    return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(count);
}

double rms(const std::vector<float>& x, std::size_t from, std::size_t count)
{
    double sum = 0.0;
    for (std::size_t n = from; n < from + count; ++n) sum += static_cast<double>(x[n]) * x[n];
    return std::sqrt(sum / static_cast<double>(count));
}

bool finiteAndBounded(const std::vector<float>& x, float limit)
{
    return std::all_of(x.begin(), x.end(), [limit](float v) { return std::isfinite(v) && std::abs(v) <= limit; });
}

void set(AudioModule& module, const char* id, float value)
{
    module.findParameter(id)->setValue(value);
}

// Processa em blocos de 256, como a cadeia faria.
void render(AudioModule& module, std::vector<float>& buffer)
{
    std::vector<float> block;
    for (std::size_t start = 0; start < buffer.size(); start += 256)
    {
        const std::size_t count = std::min<std::size_t>(256, buffer.size() - start);
        block.assign(buffer.begin() + static_cast<long>(start), buffer.begin() + static_cast<long>(start + count));
        module.process(block);
        std::copy(block.begin(), block.end(), buffer.begin() + static_cast<long>(start));
    }
}

void renderStereo(AudioModule& module, std::vector<float>& left, std::vector<float>& right)
{
    std::vector<float> l, r;
    for (std::size_t start = 0; start < left.size(); start += 256)
    {
        const std::size_t count = std::min<std::size_t>(256, left.size() - start);
        l.assign(left.begin() + static_cast<long>(start), left.begin() + static_cast<long>(start + count));
        r.assign(right.begin() + static_cast<long>(start), right.begin() + static_cast<long>(start + count));
        module.processStereo(l, r);
        std::copy(l.begin(), l.end(), left.begin() + static_cast<long>(start));
        std::copy(r.begin(), r.end(), right.begin() + static_cast<long>(start));
    }
}

std::string num(double value)
{
    return " (" + std::to_string(value) + ")";
}

double db(double ratio)
{
    return 20.0 * std::log10(std::max(ratio, 1e-12));
}

// ---------------------------------------------------------------------------

void testRingModulator()
{
    std::cout << "RingModulator\n";
    {
        // Anel: 1 kHz × 440 Hz = 560 Hz + 1440 Hz, a meia amplitude, sem o 1 kHz.
        RingModulator ring;
        ring.prepare(kSampleRate, 256);
        auto x = sine(1000.0, 1.0, kSecond + 4800);
        render(ring, x);
        const double low = amplitudeAt(x, 4800, kSecond, 560.0);
        const double high = amplitudeAt(x, 4800, kSecond, 1440.0);
        const double carrierLeak = amplitudeAt(x, 4800, kSecond, 1000.0);
        check(std::abs(low - 0.5) < 0.01, "anel: diferença 560 Hz a meia amplitude" + num(low));
        check(std::abs(high - 0.5) < 0.01, "anel: soma 1440 Hz a meia amplitude" + num(high));
        check(carrierLeak < 1e-3, "anel: a entrada some da saída" + num(carrierLeak));
    }
    {
        // Mix zero é o sinal seco.
        RingModulator ring;
        set(ring, "mix", 0.0f);
        ring.prepare(kSampleRate, 256);
        const auto dry = noise(9600, 0.5f);
        auto x = dry;
        render(ring, x);
        float diff = 0.0f;
        for (std::size_t i = 0; i < x.size(); ++i) diff = std::max(diff, std::abs(x[i] - dry[i]));
        check(diff < 1e-6f, "mix 0 devolve o seco");
    }
    {
        // Resonator +: picos nos múltiplos da frequência, vale no meio.
        // Resonator −: o contrário (meia volta de fase por período).
        for (int mode : {2, 3})
        {
            RingModulator ring;
            set(ring, "mode", static_cast<float>(mode));
            set(ring, "frequency", 200.0f);
            set(ring, "resonance", 0.9f);
            ring.prepare(kSampleRate, 256);
            auto atPeak = sine(mode == 2 ? 200.0 : 300.0, 0.5, kSecond * 2);
            auto atNotch = sine(mode == 2 ? 300.0 : 200.0, 0.5, kSecond * 2);
            render(ring, atPeak);
            ring.reset();
            render(ring, atNotch);
            const double peakGain = amplitudeAt(atPeak, kSecond, kSecond, mode == 2 ? 200.0 : 300.0) / 0.5;
            const double notchGain = amplitudeAt(atNotch, kSecond, kSecond, mode == 2 ? 300.0 : 200.0) / 0.5;
            const std::string name = mode == 2 ? "resonator +" : "resonator -";
            check(std::abs(peakGain - 1.0) < 0.05, name + ": ganho unitário no pico" + num(peakGain));
            check(notchGain < 0.1, name + ": vale entre os picos" + num(notchGain));
            check(ring.tailSilenceSeconds() > 0.0, name + ": declara cauda");
        }
    }
    {
        // Frequency Mod é um vibrato: a energia continua perto do 1 kHz.
        RingModulator ring;
        set(ring, "mode", 1.0f);
        set(ring, "frequency", 5.0f);
        ring.prepare(kSampleRate, 256);
        auto x = sine(1000.0, 0.5, kSecond + 4800);
        render(ring, x);
        check(std::abs(rms(x, 4800, kSecond) - 0.5 / std::sqrt(2.0)) < 0.02, "frequency mod preserva o nível");
    }
    {
        // Sample & hold: a mesma sequência depois do reset.
        RingModulator ring;
        set(ring, "source", 2.0f);
        set(ring, "depth", 1.0f);
        set(ring, "rate", 10.0f);
        ring.prepare(kSampleRate, 256);
        const auto input = noise(kSecond, 0.5f);
        auto first = input, second = input;
        render(ring, first);
        ring.reset();
        render(ring, second);
        check(first == second, "reset repete a sequência do sample & hold");
        check(first != input, "sample & hold modula");
    }
    {
        // 30 s em cada modo e fonte, com modulação máxima: finito e limitado.
        bool ok = true;
        for (int mode = 0; mode < 4; ++mode)
            for (int source = 0; source < 3; ++source)
            {
                RingModulator ring;
                set(ring, "mode", static_cast<float>(mode));
                set(ring, "source", static_cast<float>(source));
                set(ring, "depth", 1.0f);
                set(ring, "resonance", 0.95f);
                set(ring, "frequency", 60.0f);
                set(ring, "rate", 7.0f);
                ring.prepare(kSampleRate, 256);
                auto x = noise(kSecond * 30, 0.9f, static_cast<std::uint32_t>(mode * 3 + source + 1));
                render(ring, x);
                ok = ok && finiteAndBounded(x, 4.0f);
            }
        check(ok, "30 s em todos os modos e fontes: finito e limitado");
    }
    {
        // Sem prepare, process não quebra.
        RingModulator ring;
        auto x = sine(1000.0, 0.5, 512);
        ring.process(x);
        check(finiteAndBounded(x, 1.0f), "process antes do prepare é seguro");
        check(ring.name() == std::string("RingModulator") && !ring.isStereo(), "nome e mono");
    }
}

// ---------------------------------------------------------------------------

void testFrequencyShifter()
{
    std::cout << "FrequencyShifter\n";
    {
        // A rede é 90° nas taxas comuns.
        bool ok = true;
        for (double rate : {22050.0, 44100.0, 48000.0, 96000.0, 192000.0})
        {
            std::array<double, 2 * FrequencyShifter::kSections> c{};
            ok = ok && FrequencyShifter::designQuadrature(rate, c) && std::is_sorted(c.begin(), c.end());
        }
        std::array<double, 2 * FrequencyShifter::kSections> c{};
        check(ok, "coeficientes válidos e crescentes de 22 a 192 kHz");
        check(!FrequencyShifter::designQuadrature(100.0, c), "taxa inútil recusada");
    }
    {
        // Up 100 Hz: 1 kHz vira 1100 Hz, imagem em 900 Hz muito abaixo.
        FrequencyShifter shifter;
        shifter.prepare(kSampleRate, 256);
        auto x = sine(1000.0, 0.5, kSecond + 4800);
        render(shifter, x);
        const double up = amplitudeAt(x, 4800, kSecond, 1100.0);
        const double image = amplitudeAt(x, 4800, kSecond, 900.0);
        const double original = amplitudeAt(x, 4800, kSecond, 1000.0);
        check(std::abs(up - 0.5) < 0.01, "up: 1 kHz vai a 1100 Hz" + num(up));
        check(db(up / image) > 60.0, "up: imagem > 60 dB abaixo" + num(db(up / image)));
        check(db(up / original) > 60.0, "up: nada sobra em 1 kHz" + num(db(up / original)));
    }
    {
        // Down 250 Hz a 96 kHz: a rede é redesenhada para a taxa.
        FrequencyShifter shifter;
        set(shifter, "mode", 1.0f);
        set(shifter, "frequency", 250.0f);
        shifter.prepare(96000.0, 256);
        std::vector<float> x(96000 * 2);
        for (std::size_t i = 0; i < x.size(); ++i) x[i] = 0.5f * static_cast<float>(std::sin(kTwoPi * 1000.0 * i / 96000.0));
        render(shifter, x);
        // DFT a 96 kHz: reescala a frequência para a convenção de 48 kHz.
        const double down = amplitudeAt(x, 96000, 96000, 750.0 / 2.0);
        const double image = amplitudeAt(x, 96000, 96000, 1250.0 / 2.0);
        check(std::abs(down - 0.5) < 0.01, "down a 96 kHz: 1 kHz vai a 750 Hz" + num(down));
        check(db(down / image) > 60.0, "down a 96 kHz: imagem > 60 dB abaixo" + num(db(down / image)));
    }
    {
        // Up & Down: as duas bandas a meio nível.
        FrequencyShifter shifter;
        set(shifter, "mode", 2.0f);
        shifter.prepare(kSampleRate, 256);
        auto x = sine(1000.0, 1.0, kSecond + 4800);
        render(shifter, x);
        const double a = amplitudeAt(x, 4800, kSecond, 900.0), b = amplitudeAt(x, 4800, kSecond, 1100.0);
        check(std::abs(a - 0.5) < 0.01 && std::abs(b - 0.5) < 0.01, "up & down: 900 e 1100 Hz a meio nível");
    }
    {
        // Stereo: esquerda desce, direita sobe; em mono, as duas bandas.
        FrequencyShifter shifter;
        set(shifter, "mode", 3.0f);
        shifter.prepare(kSampleRate, 256);
        auto l = sine(1000.0, 0.5, kSecond + 4800), r = l;
        renderStereo(shifter, l, r);
        check(db(amplitudeAt(l, 4800, kSecond, 900.0) / amplitudeAt(l, 4800, kSecond, 1100.0)) > 60.0,
              "stereo: esquerda desce");
        check(db(amplitudeAt(r, 4800, kSecond, 1100.0) / amplitudeAt(r, 4800, kSecond, 900.0)) > 60.0,
              "stereo: direita sobe");
        FrequencyShifter mono;
        set(mono, "mode", 3.0f);
        mono.prepare(kSampleRate, 256);
        auto m = sine(1000.0, 1.0, kSecond + 4800);
        render(mono, m);
        const double a = amplitudeAt(m, 4800, kSecond, 900.0), b = amplitudeAt(m, 4800, kSecond, 1100.0);
        check(std::abs(a - 0.5) < 0.01 && std::abs(b - 0.5) < 0.01, "stereo em mono: as duas bandas, sem cancelar");
        check(shifter.isStereo() && shifter.name() == std::string("FrequencyShifter"), "nome e estéreo");
    }
    {
        // Deslocamento quase zero: o 1 kHz passa inteiro; mix 0 é o seco exato.
        FrequencyShifter shifter;
        set(shifter, "frequency", 0.01f);
        shifter.prepare(kSampleRate, 256);
        auto x = sine(1000.0, 0.5, kSecond + 4800);
        render(shifter, x);
        const double level = amplitudeAt(x, 4800, kSecond, 1000.0);
        check(std::abs(level - 0.5) < 0.005, "shift ~0 mantém o 1 kHz" + num(level));
        FrequencyShifter dryShifter;
        set(dryShifter, "mix", 0.0f);
        dryShifter.prepare(kSampleRate, 256);
        const auto dry = noise(9600, 0.5f);
        auto y = dry;
        render(dryShifter, y);
        check(y == dry, "mix 0 devolve o seco");
    }
    {
        // Mix de potência igual (voz 1): no meio do curso o volume não muda. O
        // linear, dos presets salvos, tira 3 dB.
        const auto change = [](float voice, float mode) {
            FrequencyShifter shifter;
            set(shifter, "frequency", 3.0f);
            set(shifter, "mode", mode);
            set(shifter, "mix", 0.5f);
            set(shifter, "voice", voice);
            shifter.prepare(kSampleRate, 256);
            const auto input = noise(kSecond * 2, 0.5f);
            auto l = input, r = input;
            renderStereo(shifter, l, r);
            double in = 0.0, out = 0.0;
            for (std::size_t i = 4800; i < input.size(); ++i)
            {
                in += 2.0 * input[i] * input[i];
                out += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
            }
            return 0.5 * db(out / in);
        };
        for (const float mode : {0.0f, 1.0f, 3.0f})
        {
            check(std::abs(change(1.0f, mode)) < 0.3, "voz 1: Mix no meio nao baixa o volume" + num(change(1.0f, mode)));
            check(std::abs(change(0.0f, mode) + 3.0) < 0.3, "voz 0: Mix linear de antes" + num(change(0.0f, mode)));
        }
        FrequencyShifter dry;
        set(dry, "voice", 1.0f);
        set(dry, "mix", 0.0f);
        dry.prepare(kSampleRate, 256);
        const auto input = noise(9600, 0.5f);
        auto y = input;
        render(dry, y);
        check(y == input, "voz 1: mix 0 devolve o seco");
    }
    {
        // Feedback: aparece o segundo deslocamento (1200 Hz) a feedback vezes o primeiro.
        FrequencyShifter shifter;
        set(shifter, "feedback", 0.5f);
        shifter.prepare(kSampleRate, 256);
        auto x = sine(1000.0, 0.5, kSecond + 4800);
        render(shifter, x);
        const double first = amplitudeAt(x, 4800, kSecond, 1100.0);
        const double second = amplitudeAt(x, 4800, kSecond, 1200.0);
        check(std::abs(second / first - 0.5) < 0.03, "feedback: cada volta a feedback vezes a anterior" + num(second / first));
    }
    {
        // Reset volta ao estado inicial.
        FrequencyShifter shifter;
        shifter.prepare(kSampleRate, 256);
        const auto input = noise(4800, 0.5f);
        auto first = input, second = input;
        render(shifter, first);
        shifter.reset();
        render(shifter, second);
        check(first == second, "reset devolve o estado inicial");
    }
    {
        // 30 s de ruído com feedback máximo e frequência alta, nos 4 modos.
        bool ok = true;
        for (int mode = 0; mode < 4; ++mode)
        {
            FrequencyShifter shifter;
            set(shifter, "mode", static_cast<float>(mode));
            set(shifter, "feedback", 0.7f);
            set(shifter, "frequency", 3000.0f);
            shifter.prepare(kSampleRate, 256);
            auto l = noise(kSecond * 30, 0.9f, static_cast<std::uint32_t>(mode + 7)), r = noise(kSecond * 30, 0.9f, 99);
            renderStereo(shifter, l, r);
            ok = ok && finiteAndBounded(l, 8.0f) && finiteAndBounded(r, 8.0f);
        }
        check(ok, "30 s com feedback máximo: finito e limitado");
        FrequencyShifter unprepared;
        auto x = sine(1000.0, 0.5, kSecond + 4800);
        unprepared.process(x);
        check(amplitudeAt(x, 4800, kSecond, 1100.0) > 0.45, "process antes do prepare já desloca (rede de 48 kHz)");
    }
}

// ---------------------------------------------------------------------------

// Constante nos dois lados: a saída é o próprio ganho de cada lado.
void panDc(AutoPan& pan, std::size_t length, std::vector<float>& l, std::vector<float>& r, float level = 0.5f)
{
    l.assign(length, level);
    r.assign(length, level);
    renderStereo(pan, l, r);
}

void testAutoPan()
{
    std::cout << "AutoPan\n";
    {
        // Rate 1 Hz, senoide: começa à esquerda, meio segundo depois à direita.
        AutoPan pan;
        set(pan, "rate", 1.0f);
        pan.prepare(kSampleRate, 256);
        std::vector<float> l, r;
        panDc(pan, kSecond * 2, l, r);
        const auto at = [&](double seconds) { return static_cast<std::size_t>(seconds * kSampleRate); };
        check(l[at(0.0)] > 0.7f && r[at(0.0)] < 0.01f, "começa à esquerda");
        check(r[at(0.5)] > 0.7f && l[at(0.5)] < 0.01f, "em meio ciclo, à direita");
        check(l[at(1.0)] > 0.7f && r[at(1.0)] < 0.01f, "um ciclo depois, de volta à esquerda");
        check(std::abs(l[at(0.25)] - r[at(0.25)]) < 0.01f, "um quarto de ciclo: centro");

        // Potência constante: L² + R² não muda; a soma mono cai no máximo 3 dB.
        double powerError = 0.0, monoMin = 1e9, monoMax = 0.0;
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            powerError = std::max(powerError, std::abs(l[i] * l[i] + r[i] * r[i] - 0.5));
            const double mono = 0.5 * (l[i] + r[i]) / 0.5;
            monoMin = std::min(monoMin, mono);
            monoMax = std::max(monoMax, mono);
        }
        check(powerError < 1e-4, "lei de potência constante" + num(powerError));
        check(db(monoMin) > -3.1 && db(monoMax) < 0.01,
              "soma mono entre -3 e 0 dB" + num(db(monoMin)) + num(db(monoMax)));
    }
    {
        // Depth 0: centro, estéreo passa intacto.
        AutoPan pan;
        set(pan, "depth", 0.0f);
        pan.prepare(kSampleRate, 256);
        const auto dryL = noise(9600, 0.5f, 1), dryR = noise(9600, 0.5f, 2);
        auto l = dryL, r = dryR;
        renderStereo(pan, l, r);
        float diff = 0.0f;
        for (std::size_t i = 0; i < l.size(); ++i)
            diff = std::max({diff, std::abs(l[i] - dryL[i]), std::abs(r[i] - dryR[i])});
        check(diff < 1e-5f, "depth 0 deixa no centro, sem mudar o estéreo" + num(diff));
    }
    {
        // Direção invertida começa à direita; position com depth 0 fixa o lado.
        AutoPan pan;
        set(pan, "direction", 1.0f);
        pan.prepare(kSampleRate, 256);
        std::vector<float> l, r;
        panDc(pan, 480, l, r);
        check(r[0] > 0.7f && l[0] < 0.01f, "direction 1 começa à direita");
        AutoPan fixed;
        set(fixed, "depth", 0.0f);
        set(fixed, "position", 1.0f);
        fixed.prepare(kSampleRate, 256);
        panDc(fixed, 480, l, r);
        check(r.back() > 0.7f && l.back() < 1e-3f, "position 1 com depth 0: todo à direita");
    }
    {
        // A mono é a soma (L + R)/2 do estéreo com a mesma entrada.
        AutoPan stereo, mono;
        for (AudioModule* m : {static_cast<AudioModule*>(&stereo), static_cast<AudioModule*>(&mono)})
        {
            set(*m, "rate", 3.0f);
            set(*m, "shape", 1.0f);
            m->prepare(kSampleRate, 256);
        }
        const auto input = noise(kSecond, 0.5f);
        auto l = input, r = input, m = input;
        renderStereo(stereo, l, r);
        render(mono, m);
        float diff = 0.0f;
        for (std::size_t i = 0; i < m.size(); ++i) diff = std::max(diff, std::abs(m[i] - 0.5f * (l[i] + r[i])));
        check(diff < 1e-6f, "process mono é a soma mono do estéreo");
        // Na soma, o tremolo é no máximo 3 dB, no dobro do rate.
        double lo = 1e9, hi = 0.0;
        auto tone = sine(1000.0, 0.5, kSecond);
        render(mono, tone);
        for (std::size_t w = 0; w + 480 <= tone.size(); w += 480)
        {
            const double level = rms(tone, w, 480);
            lo = std::min(lo, level);
            hi = std::max(hi, level);
        }
        check(db(hi / lo) < 3.2, "soma mono oscila no máximo ~3 dB" + num(db(hi / lo)));
    }
    {
        // Onda quadrada sem clique: a rampa de 2 ms segura o degrau.
        AutoPan pan;
        set(pan, "shape", 2.0f);
        set(pan, "rate", 10.0f);
        pan.prepare(kSampleRate, 256);
        std::vector<float> l, r;
        panDc(pan, kSecond, l, r);
        float jump = 0.0f;
        for (std::size_t i = 1; i < l.size(); ++i) jump = std::max({jump, std::abs(l[i] - l[i - 1]), std::abs(r[i] - r[i - 1])});
        check(jump < 0.02f, "quadrada sem degrau" + num(jump));
        check(*std::max_element(r.begin(), r.end()) > 0.7f && *std::max_element(l.begin(), l.end()) > 0.7f,
              "quadrada chega aos dois lados");
    }
    {
        // Saída -6 dB no centro: metade.
        AutoPan pan;
        set(pan, "output", -6.0206f);
        set(pan, "depth", 0.0f);
        pan.prepare(kSampleRate, 256);
        std::vector<float> l, r;
        panDc(pan, 480, l, r, 1.0f);
        check(std::abs(l.back() - 0.5f) < 1e-3f && std::abs(r.back() - 0.5f) < 1e-3f, "output -6 dB");
    }
    {
        // Single: um ciclo e para no fim do caminho (direita); reset recomeça.
        AutoPan pan;
        set(pan, "trigger", 1.0f);
        set(pan, "shape", 3.0f); // dente de serra: termina à direita
        set(pan, "rate", 2.0f);
        pan.prepare(kSampleRate, 256);
        std::vector<float> l, r;
        panDc(pan, kSecond, l, r);
        check(r.back() > 0.7f && l.back() < 1e-3f && std::abs(r[kSecond * 3 / 4] - r.back()) < 1e-6f, "single segura no fim");
        pan.reset();
        panDc(pan, 480, l, r);
        check(l[0] > 0.7f, "reset recomeça o ciclo");
    }
    {
        // Manual: espera no início até o retrigger mudar.
        AutoPan pan;
        set(pan, "trigger", 3.0f);
        set(pan, "rate", 2.0f);
        pan.prepare(kSampleRate, 256);
        std::vector<float> l, r;
        panDc(pan, kSecond / 2, l, r);
        check(l.back() > 0.7f && r.back() < 1e-3f, "manual espera à esquerda");
        set(pan, "retrigger", 1.0f);
        panDc(pan, kSecond / 4, l, r);
        check(r.back() > 0.69f && l.back() < 0.01f, "retrigger roda o ciclo");
    }
    {
        // Envelope como fonte: sinal forte vai à direita, silêncio à esquerda.
        AutoPan pan;
        set(pan, "source", 1.0f);
        pan.prepare(kSampleRate, 256);
        std::vector<float> l, r;
        panDc(pan, 4800, l, r, 1.0f);
        check(r.back() > 1.3f && l.back() < 0.05f, "envelope alto: direita");
        panDc(pan, kSecond, l, r, 1e-4f);
        check(l.back() > 1.3e-4f && r.back() < 1e-5f, "envelope baixo: esquerda");
    }
    {
        // Envelope como gatilho: um ciclo por ataque.
        AutoPan pan;
        set(pan, "trigger", 2.0f);
        set(pan, "shape", 3.0f);
        set(pan, "rate", 4.0f);
        pan.prepare(kSampleRate, 256);
        std::vector<float> l, r;
        panDc(pan, kSecond / 2, l, r, 1e-4f);
        check(l.back() > 1e-4f && r.back() < 1e-6f, "envelope sem ataque: espera");
        panDc(pan, kSecond / 8, l, r, 0.5f);
        check(std::abs(l.back() - r.back()) < 0.05f, "ataque dispara: meio ciclo no centro");
    }
    {
        // Reset reproduz a renderização de uma instância nova.
        AutoPan fresh, reused;
        for (AutoPan* p : {&fresh, &reused})
        {
            set(*p, "rate", 1.7f);
            p->prepare(kSampleRate, 256);
        }
        std::vector<float> l, r, l2, r2;
        panDc(reused, 12345, l, r);
        reused.reset();
        panDc(reused, kSecond, l, r);
        panDc(fresh, kSecond, l2, r2);
        check(l == l2 && r == r2, "reset volta ao início");
    }
    {
        // 30 s em todas as formas, rate máximo, ruído: finito e limitado.
        bool ok = true;
        for (int shape = 0; shape < 7; ++shape)
        {
            AutoPan pan;
            set(pan, "shape", static_cast<float>(shape));
            set(pan, "rate", 20.0f);
            set(pan, "output", 12.0f);
            pan.prepare(kSampleRate, 256);
            auto l = noise(kSecond * 30, 0.9f, static_cast<std::uint32_t>(shape + 3)), r = noise(kSecond * 30, 0.9f, 77);
            renderStereo(pan, l, r);
            ok = ok && finiteAndBounded(l, 0.9f * 1.415f * 3.99f) && finiteAndBounded(r, 0.9f * 1.415f * 3.99f);
            const float shapeStart = AutoPan::waveAt(shape, 0.0f);
            ok = ok && shapeStart >= -1.0f && shapeStart <= 1.0f;
        }
        check(ok, "30 s em todas as formas: finito e limitado");
        AutoPan unprepared;
        std::vector<float> l(256, 0.5f), r(256, 0.5f);
        unprepared.processStereo(l, r);
        check(std::all_of(l.begin(), l.end(), [](float v) { return std::isfinite(v); }), "processStereo antes do prepare é seguro");
        check(unprepared.isStereo() && unprepared.name() == std::string("AutoPan"), "nome e estéreo");
    }
}
}

int main()
{
    testRingModulator();
    testFrequencyShifter();
    testAutoPan();
    return reportResults();
}
