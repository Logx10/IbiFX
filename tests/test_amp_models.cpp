#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "GearLibrary.h"
#include "ModuleChain.h"
#include "Preset.h"
#include "test_helpers.h"

namespace
{
std::vector<float> input(double rate, std::size_t count)
{
    std::vector<float> result(count);
    for (std::size_t n = 0; n < count; ++n)
        result[n] = static_cast<float>(0.15 * std::sin(6.283185307179586 * 82.41 * n / rate)
                                     + 0.05 * std::sin(6.283185307179586 * 1100.0 * n / rate));
    return result;
}

std::vector<float> render(ModuleChain& chain, const std::vector<float>& source, std::size_t blockSize)
{
    auto result = source;
    std::vector<float> block;
    block.reserve(blockSize);
    for (std::size_t start = 0; start < result.size(); start += blockSize)
    {
        const auto count = std::min(blockSize, result.size() - start);
        block.assign(result.begin() + static_cast<std::ptrdiff_t>(start),
                     result.begin() + static_cast<std::ptrdiff_t>(start + count));
        chain.process(block);
        std::copy(block.begin(), block.end(), result.begin() + static_cast<std::ptrdiff_t>(start));
    }
    return result;
}

void testCatalogSafety(const GearLibrary& library, const GearModel& amp)
{
    for (double rate : {44100.0, 48000.0, 96000.0})
    {
        for (int setting = 0; setting < 3; ++setting)
        {
            ModuleChain chain;
            preset::apply(library.buildSignalChain({amp.id}, "Safety"), chain);
            if (setting != 0)
                for (const auto& control : amp.controls)
                    chain.moduleAt(control.moduleOffset).findParameter(control.parameterId)
                        ->setValue(setting == 1 ? control.minValue : control.maxValue);
            chain.prepare(rate, 127);
            const auto signal = input(rate, 4096);
            const auto output = render(chain, signal, 127);
            const bool stable = std::all_of(output.begin(), output.end(), [](float x) {
                return std::isfinite(x) && std::fabs(x) < 10.0f;
            });
            check(stable, amp.id + " estavel: taxa=" + std::to_string(rate)
                          + " ajuste=" + std::to_string(setting));
            if (setting == 0)
                check(std::any_of(output.begin(), output.end(), [](float x) { return std::fabs(x) > 1e-6f; }),
                      amp.id + " produz audio no padrao");
            chain.reset();
            std::vector<float> silence(256, 0.0f);
            chain.process(silence);
            check(std::all_of(silence.begin(), silence.end(), [](float x) { return x == 0.0f; }),
                  amp.id + " reset remove notas anteriores");
        }
    }
}

void testBlockBoundaries(const GearLibrary& library, const GearModel& amp)
{
    const auto recipe = library.buildSignalChain({amp.id}, "Blocks");
    ModuleChain one, many;
    preset::apply(recipe, one);
    preset::apply(recipe, many);
    one.prepare(48000.0, 1);
    many.prepare(48000.0, 128);
    const auto source = input(48000.0, 4096);
    check(render(one, source, 1) == render(many, source, 128),
          amp.id + " mesmo audio com blocos de 1 e 128 amostras");
    one.setBypassed(0, true);
    // Bypass da receita inteira: impede que um amp multi-módulo fique
    // parcialmente ligado por erro na seleção dos índices.
    for (std::size_t m = 0; m < one.size(); ++m) one.setBypassed(m, true);
    one.reset();
    // O bypass mantém a latência declarada: sai a entrada, atrasada por ela.
    std::vector<float> delayed(source.size(), 0.0f);
    const std::size_t latency = one.latencySamples();
    std::copy(source.begin(), source.end() - static_cast<std::ptrdiff_t>(latency),
              delayed.begin() + static_cast<std::ptrdiff_t>(latency));
    check(render(one, source, 1) == delayed, amp.id + " bypass integral preserva entrada atrasada");
}

void testMasterChangesPowerDrive(const GearLibrary& library)
{
    for (const std::string id : {"amp.brit-plexi", "amp.brit-silver"})
    {
        const auto* model = library.find(id);
        const GearControl* master = nullptr;
        const GearControl* output = nullptr;
        for (const auto& c : model->controls)
        {
            if (c.label == "Power Master") master = &c;
            if (c.label == "Output") output = &c;
        }
        check(master && output && master->moduleOffset < output->moduleOffset,
              id + " separa master de potencia e saida");
        if (!master || !output) continue;
        const auto source = input(48000.0, 4096);
        const auto make = [&](bool powerChange, bool outputChange) {
            ModuleChain chain;
            preset::apply(library.buildSignalChain({id}, "Masters"), chain);
            if (powerChange)
            {
                auto* p = chain.moduleAt(master->moduleOffset).findParameter(master->parameterId);
                p->setValue(p->value() * 0.5f);
            }
            if (outputChange)
            {
                auto* p = chain.moduleAt(output->moduleOffset).findParameter(output->parameterId);
                p->setValue(p->value() * 2.0f);
            }
            chain.prepare(48000.0, 128);
            return render(chain, source, 128);
        };
        const auto base = make(false, false), louder = make(false, true), cleaner = make(true, false);
        float outputError = 0.0f, powerDifference = 0.0f;
        for (std::size_t n = 512; n < base.size(); ++n)
        {
            outputError = std::max(outputError, std::fabs(louder[n] - 2.0f * base[n]));
            powerDifference = std::max(powerDifference, std::fabs(cleaner[n] - 0.5f * base[n]));
        }
        check(outputError < 1e-6f, "Output muda volume sem mudar saturacao: " + id);
        check(powerDifference > 0.001f, "Power Master muda a saturacao: " + id);
    }
}

double toneLevel(const GearLibrary& library, const std::string& id, float amplitude, int mode = -1)
{
    ModuleChain chain;
    preset::apply(library.buildSignalChain({id}, "Dynamics"), chain);
    if (mode >= 0)
    {
        chain.moduleAt(0).findParameter("lead")->setValue(mode == 2 ? 1.0f : 0.0f);
        chain.moduleAt(0).findParameter("clean")->setValue(mode == 0 ? 1.0f : 0.0f);
    }
    chain.prepare(48000.0, 128);
    std::vector<float> source(48000);
    for (std::size_t n = 0; n < source.size(); ++n)
        source[n] = amplitude * static_cast<float>(std::sin(6.283185307179586 * 220.0 * n / 48000.0));
    const auto output = render(chain, source, 128);
    double sum = 0.0;
    for (std::size_t n = 24000; n < output.size(); ++n) sum += output[n] * output[n];
    return std::sqrt(sum / 24000.0);
}

void testUsefulDynamicsAndChannelBalance(const GearLibrary& library)
{
    for (const std::string id : {"amp.brit-plexi", "amp.brit-800", "amp.modern-hi-gain"})
    {
        const double span = 20.0 * std::log10(toneLevel(library, id, 0.3f) / toneLevel(library, id, 0.01f));
        const double minimum = id == "amp.brit-plexi" ? 10.0 : 3.0;
        // O Plexi deixa mais margem na potência para o EQ. Ainda comprime
        // pelo menos 5,5 dB em relação aos 29,54 dB da entrada.
        const double maximum = id == "amp.brit-plexi" ? 24.0 : 20.0;
        check(span > minimum, id + " responde ao volume de entrada no padrao");
        check(span < maximum, id + " ainda comprime como amp saturado");
    }
    const double clean = toneLevel(library, "amp.ironheart-120", 0.08f, 0);
    double lowest = clean, highest = clean;
    for (int mode : {1, 2})
    {
        const double channel = toneLevel(library, "amp.ironheart-120", 0.08f, mode);
        lowest = std::min(lowest, channel); highest = std::max(highest, channel);
    }
    check(20.0 * std::log10(highest / lowest) < 3.0,
          "Ironheart: todos os pares de canais ficam a menos de 3dB no nivel de referencia");
}

void testToneControlsThroughPowerAmp(const GearLibrary& library)
{
    // O stack isolado pode responder bem e a potência comprimir quase toda
    // a diferença. Meça a fundamental depois da receita completa.
    for (const std::string id : {"amp.american-clean", "amp.brit-200", "amp.brit-silver", "amp.modern-hi-gain",
                                 "amp.tweed-59", "amp.brit-plexi", "amp.brit-800", "amp.chime-30"})
    {
        const auto* model = library.find(id);
        const auto& controls = model->controls;
        const auto renderAt = [&](const char* knob, float position, double frequency, float level) {
            ModuleChain chain;
            preset::apply(library.buildSignalChain({id}, "Knobs"), chain);
            for (const auto& control : controls)
                if (control.parameterId == "bass" || control.parameterId == "mid" || control.parameterId == "treble")
                    chain.moduleAt(control.moduleOffset).findParameter(control.parameterId)
                        ->setValue(control.parameterId == knob ? position : 0.5f);
            chain.prepare(48000.0, 128);
            std::vector<float> signal(24000);
            constexpr double twoPi = 6.283185307179586;
            for (std::size_t n = 0; n < signal.size(); ++n)
                signal[n] = level * static_cast<float>(std::sin(twoPi * frequency * n / 48000.0));
            const auto output = render(chain, signal, 128);
            double real = 0.0, imag = 0.0;
            for (std::size_t n = signal.size() / 2; n < signal.size(); ++n)
            {
                const double angle = twoPi * frequency * n / 48000.0;
                real += output[n] * std::cos(angle);
                imag += output[n] * std::sin(angle);
            }
            return std::hypot(real, imag);
        };
        // No Twin com os botões no meio, a cava que o Middle preenche fica perto de 500 Hz.
        const double midHz = id == "amp.american-clean" ? 500.0 : 750.0;
        for (const auto& [knob, hz] : {std::pair{"bass", 120.0}, {"mid", midHz}, {"treble", 3000.0}})
        {
            // A rede Top Boost não tem Middle.
            if (id == "amp.chime-30" && std::string(knob) == "mid") continue;
            // No Plexi e no 800 o bright e a Presence levam o agudo à potência
            // já alto, e um tom puro forte só mede a saturação dela. Neles a
            // exigência é com som fraco; com som forte, o knob ainda age.
            const bool brit = GearLibrary::britVoicing(id) != nullptr;
            const auto swingAt = [&](float level) {
                return 20.0 * std::log10(renderAt(knob, 0.75f, hz, level) / renderAt(knob, 0.25f, hz, level));
            };
            // O Modern satura antes disso: um tom puro forte sai quase igual em
            // qualquer posição. Com guitarra, os knobs têm o alcance medido em
            // docs/canais-amps.md.
            const double loud = id == "amp.modern-hi-gain" ? 0.3 : 0.5;
            // O pré do 200 entra 2,6 vezes mais alto: o mesmo aperto pede um tom menor.
            const float loudLevel = id == "amp.brit-200" ? 0.12f / 2.6f : 0.12f;
            if (brit) check(swingAt(loudLevel) > loud, id + ": " + knob + " ainda age com som forte");
            const double swing = swingAt(id == "amp.modern-hi-gain" ? 0.003f : brit ? 0.01f : 0.12f);
            check(swing > 2.1, id + " varia mais de 2,1 dB em " + knob + " depois da potencia");
        }
    }
}

void testBlackfaceToneShapesPreampDistortion(const GearLibrary& library)
{
    constexpr double rate = 48000.0;
    constexpr double radiansPerSample = 6.283185307179586 * 120.0 / rate;
    std::vector<float> signal(24000);
    for (std::size_t n = 0; n < signal.size(); ++n)
        signal[n] = 0.35f * static_cast<float>(std::sin(radiansPerSample * n));

    auto preamp = library.buildSignalChain({"amp.american-clean"}, "Blackface");
    preamp.modules.resize(1);
    preamp.chainItems.clear();
    const auto renderAt = [&](float bass, float volume) {
        ModuleChain chain;
        preset::apply(preamp, chain);
        auto& module = chain.moduleAt(0);
        module.findParameter("bass")->setValue(bass);
        module.findParameter("mid")->setValue(0.5f);
        module.findParameter("treble")->setValue(0.5f);
        module.findParameter("volume")->setValue(volume);
        chain.prepare(rate, 128);
        return render(chain, signal, 128);
    };
    const auto harmonicDistortion = [&](const std::vector<float>& output) {
        double fundamental = 0.0;
        double harmonicEnergy = 0.0;
        for (int harmonic = 1; harmonic <= 8; ++harmonic)
        {
            double real = 0.0, imag = 0.0;
            for (std::size_t n = output.size() / 2; n < output.size(); ++n)
            {
                const double angle = harmonic * radiansPerSample * n;
                real += output[n] * std::cos(angle);
                imag += output[n] * std::sin(angle);
            }
            const double energy = real * real + imag * imag;
            if (harmonic == 1) fundamental = energy;
            else harmonicEnergy += energy;
        }
        return std::sqrt(harmonicEnergy / fundamental);
    };
    check(harmonicDistortion(renderAt(0.75f, 0.85f)) > 0.06
          && harmonicDistortion(renderAt(0.25f, 0.85f)) < 0.015,
          "AB763: Bass altera a saturacao antes da potencia com Volume alto");
    const auto muted = renderAt(0.75f, 0.0f);
    check(std::all_of(muted.begin() + muted.size() / 2, muted.end(),
                      [](float sample) { return std::fabs(sample) < 1e-6f; }),
          "AB763: Volume no zero aterra a entrada do segundo triodo");

    // Bright: 120 pF por cima do Volume, que somem com ele aberto.
    const auto lift = [&](float volume, double hertz) {
        double level[2]{};
        for (const int bright : {0, 1})
        {
            ModuleChain chain;
            preset::apply(preamp, chain);
            chain.moduleAt(0).findParameter("bright")->setValue(static_cast<float>(bright));
            chain.moduleAt(0).findParameter("volume")->setValue(volume);
            chain.prepare(rate, 128);
            std::vector<float> tone(12000);
            for (std::size_t n = 0; n < tone.size(); ++n)
                tone[n] = 0.01f * static_cast<float>(std::sin(6.283185307179586 * hertz * n / rate));
            for (const auto out = render(chain, tone, 128); const float x : std::vector<float>(out.begin() + 6000, out.end()))
                level[bright] += x * x;
        }
        return 10.0 * std::log10(level[1] / level[0]);
    };
    check(lift(0.3f, 5000.0) > 6.0 && std::fabs(lift(0.3f, 100.0)) < 1.0, "AB763: Bright levanta o agudo com Volume baixo");
    check(std::fabs(lift(1.0f, 5000.0)) < 0.5, "AB763: Bright some com o Volume aberto");
}
}

int main()
{
    GearLibrary library;
    for (const auto* amp : library.modelsIn(GearCategory::Amp))
    {
        testCatalogSafety(library, *amp);
        testBlockBoundaries(library, *amp);
    }
    testMasterChangesPowerDrive(library);
    testUsefulDynamicsAndChannelBalance(library);
    testToneControlsThroughPowerAmp(library);
    testBlackfaceToneShapesPreampDistortion(library);
    return reportResults();
}
