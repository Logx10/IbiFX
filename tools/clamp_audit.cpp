// Auditoria do Iron Clamp: riffs com palm mute e acordes abertos em três
// andamentos, preservação do ataque com Blend, recuperação entre batidas e
// distorção do detector num Mi grave sustentado.
//
//   ibifx_clamp_audit <pasta-nova> <E2.wav> <A2.wav> <E3.wav>
//
// Execute da raiz do projeto para encontrar a IR Factory.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include "GearLibrary.h"
#include "IronClamp.h"
#include "Serialization.h"
#include "WavFile.h"
#include "offline.h"

namespace
{
namespace fs = std::filesystem;
constexpr double kRate = 48000.0;

struct Settings
{
    float sensitivity = 2.0f;
    float blend = 0.9f;
    float output = 3.0f;
};

// Receita anterior, escrita aqui para continuar comparável depois que o
// catálogo mudar.
std::vector<Preset::ModuleState> historicalPedal(const Settings& s)
{
    return {{"Gain", false, {{"gain", s.sensitivity}}, {}},
            {"Compressor", false, {{"threshold", -30.0f}, {"ratio", 12.0f}, {"attack", 0.001f},
                                   {"release", 0.08f}, {"mix", s.blend}}, {}},
            {"Gain", false, {{"gain", s.output}}, {}}};
}

// Receita atual do catálogo, com os controles na posição relativa dada.
std::vector<Preset::ModuleState> catalogPedal(const GearLibrary& library, const Settings& relative)
{
    Preset recipe = library.buildSignalChain({"stomp.iron-clamp"}, "Iron Clamp");
    const GearModel* model = library.find("stomp.iron-clamp");
    const float positions[] = {relative.sensitivity, relative.blend, relative.output};
    for (std::size_t i = 0; i < model->controls.size() && i < 3; ++i)
    {
        const GearControl& c = model->controls[i];
        for (auto& [id, value] : recipe.modules[c.moduleOffset].parameters)
            if (id == c.parameterId) value = c.minValue + positions[i] * (c.maxValue - c.minValue);
    }
    return recipe.modules;
}

Preset rig(const GearLibrary& library, std::vector<Preset::ModuleState> pedal, const char* amp)
{
    std::vector<std::string> items{"stomp.iron-clamp"};
    if (amp != nullptr) items.insert(items.end(), {amp, "cab.factory.brit-4x12"});
    Preset result = library.buildSignalChain(items, "Iron Clamp");
    const auto count = static_cast<std::ptrdiff_t>(result.chainItems.front().moduleCount);
    result.modules.erase(result.modules.begin(), result.modules.begin() + count);
    result.modules.insert(result.modules.begin(), pedal.begin(), pedal.end());
    result.chainItems.front().moduleCount = pedal.size();
    return result;
}

WavFile render(const Preset& saved, const WavFile& input)
{
    ModuleChain chain;
    preset::apply(saved, chain);
    return offline::processFile(input, chain, 128);
}

WavFile mono(std::vector<float> samples)
{
    WavFile file;
    file.sampleRate = kRate;
    file.channels.push_back(std::move(samples));
    return file;
}

double rms(const std::vector<float>& s, std::size_t begin, std::size_t end)
{
    end = std::min(end, s.size());
    double energy = 0.0;
    for (std::size_t i = begin; i < end; ++i) energy += static_cast<double>(s[i]) * s[i];
    return end > begin ? std::sqrt(energy / static_cast<double>(end - begin)) : 0.0;
}

double peak(const std::vector<float>& s, std::size_t begin = 0, std::size_t end = SIZE_MAX)
{
    end = std::min(end, s.size());
    double value = 0.0;
    for (std::size_t i = begin; i < end; ++i) value = std::max(value, std::abs(static_cast<double>(s[i])));
    return value;
}

double db(double ratio)
{
    return 20.0 * std::log10(std::max(ratio, 1e-12));
}

std::size_t samples(double seconds)
{
    return static_cast<std::size_t>(seconds * kRate);
}

struct Hit
{
    std::size_t start = 0;
    std::size_t length = 0;
    bool muted = false;
    int indexInGroup = 0;
};

// Palm mute sintético: passa-baixa de um polo em 800 Hz e decaimento de
// 70 ms sobre a nota solta, cortada na batida seguinte.
std::vector<float> palmMute(const std::vector<float>& source, std::size_t length)
{
    std::vector<float> out(length, 0.0f);
    const double coefficient = 1.0 - std::exp(-2.0 * std::numbers::pi * 800.0 / kRate);
    double state = 0.0;
    for (std::size_t i = 0; i < length && i < source.size(); ++i)
    {
        state += coefficient * (source[i] - state);
        const double decay = std::exp(-static_cast<double>(i) / (0.07 * kRate));
        const double fade = std::min(1.0, static_cast<double>(length - i) / (0.003 * kRate));
        out[i] = static_cast<float>(state * decay * fade);
    }
    return out;
}

// Grupos de oito palm mutes em semicolcheias seguidos de um acorde A5
// aberto de uma semínima e meia, repetidos duas vezes. Os palm mutes têm
// pico de 0,25 e os acordes de 0,5.
std::vector<float> riff(const WavFile& lowE, const WavFile& a2, const WavFile& e3, double bpm, std::vector<Hit>& hits)
{
    const double sixteenth = 60.0 / bpm / 4.0;
    std::vector<float> chug = palmMute(lowE.channels.front(), samples(sixteenth));
    const double chugScale = 0.25 / peak(chug);
    std::vector<float> chord(samples(6.0 * sixteenth), 0.0f);
    const auto& a = a2.channels.front();
    const auto& e = e3.channels.front();
    const std::size_t strum = samples(0.011);
    for (std::size_t i = 0; i < chord.size(); ++i)
    {
        const double fade = std::min(1.0, static_cast<double>(chord.size() - i) / (0.01 * kRate));
        const float upper = i >= strum && i - strum < e.size() ? e[i - strum] : 0.0f;
        chord[i] = static_cast<float>(((i < a.size() ? a[i] : 0.0f) + upper) * fade);
    }
    const double chordScale = 0.5 / peak(chord);

    std::vector<float> out(samples(0.25), 0.0f);
    for (int repeat = 0; repeat < 2; ++repeat)
    {
        for (int i = 0; i < 8; ++i)
        {
            hits.push_back({out.size(), chug.size(), true, i});
            for (float x : chug) out.push_back(static_cast<float>(x * chugScale));
        }
        hits.push_back({out.size(), chord.size(), false, 0});
        for (float x : chord) out.push_back(static_cast<float>(x * chordScale));
    }
    out.insert(out.end(), samples(0.5), 0.0f);
    return out;
}

struct RiffMetrics
{
    double muteMinusOpenDb = 0.0;   // RMS dos 50 ms iniciais: palm mutes menos acordes
    double attackCrestDb = 0.0;     // pico dos 5 ms iniciais sobre RMS de 5 a 40 ms, média dos palm mutes
    double lastMinusFirstDb = 0.0;  // pico inicial do 8º palm mute menos o do 1º
    double chordAttackCrestDb = 0.0;
};

RiffMetrics measure(const std::vector<float>& s, const std::vector<Hit>& hits)
{
    RiffMetrics m;
    double mute = 0.0, open = 0.0, crest = 0.0, chordCrest = 0.0, drift = 0.0;
    int mutes = 0, opens = 0, groups = 0;
    double first = 0.0;
    for (const Hit& hit : hits)
    {
        const std::size_t a = hit.start;
        const double attack = peak(s, a, a + samples(0.005));
        const double body = rms(s, a + samples(0.005), a + samples(0.04));
        if (hit.muted)
        {
            mute += db(rms(s, a, a + samples(0.05)));
            crest += db(attack / body);
            ++mutes;
            if (hit.indexInGroup == 0) first = attack;
            if (hit.indexInGroup == 7)
            {
                drift += db(attack / first);
                ++groups;
            }
        }
        else
        {
            open += db(rms(s, a, a + samples(0.05)));
            chordCrest += db(attack / body);
            ++opens;
        }
    }
    m.muteMinusOpenDb = mute / mutes - open / opens;
    m.attackCrestDb = crest / mutes;
    m.lastMinusFirstDb = drift / groups;
    m.chordAttackCrestDb = chordCrest / opens;
    return m;
}

std::vector<double> harmonicsDbc(const std::vector<float>& s, double hz)
{
    // Janela de Hann: sem ela, o vazamento da fundamental domina os bins.
    const std::size_t start = s.size() / 2;
    const double length = static_cast<double>(s.size() - start);
    const auto amplitude = [&](double f) {
        double re = 0.0, im = 0.0;
        for (std::size_t i = start; i < s.size(); ++i)
        {
            const double window = 1.0 - std::cos(2.0 * std::numbers::pi * static_cast<double>(i - start) / length);
            const double phase = 2.0 * std::numbers::pi * f * static_cast<double>(i) / kRate;
            re += window * s[i] * std::cos(phase);
            im += window * s[i] * std::sin(phase);
        }
        return std::hypot(re, im);
    };
    const double fundamental = amplitude(hz);
    return {db(amplitude(2.0 * hz) / fundamental), db(amplitude(3.0 * hz) / fundamental)};
}

WavFile comparison(const std::vector<const WavFile*>& outputs)
{
    double target = 0.08;
    for (const WavFile* o : outputs)
        target = std::min(target, 0.9 * rms(o->channels.front(), 0, SIZE_MAX) / peak(o->channels.front()));
    WavFile combined = mono({});
    auto& out = combined.channels.front();
    for (const WavFile* o : outputs)
    {
        if (!out.empty()) out.insert(out.end(), samples(0.5), 0.0f);
        const double scale = target / rms(o->channels.front(), 0, SIZE_MAX);
        for (float x : o->channels.front()) out.push_back(static_cast<float>(x * scale));
    }
    return combined;
}

void writeRaw(const fs::path& path, WavFile file, double scale)
{
    for (float& x : file.channels.front()) x = static_cast<float>(x * scale);
    wav::write(path.string(), file);
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 5) throw std::runtime_error("uso: ibifx_clamp_audit <pasta-nova> <E2.wav> <A2.wav> <E3.wav>");
        GearLibrary library;
        library.scanImpulseResponses("irs");
        if (library.find("cab.factory.brit-4x12") == nullptr)
            throw std::runtime_error("execute da raiz do projeto para encontrar a IR Factory");
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");
        const WavFile lowE = wav::read(argv[2]), a2 = wav::read(argv[3]), e3 = wav::read(argv[4]);
        for (const WavFile* take : {&lowE, &a2, &e3})
            if (take->channelCount() != 1 || take->sampleRate != kRate) throw std::runtime_error("use WAVs mono a 48 kHz");

