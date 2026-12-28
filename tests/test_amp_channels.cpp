#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "BlackfacePreamp.h"
#include "BritPreamp.h"
#include "GearLibrary.h"
#include "ModernPreamp.h"
#include "ModuleChain.h"
#include "Preset.h"
#include "Serialization.h"
#include "test_helpers.h"

// Canais dos amps que seguem o painel do original (docs/canais-amps.md).
namespace
{
constexpr double kRate = 48000.0;

struct Amp
{
    std::string label;
    int circuit;  // -1 Modern, -2 American Clean, o resto é o do BritPreamp
    int channels;
    int voice = 0;
};
const std::vector<Amp> kAmps{{"Modern", -1, 3}, {"American Clean", -2, 2}, {"Plexi", BritPreamp::Plexi, 3},
                             {"200", BritPreamp::Major200, 3}, {"30", BritPreamp::Chime30, 3},
                             {"Tweed", BritPreamp::Tweed59, 3},
                             {"American Clean novo", -2, 2, 1}, {"200, primeiro ajuste", BritPreamp::Major200, 3, 1}, {"200 novo", BritPreamp::Major200, 3, 2},
                             {"Tweed novo", BritPreamp::Tweed59, 3, 1}, {"30, primeiro ajuste", BritPreamp::Chime30, 3, 1},
                             {"30 novo", BritPreamp::Chime30, 3, 2},
                             {"Tweed com carga", BritPreamp::Tweed59, 3, 2},
                             {"45", BritPreamp::Brit45, 3}, {"45 com carga", BritPreamp::Brit45, 3, 2}};

std::unique_ptr<OversampledModule> make(const Amp& amp, int channel, float gain, int factor = 4)
{
    std::unique_ptr<OversampledModule> preamp;
    if (amp.circuit == -1) preamp = std::make_unique<ModernPreamp>();
    else if (amp.circuit == -2) preamp = std::make_unique<BlackfacePreamp>();
    else
    {
        preamp = std::make_unique<BritPreamp>();
        preamp->findParameter("circuit")->setValue(static_cast<float>(amp.circuit));
    }
    if (auto* voice = preamp->findParameter("voice")) voice->setValue(static_cast<float>(amp.voice));
    if (auto* taper = preamp->findParameter("taper")) taper->setValue(static_cast<float>(amp.voice));
    preamp->findParameter("channel")->setValue(static_cast<float>(channel));
    preamp->findParameter(amp.circuit == -2 ? "volume" : "gain")->setValue(gain);
    preamp->setOversampling(factor);
    preamp->prepare(kRate, 128);
    return preamp;
}

std::vector<float> sine(float level, double hertz, std::size_t length = 24000)
{
    std::vector<float> signal(length);
    for (std::size_t n = 0; n < length; ++n)
        signal[n] = level * static_cast<float>(std::sin(6.283185307179586 * hertz * static_cast<double>(n) / kRate));
    return signal;
}

std::vector<float> render(const Amp& amp, int channel, float gain, float level, double hertz, int factor = 4)
{
    auto signal = sine(level, hertz);
    make(amp, channel, gain, factor)->process(signal);
    return signal;
}

double magnitude(const std::vector<float>& signal, double hertz)
{
    double re = 0.0, im = 0.0;
    for (std::size_t n = 12000; n < signal.size(); ++n)
    {
        const double phase = 6.283185307179586 * hertz * static_cast<double>(n) / kRate;
        re += signal[n] * std::cos(phase);
        im += signal[n] * std::sin(phase);
    }
    return std::hypot(re, im) / 6000.0;
}

double gainDb(const Amp& amp, int channel, float gain, double hertz)
{
    return 20.0 * std::log10(magnitude(render(amp, channel, gain, 0.0005f, hertz), hertz) / 0.0005);
}

double distortion(const std::vector<float>& signal)
{
    double sum = 0.0;
    for (int k = 2; k < 10; ++k) sum += std::pow(magnitude(signal, 220.0 * k), 2.0);
    return std::sqrt(sum) / magnitude(signal, 220.0);
}

const Amp& find(const char* label)
{
    return *std::find_if(kAmps.begin(), kAmps.end(), [&](const Amp& amp) { return amp.label == label; });
}

void testModernChannelsDistortInOrder()
{
    std::cout << "Modern: Clean limpa, Vintage e Modern saturam\n";
    const Amp& modern = find("Modern");
    const double clean = distortion(render(modern, ModernPreamp::Clean, 0.5f, 0.1f, 220.0));
    const double vintage = distortion(render(modern, ModernPreamp::Vintage, 0.5f, 0.1f, 220.0));
    const double lead = distortion(render(modern, ModernPreamp::Modern, 0.5f, 0.1f, 220.0));
    std::cout << "  " << clean << ' ' << vintage << ' ' << lead << '\n';
    check(clean < 0.02, "Clean segue limpo com o Gain no meio");
    check(vintage > 5.0 * clean && lead > 5.0 * clean, "os outros dois distorcem");
}

// Conta à mão: 153k contra 3,3M tira 27 dB; V4B, com 100k na placa e os 440k
// da mistura, devolve 35. O Normal sai direto de V2B.
void testVibratoAddsOneStage()
{
    std::cout << "American Clean: o Vibrato tem uma valvula a mais\n";
    const Amp& amp = find("American Clean");
    const double extra = gainDb(amp, 1, 0.5f, 1000.0) - gainDb(amp, 0, 0.5f, 1000.0);
    std::cout << "  " << extra << " dB\n";
    check(std::fabs(extra - 8.0) < 1.5, "uns 8 dB a mais");
}

void testBrightAndNormalAreSeparateVolumes()
{
    std::cout << "Plexi, 200 e Tweed: Bright magro, Normal cheio, Both soma\n";
    for (const char* label : {"Plexi", "200", "Tweed"})
    {
        const Amp& amp = find(label);
        const auto tilt = [&](int channel) { return gainDb(amp, channel, 0.4f, 4000.0) - gainDb(amp, channel, 0.4f, 200.0); };
        check(tilt(BritPreamp::Bright) > tilt(BritPreamp::Normal) + 2.0, amp.label + ": Bright tem mais agudo");
        // No grave: de 500 Hz para cima, os capacitores do Bright giram a fase e
        // os canais do Plexi já não somam.
        const double both = gainDb(amp, BritPreamp::Both, 0.4f, 200.0);
        check(both > gainDb(amp, BritPreamp::Bright, 0.4f, 200.0) + 0.5
                  && both > gainDb(amp, BritPreamp::Normal, 0.4f, 200.0) + 0.5, amp.label + ": os dois juntos somam");
    }
}

void testChimeWithoutTopBoostIsCleaner()
{
    std::cout << "30: sem Top Boost, uma valvula a menos\n";
    const Amp& amp = find("30");
    const double boosted = distortion(render(amp, BritPreamp::TopBoost, 0.6f, 0.1f, 220.0));
    for (const int channel : {BritPreamp::ChimeNormal, BritPreamp::ChimeBrilliant})
        check(distortion(render(amp, channel, 0.6f, 0.1f, 220.0)) < 0.5 * boosted, "canal sem Top Boost distorce menos");
    const auto tilt = [&](int channel) { return gainDb(amp, channel, 0.4f, 1000.0) - gainDb(amp, channel, 0.4f, 120.0); };
    check(tilt(BritPreamp::ChimeBrilliant) > tilt(BritPreamp::ChimeNormal) + 3.0, "Brilliant tem menos grave que Normal");
}

void testEveryChannelIsWellBehaved()
{
    std::cout << "todos os canais: silencio, reset, entrada invalida, Gain zero, oversampling\n";
    for (const Amp& amp : kAmps)
        for (int channel = 0; channel < amp.channels; ++channel)
        {
            const std::string label = amp.label + " canal " + std::to_string(channel);
            const auto preamp = make(amp, channel, 0.6f);
            std::vector<float> silence(4800, 0.0f);
            preamp->process(silence);
            check(std::all_of(silence.begin(), silence.end(), [](float x) { return std::fabs(x) < 1e-6f; }),
                  label + ": silencio continua silencio");
            std::vector<float> loud(9600);
            for (std::size_t n = 0; n < loud.size(); ++n) loud[n] = n % 97 < 48 ? 20.0f : -20.0f;
            loud[100] = std::numeric_limits<float>::quiet_NaN();
            loud[200] = std::numeric_limits<float>::infinity();
            preamp->process(loud);
            check(std::all_of(loud.begin(), loud.end(), [](float x) { return std::isfinite(x) && std::fabs(x) < 400.0f; }),
                  label + ": sinal absurdo, NaN e infinito nao escapam");
            preamp->reset();
            std::vector<float> after(480, 0.01f), fresh(480, 0.01f);
            preamp->process(after);
            make(amp, channel, 0.6f)->process(fresh);
            check(after == fresh, label + ": reset volta ao repouso");
            check(gainDb(amp, channel, 0.0f, 1000.0) < gainDb(amp, channel, 0.5f, 1000.0) - 40.0, label + ": Gain em zero cala");
            const double two = magnitude(render(amp, channel, 0.5f, 0.05f, 220.0, 2), 220.0);
            const double eight = magnitude(render(amp, channel, 0.5f, 0.05f, 220.0, 8), 220.0);
            check(std::fabs(20.0 * std::log10(two / eight)) < 0.3, label + ": 2x e 8x dao o mesmo nivel");
        }
}

// Trocar de canal tocando: o maior degrau não passa muito do que cada canal já
// tem sozinho, o som não some no meio, e termina no som do canal novo.
void testSwitchingWhilePlaying()
{
    std::cout << "troca de canal sem estalo\n";
    constexpr std::size_t kLength = 48000, kSwitch = 19200;
    for (const Amp& amp : kAmps)
        for (int from = 0; from < amp.channels; ++from)
            for (int to = 0; to < amp.channels; ++to)
            {
                if (from == to) continue;
                const auto step = [](const std::vector<float>& x, std::size_t a, std::size_t b) {
                    float largest = 0.0f;
                    for (std::size_t n = a + 1; n < b; ++n) largest = std::max(largest, std::fabs(x[n] - x[n - 1]));
                    return largest;
                };
                const auto peak = [](const std::vector<float>& x, std::size_t a, std::size_t b) {
                    float largest = 0.0f;
                    for (std::size_t n = a; n < b; ++n) largest = std::max(largest, std::fabs(x[n]));
                    return largest;
                };
                auto before = sine(0.05f, 220.0, kLength), after = before, live = before;
                make(amp, from, 0.4f)->process(before);
                make(amp, to, 0.4f)->process(after);
                const auto preamp = make(amp, from, 0.4f);
                std::vector<float> head(live.begin(), live.begin() + kSwitch), tail(live.begin() + kSwitch, live.end());
                preamp->process(head);
                preamp->findParameter("channel")->setValue(static_cast<float>(to));
                preamp->process(tail);
                std::copy(head.begin(), head.end(), live.begin());
                std::copy(tail.begin(), tail.end(), live.begin() + kSwitch);

                const std::string label = amp.label + " " + std::to_string(from) + "->" + std::to_string(to);
                const float natural = std::max(step(before, 4800, kLength), step(after, 4800, kLength));
                check(step(live, kSwitch - 480, kSwitch + 4800) < 1.5f * natural, label + ": sem estalo");
                const float quiet = std::min(peak(before, 24000, kLength), peak(after, 24000, kLength));
                bool alive = true;
                for (std::size_t n = kSwitch; n < kSwitch + 2400; n += 240) alive = alive && peak(live, n, n + 240) > 0.4f * quiet;
                check(alive, label + ": o som nao some no meio");
                float difference = 0.0f;
                for (std::size_t n = kLength - 2400; n < kLength; ++n) difference = std::max(difference, std::fabs(live[n] - after[n]));
                check(difference < 0.05f * peak(after, 24000, kLength), label + ": termina no canal novo");
            }
}

// Presets antigos não têm taper nem voice: precisam abrir com o som de antes.
void testVoicingIsOptInForSavedPresets()
{
    const GearLibrary library;
    struct Case { const char* id; const char* type; const char* key; float expected = 1.0f; };
    for (const Case& item : {Case{"amp.american-clean", "BlackfacePreamp", "taper"}, Case{"amp.american-clean", "BlackfacePreamp", "voice"},
                             Case{"amp.american-clean", "PowerAmp", "load", 0.2f}, Case{"amp.brit-200", "BritPreamp", "voice", 2.0f},
                             Case{"amp.tweed-59", "BritPreamp", "voice", 2.0f}, Case{"amp.chime-30", "BritPreamp", "voice", 2.0f},
                             Case{"amp.brit-plexi", "BritPreamp", "voice", 2.0f}, Case{"amp.brit-plexi", "PowerAmp", "load", 0.2f},
                             Case{"amp.tweed-59", "PowerAmp", "load", 0.2f},
                             Case{"amp.chime-30", "PowerAmp", "load"}})
    {
        const std::string label = item.id;
        auto current = library.buildSignalChain({item.id}, "Voz");
        const auto valueOf = [&](const Preset& preset) {
            ModuleChain chain;
            preset::apply(preset, chain);
            for (std::size_t i = 0; i < preset.modules.size(); ++i)
                if (preset.modules[i].type == item.type) return chain.moduleAt(i).findParameter(item.key)->value();
            return -1.0f;
        };
        check(valueOf(preset::deserialize(preset::serialize(current))) == item.expected, label + ": o amp novo guarda o ajuste ao salvar");
        for (auto& module : current.modules)
            std::erase_if(module.parameters, [&](const auto& parameter) { return parameter.first == item.key; });
        check(valueOf(preset::deserialize(preset::serialize(current))) == 0.0f, label + ": preset antigo abre com o som de antes");
    }
}

// O Brit 45 usa o id do antigo Plexi: o circuito vem do preset, não do id.
void testSavedPlexiKeepsItsCircuit()
{
    const GearLibrary library;
    check(library.find("amp.brit-plexi")->name == "Brit 45", "o painel mostra Brit 45");
    auto saved = library.buildSignalChain({"amp.brit-plexi"}, "Plexi salvo");
    const auto circuits = [](const Preset& preset) {
        ModuleChain chain;
        preset::apply(preset::deserialize(preset::serialize(preset)), chain);
        return std::pair{chain.moduleAt(2).findParameter("circuit")->value(), chain.moduleAt(3).findParameter("circuit")->value()};
    };
    check(circuits(saved) == std::pair{static_cast<float>(BritPreamp::Brit45), 0.0f}, "o amp novo abre no circuito do 45");
    for (auto& module : saved.modules)
        for (auto& [key, value] : module.parameters)
            if (key == "circuit") value = module.type == "ToneStack" ? 1.0f : static_cast<float>(BritPreamp::Plexi);
    check(circuits(saved) == std::pair{static_cast<float>(BritPreamp::Plexi), 1.0f}, "preset salvo como Plexi continua Plexi");
}

void testBlackfaceToneKnobsWorkAcrossTheirTravel()
{
    const auto level = [](const char* knob, float position, float taper, double hertz) {
        BlackfacePreamp preamp;
        for (const char* key : {"bass", "mid", "treble"}) preamp.findParameter(key)->setValue(0.5f);
        preamp.findParameter("taper")->setValue(taper);
        preamp.findParameter(knob)->setValue(position);
        preamp.prepare(kRate, 128);
        auto signal = sine(0.0005f, hertz);
        preamp.process(signal);
        return 20.0 * std::log10(magnitude(signal, hertz));
    };
    for (const auto& [knob, hertz] : {std::pair{"treble", 3000.0}, {"mid", 500.0}})
    {
        const double first = level(knob, 0.5f, 1.0f, hertz) - level(knob, 0.0f, 1.0f, hertz);
        const double second = level(knob, 1.0f, 1.0f, hertz) - level(knob, 0.5f, 1.0f, hertz);
        const double before = level(knob, 1.0f, 0.0f, hertz) - level(knob, 0.5f, 0.0f, hertz);
        check(first > second && second > 2.0, std::string(knob) + ": age nas duas metades do curso");
        check(before > second + 3.0, std::string(knob) + ": o curso de antes disparava no fim");
    }
}

// A voz nova do 200, do 30 e do Tweed. Nos outros circuitos o parâmetro não faz nada.
void testVoiceShapesOnlyItsCircuits()
{
    const auto run = [](int circuit, float voice, double hertz, float level) {
        BritPreamp preamp;
        preamp.findParameter("circuit")->setValue(static_cast<float>(circuit));
        preamp.findParameter("gain")->setValue(0.4f);
        preamp.findParameter("voice")->setValue(voice);
        preamp.prepare(kRate, 128);
        auto signal = sine(level, hertz);
        preamp.process(signal);
        return signal;
    };
    const auto lift = [&](int circuit, double hertz) {
        return 20.0 * std::log10(magnitude(run(circuit, 1.0f, hertz, 0.0005f), hertz)
                                 / magnitude(run(circuit, 0.0f, hertz, 0.0005f), hertz));
    };
    check(lift(BritPreamp::Major200, 4000.0) - lift(BritPreamp::Major200, 100.0) > 12.0, "200: menos grave e mais agudo antes da distorcao");
    check(lift(BritPreamp::Tweed59, 1800.0) - lift(BritPreamp::Tweed59, 400.0) > 4.0, "Tweed: medio-agudo na frente");
    check(lift(BritPreamp::Chime30, 900.0) - lift(BritPreamp::Chime30, 80.0) < -4.0, "30: medio cavado no Top Boost");
    check(lift(BritPreamp::Chime30, 6000.0) > lift(BritPreamp::Chime30, 900.0) + 6.0, "30: agudo aberto no Top Boost");
    for (const int circuit : {BritPreamp::Plexi, BritPreamp::Lead800, BritPreamp::Brit45})
        check(run(circuit, 1.0f, 440.0, 0.1f) == run(circuit, 0.0f, 440.0, 0.1f), "os outros circuitos ignoram a voz");
}

// Voz 2 do 200: abrir o Gain do Bright traz mais grave que agudo, e o Normal
// segue mais cheio que ele. A potência dele fica sem a carga do falante.
void testBrit200BrightThickensWithGain()
{
    const auto tilt = [](int channel, float gain, int voice) {
        const auto level = [&](double hertz) {
            auto preamp = make({"200", BritPreamp::Major200, 3, voice}, channel, gain);
            auto signal = sine(0.0005f, hertz);
            preamp->process(signal);
            return 20.0 * std::log10(magnitude(signal, hertz));
        };
        return level(4000.0) - level(200.0);
    };
    check(tilt(BritPreamp::Bright, 0.7f, 2) - tilt(BritPreamp::Bright, 0.95f, 2) > 5.0, "200: aberto, o Bright engrossa");
    check(std::fabs(tilt(BritPreamp::Bright, 0.7f, 1) - tilt(BritPreamp::Bright, 0.95f, 1)) < 2.0, "200: na voz de antes o timbre nao mudava");
    check(std::fabs(tilt(BritPreamp::Normal, 0.7f, 2) - tilt(BritPreamp::Normal, 0.95f, 2)) < 2.0, "200: o Normal nao tem o capacitor");
    check(tilt(BritPreamp::Bright, 0.7f, 2) > tilt(BritPreamp::Normal, 0.7f, 2) + 6.0, "200: o Normal e mais cheio que o Bright");
    const auto recipe = GearLibrary().buildSignalChain({"amp.brit-200"}, "200");
    for (const auto& module : recipe.modules)
        for (const auto& [key, value] : module.parameters)
            check(module.type != "PowerAmp" || key != "load" || value == 0.0f, "200: potencia sem a carga do falante");
}

// Voz do American Clean: a cava de 400 Hz mais funda e o agudo mais contido.
void testBlackfaceVoiceDeepensTheScoop()
{
    const auto lift = [](double hertz) {
        const auto level = [&](float voice) {
            BlackfacePreamp preamp;
            preamp.findParameter("taper")->setValue(1.0f);
            preamp.findParameter("voice")->setValue(voice);
            preamp.prepare(kRate, 128);
            auto signal = sine(0.0005f, hertz);
            preamp.process(signal);
            return 20.0 * std::log10(magnitude(signal, hertz));
        };
        return level(1.0f) - level(0.0f);
    };
    check(lift(1500.0) - lift(400.0) > 2.0, "American: medio-grave mais cavado");
    check(lift(1500.0) - lift(9000.0) > 2.0, "American: agudo mais contido");
}

void testBrit45ChannelsKeepTheirBalance()
{
    const auto level = [](int channel, float gain, int voice, double hertz) {
        auto preamp = make({"45", BritPreamp::Brit45, 3, voice}, channel, gain);
        auto signal = sine(0.0005f, hertz);
        preamp->process(signal);
        return 20.0 * std::log10(magnitude(signal, hertz));
    };
    const auto brightness = [&](float gain, int voice) {
        return level(BritPreamp::Bright, gain, voice, 5000.0) - level(BritPreamp::Bright, gain, voice, 400.0);
    };
    check(std::fabs(brightness(0.3f, 2) - brightness(1.0f, 2)) < 3.0, "45: o brilho do Bright nao depende do Gain");
    check(brightness(0.3f, 1) - brightness(1.0f, 1) > 6.0, "45: na voz de antes ele sobrava com Gain baixo");
    const double lead = level(BritPreamp::Normal, 0.5f, 2, 400.0) - level(BritPreamp::Bright, 0.5f, 2, 400.0);
    check(lead > 4.0 && lead < 8.0, "45: o Normal sozinho chega mais forte que o Bright");
}

// Sem o Top Boost, a mistura carrega o volume: aberto, ele corta mais o grave.
void testBrilliantLosesBassAsTheVolumeOpens()
{
    const auto slope = [](int channel, float gain) {
        const auto level = [&](double hertz) {
            auto preamp = make({"30", BritPreamp::Chime30, 3, 2}, channel, gain);
            auto signal = sine(0.0005f, hertz);
            preamp->process(signal);
            return 20.0 * std::log10(magnitude(signal, hertz));
        };
        return level(3000.0) - level(100.0);
    };
    const double brilliant = slope(BritPreamp::ChimeBrilliant, 1.0f) - slope(BritPreamp::ChimeBrilliant, 0.5f);
    check(brilliant > 4.0 && brilliant < 9.0, "Brilliant: aberto, corta mais o grave");
    check(std::fabs(slope(BritPreamp::ChimeNormal, 1.0f) - slope(BritPreamp::ChimeNormal, 0.5f)) < 0.5, "Normal: o Gain nao muda o timbre limpo");
}
}

int main()
{
    testSavedPlexiKeepsItsCircuit();
    testVoicingIsOptInForSavedPresets();
    testBlackfaceToneKnobsWorkAcrossTheirTravel();
    testVoiceShapesOnlyItsCircuits();
    testBrit200BrightThickensWithGain();
    testBlackfaceVoiceDeepensTheScoop();
    testBrit45ChannelsKeepTheirBalance();
    testBrilliantLosesBassAsTheVolumeOpens();
    testModernChannelsDistortInOrder();
    testVibratoAddsOneStage();
    testBrightAndNormalAreSeparateVolumes();
    testChimeWithoutTopBoostIsCleaner();
    testEveryChannelIsWellBehaved();
    testSwitchingWhilePlaying();
    return reportResults();
}
