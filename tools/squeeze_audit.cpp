// Auditoria do Orange Squeeze: compara a receita anterior (Gain →
// Compressor → Gain) com o modelo do Dyna Comp em curva estática, ataque,
// recuperação e numa frase de DI com palhetadas fortes e leves.
//
//   ibifx_squeeze_audit <pasta-nova> [forte.wav leve.wav [forte2.wav leve2.wav]]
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
#include "OrangeSqueeze.h"
#include "Serialization.h"
#include "WavFile.h"
#include "offline.h"

namespace
{
namespace fs = std::filesystem;
constexpr double kRate = 48000.0;

// Posição relativa do painel (0 a 1) para os ganhos da receita anterior,
// com o padrão antigo no meio. É o inverso da migração dos presets.
float oldSensitivity(float position)
{
    return position <= 0.5f ? 1.0f + 2.0f * position : 2.0f + 8.0f * (position - 0.5f);
}

std::vector<Preset::ModuleState> pedal(bool historical, float sensitivity, float output)
{
    if (historical)
        return {{"Gain", false, {{"gain", oldSensitivity(sensitivity)}}, {}},
                {"Compressor", false, {{"threshold", -24.0f}, {"ratio", 8.0f}, {"attack", 0.004f},
                                       {"release", 0.3f}, {"mix", 1.0f}}, {}},
                {"Gain", false, {{"gain", output}}, {}}};
    return {{"OrangeSqueeze", false, {{"sensitivity", sensitivity}, {"output", output}}, {}}};
}

Preset rig(const GearLibrary& library, bool historical, float sensitivity, float output, const char* amp)
{
    std::vector<std::string> items{"stomp.orange-squeeze"};
    if (amp != nullptr) items.insert(items.end(), {amp, "cab.factory.brit-4x12"});
    Preset result = library.buildSignalChain(items, historical ? "Orange Squeeze anterior" : "Orange Squeeze");
    const auto count = static_cast<std::ptrdiff_t>(result.chainItems.front().moduleCount);
    result.modules.erase(result.modules.begin(), result.modules.begin() + count);
    const auto modules = pedal(historical, sensitivity, output);
    result.modules.insert(result.modules.begin(), modules.begin(), modules.end());
    result.chainItems.front().moduleCount = modules.size();
    return result;
}

Preset bypassRig(const GearLibrary& library, const char* amp)
{
    return library.buildSignalChain({amp, "cab.factory.brit-4x12"}, "bypass");
}

WavFile render(const Preset& saved, const WavFile& input, int blockSize = 128)
{
    ModuleChain chain;
    preset::apply(saved, chain);
    return offline::processFile(input, chain, blockSize);
}

WavFile mono(std::vector<float> samples)
{
    WavFile file;
    file.sampleRate = kRate;
    file.channels.push_back(std::move(samples));
    return file;
}

void appendTone(std::vector<float>& samples, double hz, double peak, double seconds)
{
    const std::size_t start = samples.size();
    const auto count = static_cast<std::size_t>(seconds * kRate);
    for (std::size_t i = 0; i < count; ++i)
        samples.push_back(static_cast<float>(peak * std::sin(2.0 * std::numbers::pi * hz * (start + i) / kRate)));
}

double rms(const std::vector<float>& samples, std::size_t begin, std::size_t end)
{
    end = std::min(end, samples.size());
    double energy = 0.0;
    for (std::size_t i = begin; i < end; ++i) energy += static_cast<double>(samples[i]) * samples[i];
    return end > begin ? std::sqrt(energy / static_cast<double>(end - begin)) : 0.0;
}

double peak(const std::vector<float>& samples)
{
    double value = 0.0;
    for (float sample : samples) value = std::max(value, std::abs(static_cast<double>(sample)));
    return value;
}

double db(double ratio)
{
    return 20.0 * std::log10(std::max(ratio, 1e-12));
}

struct StepResponse
{
    double loudDb = 0.0, quietDb = 0.0, overshootDb = 0.0;
    double attackMs = 0.0, recovery3Ms = 0.0, recovery1Ms = 0.0;
};

// Tom de 220 Hz: 1 s a -30 dBFS de pico, 1 s a -10 dBFS e 2 s a -30 dBFS.
// O nível é medido em janelas de um período, a cada 1 ms.
StepResponse stepResponse(const Preset& saved)
{
    std::vector<float> input;
    appendTone(input, 220.0, 0.0316, 1.0);
    appendTone(input, 220.0, 0.316, 1.0);
    appendTone(input, 220.0, 0.0316, 2.0);
    const auto output = render(saved, mono(input)).channels.front();
    const auto window = static_cast<std::size_t>(std::round(kRate / 220.0));
    const auto level = [&](double seconds) {
        const auto start = static_cast<std::size_t>(seconds * kRate);
        return db(rms(output, start, start + window) * std::numbers::sqrt2);
    };

    StepResponse result;
    result.loudDb = level(1.99);
    result.quietDb = level(3.99);
    double maximum = -200.0;
    const double span = static_cast<double>(window) / kRate;
    for (double t = 1.0; t + span < 2.0; t += 0.001)
    {
        const double value = level(t);
        maximum = std::max(maximum, value);
        if (std::abs(value - result.loudDb) > 1.0) result.attackMs = (t - 1.0) * 1000.0 + 1.0;
    }
    result.overshootDb = maximum - result.loudDb;
    for (double t = 2.0; t + span < 4.0; t += 0.001)
    {
        const double value = level(t);
        if (value < result.quietDb - 3.0) result.recovery3Ms = (t - 2.0) * 1000.0 + 1.0;
        if (value < result.quietDb - 1.0) result.recovery1Ms = (t - 2.0) * 1000.0 + 1.0;
    }
    return result;
}

struct Note
{
    std::size_t start = 0;
    bool strong = false;
};

// Frase com as notas alternando forte e leve, cada uma em 1,6 s, e uma
// nota forte longa no fim para medir o sustain.
std::vector<float> phrase(const std::vector<WavFile>& takes, std::vector<Note>& notes)
{
    std::vector<float> samples;
    const auto place = [&](const WavFile& take, double targetPeak, double seconds, bool strong) {
        const auto& source = take.channels.front();
        const double scale = targetPeak / peak(source);
        notes.push_back({samples.size(), strong});
        const auto count = static_cast<std::size_t>(seconds * kRate);
        for (std::size_t i = 0; i < count; ++i)
        {
            // Abafa os últimos 30 ms para a nota seguinte não começar num degrau.
            const double fade = std::min(1.0, static_cast<double>(count - i) / (0.03 * kRate));
            samples.push_back(i < source.size() ? static_cast<float>(source[i] * scale * fade) : 0.0f);
        }
    };
    constexpr double strongPeak = 0.4;
    const double softPeak = strongPeak * std::pow(10.0, -14.0 / 20.0);
    for (std::size_t pair = 0; pair + 1 < takes.size(); pair += 2)
    {
        place(takes[pair], strongPeak, 1.6, true);
        place(takes[pair + 1], softPeak, 1.6, false);
        place(takes[pair], strongPeak, 1.6, true);
        place(takes[pair + 1], softPeak, 1.6, false);
    }
    place(takes.front(), strongPeak, 5.0, true);
    return samples;
}

void writeRaw(const fs::path& path, WavFile file, double scale)
{
    for (float& sample : file.channels.front()) sample = static_cast<float>(sample * scale);
    wav::write(path.string(), file);
}

// Concatena renders com o RMS igualado e meio segundo de silêncio entre eles.
WavFile comparison(const std::vector<const WavFile*>& outputs)
{
    double target = 0.08;
    for (const WavFile* output : outputs)
    {
        const auto& samples = output->channels.front();
        target = std::min(target, 0.9 * rms(samples, 0, samples.size()) / peak(samples));
    }
    WavFile combined = mono({});
    auto& out = combined.channels.front();
    for (const WavFile* output : outputs)
    {
        if (!out.empty()) out.insert(out.end(), static_cast<std::size_t>(kRate / 2), 0.0f);
        const auto& samples = output->channels.front();
        const double scale = target / rms(samples, 0, samples.size());
        for (float sample : samples) out.push_back(static_cast<float>(sample * scale));
    }
    return combined;
}
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2 && argc != 4 && argc != 6)
            throw std::runtime_error("uso: ibifx_squeeze_audit <pasta-nova> [forte.wav leve.wav [forte2.wav leve2.wav]]");
        GearLibrary library;
        library.scanImpulseResponses("irs");
        if (library.find("cab.factory.brit-4x12") == nullptr)
            throw std::runtime_error("execute da raiz do projeto para encontrar a IR Factory");
        const fs::path directory = argv[1];
        if (!fs::create_directories(directory)) throw std::runtime_error("use uma pasta nova");

        // Os padrões das duas receitas: Sensitivity 2 e Output 3 na anterior.
        constexpr float oldOutput = 3.0f;
        const float newOutput = OrangeSqueeze::kDefaultOutput;

        std::ofstream curve(directory / "curva-estatica.csv");
        curve << "receita,sensitivity,hz,entrada_pico_dbfs,saida_pico_equivalente_dbfs\n"
              << std::fixed << std::setprecision(2);
        for (bool historical : {true, false})
        {
            for (float sensitivity : {0.0f, 0.5f, 1.0f})
            {
                const auto saved = rig(library, historical, sensitivity, historical ? oldOutput : newOutput, nullptr);
                for (double hz : {110.0, 440.0, 1760.0})
                {
                    for (double inputDb = -48.0; inputDb <= 0.0; inputDb += 6.0)
                    {
                        std::vector<float> tone;
                        appendTone(tone, hz, std::pow(10.0, inputDb / 20.0), 1.5);
                        const auto out = render(saved, mono(tone)).channels.front();
                        curve << (historical ? "anterior" : "revisado") << ',' << sensitivity << ',' << hz
                              << ',' << inputDb << ','
                              << db(rms(out, out.size() * 2 / 3, out.size()) * std::numbers::sqrt2) << '\n';
                    }
                }
            }
        }

        std::ofstream steps(directory / "ataque-recuperacao.csv");
        steps << "receita,sensitivity,saida_forte_dbfs,saida_fraca_dbfs,sobressinal_db,ataque_1db_ms,"
                 "recuperacao_3db_ms,recuperacao_1db_ms\n" << std::fixed << std::setprecision(2);
        for (bool historical : {true, false})
        {
            for (float sensitivity : {0.0f, 0.5f, 1.0f})
            {
                const auto r = stepResponse(rig(library, historical, sensitivity,
                                                historical ? oldOutput : newOutput, nullptr));
                steps << (historical ? "anterior" : "revisado") << ',' << sensitivity << ',' << r.loudDb << ','
                      << r.quietDb << ',' << r.overshootDb << ',' << r.attackMs << ',' << r.recovery3Ms << ','
                      << r.recovery1Ms << '\n';
            }
        }

        if (argc >= 4)
        {
            std::vector<WavFile> takes;
            for (int i = 2; i < argc; ++i)
            {
                takes.push_back(wav::read(argv[i]));
                if (takes.back().channelCount() != 1 || takes.back().sampleRate != kRate)
                    throw std::runtime_error("use WAVs mono a 48 kHz");
            }
            std::vector<Note> notes;
            const WavFile input = mono(phrase(takes, notes));
            wav::write((directory / "frase-di.wav").string(), input);

            std::ofstream dynamics(directory / "frase-dinamica.csv");
            dynamics << "receita,sensitivity,diferenca_forte_leve_db,sustain_queda_db,rms_frase_dbfs,pico_dbfs\n"
                     << std::fixed << std::setprecision(2);
            const auto describe = [&](const std::string& label, float sensitivity, const WavFile& output) {
                const auto& s = output.channels.front();
                double strong = 0.0, soft = 0.0;
                int strongCount = 0, softCount = 0;
                for (std::size_t i = 0; i + 1 < notes.size(); ++i)
                {
                    const double level = rms(s, notes[i].start, notes[i].start + static_cast<std::size_t>(0.3 * kRate));
                    (notes[i].strong ? strong : soft) += db(level);
                    ++(notes[i].strong ? strongCount : softCount);
                }
                const std::size_t held = notes.back().start;
                const double early = rms(s, held + static_cast<std::size_t>(0.2 * kRate), held + static_cast<std::size_t>(0.5 * kRate));
                const double late = rms(s, held + static_cast<std::size_t>(3.5 * kRate), held + static_cast<std::size_t>(4.0 * kRate));
                dynamics << label << ',' << sensitivity << ',' << strong / strongCount - soft / softCount << ','
                         << db(early) - db(late) << ',' << db(rms(s, 0, s.size())) << ',' << db(peak(s)) << '\n';
            };
            describe("entrada", 0.0f, input);
            for (bool historical : {true, false})
            {
                for (float sensitivity : {0.0f, 0.5f, 1.0f})
                {
                    const auto out = render(rig(library, historical, sensitivity,
                                                historical ? oldOutput : newOutput, nullptr), input);
                    describe(historical ? "anterior" : "revisado", sensitivity, out);
                    if (!historical && sensitivity == 0.5f)
                        writeRaw(directory / "pedal-isolado-revisado.wav", out, 1.0 / std::max(1.0, peak(out.channels.front())));
                }
            }

            std::ofstream levels(directory / "niveis-rig.csv");
            levels << "amp,versao,rms_entrada_amp_dbfs,rms_apos_caixa_dbfs,pico_apos_caixa_dbfs,ajuste_escuta_db\n"
                   << std::fixed << std::setprecision(2);
            for (const char* amp : {"amp.american-clean", "amp.tweed-59"})
            {
                const auto bypass = render(bypassRig(library, amp), input);
                const auto before = render(rig(library, true, 0.5f, oldOutput, amp), input);
                const auto after = render(rig(library, false, 0.5f, newOutput, amp), input);
                const auto ampInputOld = render(rig(library, true, 0.5f, oldOutput, nullptr), input);
                const auto ampInputNew = render(rig(library, false, 0.5f, newOutput, nullptr), input);
                const double rawScale = 1.0 / std::max({1.0, peak(bypass.channels.front()),
                                                        peak(before.channels.front()), peak(after.channels.front())});
                const std::string prefix = std::string(amp).substr(4);
                writeRaw(directory / (prefix + "-bypass.wav"), bypass, rawScale);
                writeRaw(directory / (prefix + "-anterior.wav"), before, rawScale);
                writeRaw(directory / (prefix + "-revisado.wav"), after, rawScale);
                wav::write((directory / (prefix + "-comparativo.wav")).string(), comparison({&bypass, &before, &after}));
                const auto line = [&](const char* label, const WavFile& ampIn, const WavFile& out) {
                    const auto& a = ampIn.channels.front();
                    const auto& o = out.channels.front();
                    levels << amp << ',' << label << ',' << db(rms(a, 0, a.size())) << ','
                           << db(rms(o, 0, o.size())) << ',' << db(peak(o)) << ','
                           << db(0.08 / rms(o, 0, o.size())) << '\n';
                };
                line("bypass", input, bypass);
                line("anterior", ampInputOld, before);
                line("revisado", ampInputNew, after);

                std::vector<WavFile> sweep;
                for (float sensitivity : {0.0f, 0.5f, 1.0f})
                    sweep.push_back(render(rig(library, false, sensitivity, newOutput, amp), input));
                wav::write((directory / (prefix + "-sensitivity-tres-posicoes.wav")).string(),
                           comparison({&sweep[0], &sweep[1], &sweep[2]}));
            }

            std::ofstream outputs(directory / "faixa-output.csv");
            outputs << "output,rms_relativo_entrada_db,pico_dbfs\n" << std::fixed << std::setprecision(2);
            const double inputRms = rms(input.channels.front(), 0, input.channels.front().size());
            for (float output : {0.0f, 0.25f, 0.5f, 0.75f, newOutput, 1.0f})
            {
                const auto out = render(rig(library, false, 0.5f, output, nullptr), input).channels.front();
                outputs << output << ',' << db(rms(out, 0, out.size()) / inputRms) << ',' << db(peak(out)) << '\n';
            }

            std::ofstream timing(directory / "custo.csv");
            timing << "receita,mediana_us_por_bloco_128\n" << std::fixed << std::setprecision(2);
            for (bool historical : {true, false})
            {
                std::vector<double> runs;
                for (int pass = 0; pass < 7; ++pass)
                {
                    ModuleChain chain;
                    preset::apply(rig(library, historical, 0.5f, historical ? oldOutput : newOutput, nullptr), chain);
                    chain.prepare(kRate, 128);
                    std::vector<float> block(128);
                    const auto& source = input.channels.front();
                    const std::size_t blocks = source.size() / 128;
                    const auto begin = std::chrono::steady_clock::now();
                    for (std::size_t b = 0; b < blocks; ++b)
                    {
                        std::copy_n(source.begin() + static_cast<std::ptrdiff_t>(b * 128), 128, block.begin());
                        chain.process(block);
                    }
                    const auto end = std::chrono::steady_clock::now();
                    runs.push_back(std::chrono::duration<double, std::micro>(end - begin).count() / blocks);
                }
                std::sort(runs.begin(), runs.end());
                timing << (historical ? "anterior" : "revisado") << ',' << runs[3] << '\n';
            }
        }
        std::cout << "auditoria salva em " << directory << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
