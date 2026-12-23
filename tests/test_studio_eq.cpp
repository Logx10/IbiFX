// Testes do StudioEQ: neutro passa intacto, cada banda mexe na sua região,
// os cortes cortam e a mudança de knob é suave.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "GearLibrary.h"
#include "StudioEQ.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

std::vector<float> sine(double frequency, std::size_t length)
{
    std::vector<float> signal(length);
    for (std::size_t i = 0; i < length; ++i)
        signal[i] = 0.1f * static_cast<float>(std::sin(kTwoPi * frequency * static_cast<double>(i) / kSampleRate));
    return signal;
}

// Ganho medido em dB num seno, depois de o filtro assentar.
double gainAtDb(StudioEQ& eq, double frequency)
{
    eq.prepare(kSampleRate, 512);
    auto signal = sine(frequency, static_cast<std::size_t>(kSampleRate / 2));
    eq.process(signal);
    double out = 0.0, in = 0.0;
    const auto reference = sine(frequency, signal.size());
    for (std::size_t i = signal.size() / 2; i < signal.size(); ++i)
    {
        out += static_cast<double>(signal[i]) * signal[i];
        in += static_cast<double>(reference[i]) * reference[i];
    }
    return 10.0 * std::log10(out / in);
}

void near(double actual, double expected, double tolerance, const std::string& description)
{
    check(std::abs(actual - expected) <= tolerance, description + " (obtido " + std::to_string(actual) + ")");
}

void set(StudioEQ& eq, const std::string& id, float value)
{
    eq.findParameter(id)->setValue(value);
}
}

int main()
{
    {
        StudioEQ eq;
        for (double f : {40.0, 300.0, 1000.0, 3500.0, 12000.0})
            near(gainAtDb(eq, f), 0.0, 0.05, "neutro passa intacto em " + std::to_string(static_cast<int>(f)) + " Hz");
    }
    {
        StudioEQ eq;
        set(eq, "lowMidFreq", 300.0f);
        set(eq, "lowMidGain", -9.0f);
        set(eq, "lowMidQ", 2.0f);
        const double center = gainAtDb(eq, 300.0);
        near(center, -9.0, 0.3, "corte estreito em 300 Hz");
        check(gainAtDb(eq, 3000.0) > -0.5, "corte estreito não mexe em 3 kHz");
        near(eq.responseDb(300.0), center, 0.3, "resposta calculada bate com a medida");
    }
    {
        StudioEQ eq;
        set(eq, "highMidFreq", 3000.0f);
        set(eq, "highMidGain", 6.0f);
        near(gainAtDb(eq, 3000.0), 6.0, 0.3, "sino de presença em 3 kHz");
    }
    {
        StudioEQ eq;
        set(eq, "lowCut", 100.0f);
        set(eq, "highCut", 8000.0f);
        check(gainAtDb(eq, 30.0) < -15.0, "low cut tira subgrave");
        check(gainAtDb(eq, 16000.0) < -9.0, "high cut tira o chiado");
        check(std::abs(gainAtDb(eq, 1000.0)) < 0.5, "o meio passa com os dois cortes");
    }
    {
        StudioEQ eq;
        set(eq, "lowGain", 6.0f);
        set(eq, "highGain", -6.0f);
        set(eq, "level", -3.0f);
        check(gainAtDb(eq, 50.0) > 1.5, "prateleira de grave sobe o grave");
        check(gainAtDb(eq, 15000.0) < -7.0, "prateleira de agudo e level descem o agudo");
    }
    {
        // Um knob girado no meio do som não pula de uma vez.
        StudioEQ eq;
        eq.prepare(kSampleRate, 512);
        auto warm = sine(1000.0, 4800);
        eq.process(warm);
        set(eq, "level", -12.0f);
        auto block = sine(1000.0, 4800);
        eq.process(block);
        float early = 0.0f, late = 0.0f;
        for (std::size_t i = 0; i < 96; ++i) early = std::max(early, std::abs(block[i]));
        for (std::size_t i = block.size() - 96; i < block.size(); ++i) late = std::max(late, std::abs(block[i]));
        check(early > late * 2.0f, "level desce em rampa, sem degrau");
    }
    {
        GearLibrary library;
        const GearModel* model = library.find("eq.studio");
        check(model != nullptr && model->controls.size() == 16, "Studio EQ no catálogo com os 16 controles");
    }
    return reportResults();
}