        struct Variant
        {
            std::string name;
            bool historical;
            Settings settings; // receita anterior: valores; catálogo: posições de 0 a 1
        };
        // O catálogo revisado recebe posições de 0 a 1 em cada controle.
        const Settings middle{IronClamp::kDefaultSensitivity, IronClamp::kDefaultBlend, IronClamp::kDefaultOutput};
        std::vector<Variant> variants{
            {"anterior-blend-1", true, {2.0f, 1.0f, 3.0f}},
            {"anterior", true, {2.0f, 0.9f, 3.0f}},
            {"anterior-blend-0.7", true, {2.0f, 0.7f, 3.0f}},
            {"anterior-blend-0.5", true, {2.0f, 0.5f, 3.0f}},
            {"anterior-blend-0", true, {2.0f, 0.0f, 3.0f}},
            {"revisado-blend-1", false, {middle.sensitivity, 1.0f, middle.output}},
            {"revisado-blend-0.7", false, {middle.sensitivity, 0.7f, middle.output}},
            {"revisado", false, middle},
            {"revisado-blend-0.2", false, {middle.sensitivity, 0.2f, middle.output}},
            {"revisado-blend-0", false, {middle.sensitivity, 0.0f, middle.output}},
        };
        const auto pedalOf = [&](const Variant& v) {
            return v.historical ? historicalPedal(v.settings) : catalogPedal(library, v.settings);
        };

        std::ofstream riffs(directory / "riffs.csv");
        riffs << "versao,bpm,palm_menos_aberto_db,crista_ataque_palm_db,oitavo_menos_primeiro_db,"
                 "crista_ataque_acorde_db,rms_dbfs,pico_dbfs\n" << std::fixed << std::setprecision(2);
        WavFile riff160;
        std::vector<Hit> hits160;
        for (double bpm : {120.0, 160.0, 200.0})
        {
            std::vector<Hit> hits;
            const WavFile input = mono(riff(lowE, a2, e3, bpm, hits));
            if (bpm == 160.0)
            {
                riff160 = input;
                hits160 = hits;
                wav::write((directory / "riff-160-di.wav").string(), input);
            }
            const auto line = [&](const std::string& name, const std::vector<float>& s) {
                const RiffMetrics m = measure(s, hits);
                riffs << name << ',' << bpm << ',' << m.muteMinusOpenDb << ',' << m.attackCrestDb << ','
                      << m.lastMinusFirstDb << ',' << m.chordAttackCrestDb << ',' << db(rms(s, 0, SIZE_MAX)) << ','
                      << db(peak(s)) << '\n';
            };
            line("entrada", input.channels.front());
            for (const Variant& v : variants)
                line(v.name, render(rig(library, pedalOf(v), nullptr), input).channels.front());
        }

        std::ofstream tones(directory / "mi-grave.csv");
        tones << "versao,entrada_pico_dbfs,h2_dbc,h3_dbc\n" << std::fixed << std::setprecision(2);
        for (const Variant& v : variants)
        {
            if (v.name.find("blend") != std::string::npos) continue;
            for (double inputDb : {-24.0, -12.0})
            {
                std::vector<float> tone(samples(1.0));
                for (std::size_t i = 0; i < tone.size(); ++i)
                    tone[i] = static_cast<float>(std::pow(10.0, inputDb / 20.0)
                                                 * std::sin(2.0 * std::numbers::pi * 82.41 * static_cast<double>(i) / kRate));
                const auto out = render(rig(library, pedalOf(v), nullptr), mono(tone)).channels.front();
                const auto h = harmonicsDbc(out, 82.41);
                tones << v.name << ',' << inputDb << ',' << h[0] << ',' << h[1] << '\n';
            }
        }

        // Tom de 220 Hz: 0,5 s a -30 dBFS de pico, 0,5 s a -12 dBFS e 1 s a
        // -30 dBFS. Nível em janelas de um período a cada 1 ms.
        std::ofstream steps(directory / "recuperacao.csv");
        steps << "versao,forte_dbfs,fraco_dbfs,recuperacao_3db_ms,recuperacao_1db_ms\n" << std::fixed << std::setprecision(2);
        for (const Variant& v : variants)
        {
            if (v.name != "anterior" && v.name != "revisado" && v.name != "anterior-blend-1" && v.name != "revisado-blend-1")
                continue;
            std::vector<float> tone;
            for (const auto& [amplitude, seconds] :
                 std::vector<std::pair<double, double>>{{0.0316, 0.5}, {0.251, 0.5}, {0.0316, 1.0}})
            {
                const std::size_t start = tone.size();
                for (std::size_t i = 0; i < samples(seconds); ++i)
                    tone.push_back(static_cast<float>(amplitude * std::sin(2.0 * std::numbers::pi * 220.0
                                                                            * static_cast<double>(start + i) / kRate)));
            }
            const auto out = render(rig(library, pedalOf(v), nullptr), mono(tone)).channels.front();
            const std::size_t period = samples(1.0 / 220.0);
            const auto level = [&](double t) { return db(rms(out, samples(t), samples(t) + period) * std::numbers::sqrt2); };
            const double loud = level(0.99), quiet = level(1.99);
            double r3 = 0.0, r1 = 0.0;
            for (double t = 1.0; t + 0.005 < 2.0; t += 0.001)
            {
                if (level(t) < quiet - 3.0) r3 = (t - 1.0) * 1000.0 + 1.0;
                if (level(t) < quiet - 1.0) r1 = (t - 1.0) * 1000.0 + 1.0;
            }
            steps << v.name << ',' << loud << ',' << quiet << ',' << r3 << ',' << r1 << '\n';
        }

        std::ofstream levels(directory / "niveis-rig.csv");
        levels << "amp,versao,rms_apos_caixa_dbfs,pico_apos_caixa_dbfs\n" << std::fixed << std::setprecision(2);
        for (const char* amp : {"amp.modern-hi-gain", "amp.brit-800"})
        {
            if (library.find(amp) == nullptr) continue;
            const std::string prefix = std::string(amp).substr(4);
            std::vector<WavFile> outs;
            outs.push_back(render(library.buildSignalChain({amp, "cab.factory.brit-4x12"}, "bypass"), riff160));
            for (const char* name : {"anterior", "revisado"})
                for (const Variant& v : variants)
                    if (v.name == name) outs.push_back(render(rig(library, pedalOf(v), amp), riff160));
            const char* labels[] = {"bypass", "anterior", "revisado"};
            double maximum = 1.0;
            for (const auto& o : outs) maximum = std::max(maximum, peak(o.channels.front()));
            for (std::size_t i = 0; i < outs.size(); ++i)
            {
                writeRaw(directory / (prefix + "-" + labels[i] + ".wav"), outs[i], 1.0 / maximum);
                levels << amp << ',' << labels[i] << ',' << db(rms(outs[i].channels.front(), 0, SIZE_MAX)) << ','
                       << db(peak(outs[i].channels.front())) << '\n';
            }
            wav::write((directory / (prefix + "-comparativo.wav")).string(), comparison({&outs[0], &outs[1], &outs[2]}));
        }

        std::ofstream timing(directory / "custo.csv");
        timing << "versao,mediana_us_por_bloco_128\n" << std::fixed << std::setprecision(2);
        for (const char* name : {"anterior", "revisado"})
        {
            const Variant* chosen = nullptr;
            for (const Variant& v : variants) if (v.name == name) chosen = &v;
            std::vector<double> runs;
            for (int pass = 0; pass < 7; ++pass)
            {
                ModuleChain chain;
                preset::apply(rig(library, pedalOf(*chosen), nullptr), chain);
                chain.prepare(kRate, 128);
                std::vector<float> block(128);
                const auto& source = riff160.channels.front();
                const std::size_t blocks = source.size() / 128;
                const auto begin = std::chrono::steady_clock::now();
                for (std::size_t b = 0; b < blocks; ++b)
                {
                    std::copy_n(source.begin() + static_cast<std::ptrdiff_t>(b * 128), 128, block.begin());
                    chain.process(block);
                }
                runs.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count()
                               / static_cast<double>(blocks));
            }
            std::sort(runs.begin(), runs.end());
            timing << name << ',' << runs[3] << '\n';
        }
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
