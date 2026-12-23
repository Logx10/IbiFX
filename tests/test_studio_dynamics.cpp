// Testes do Studio Compressor, do Maximizer e do OutputAnalyzer: o
// compressor segura o que passa do threshold, o maximizer nunca passa do
// teto, e o medidor lê loudness, true peak e espectro onde devem estar.

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "GearLibrary.h"
#include "OutputAnalyzer.h"
#include "StudioDynamics.h"
#include "test_helpers.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

std::vector<float> sine(double frequency, double amplitude, std::size_t length, double phase = 0.0)
{
    std::vector<float> signal(length);
    for (std::size_t i = 0; i < length; ++i)
        signal[i] = static_cast<float>(amplitude * std::sin(kTwoPi * frequency * static_cast<double>(i) / kSampleRate + phase));
    return signal;
}

double rmsDb(const std::vector<float>& signal, std::size_t from)
{
    double sum = 0.0;
    for (std::size_t i = from; i < signal.size(); ++i) sum += static_cast<double>(signal[i]) * signal[i];
    return 10.0 * std::log10(sum / static_cast<double>(signal.size() - from));
}

float peak(const std::vector<float>& signal)
{
    float value = 0.0f;
    for (float x : signal) value = std::max(value, std::abs(x));
    return value;
}

void set(AudioModule& module, const char* id, float value)
{
    module.findParameter(id)->setValue(value);
}

void near(double actual, double expected, double tolerance, const std::string& message)
{
    check(std::abs(actual - expected) <= tolerance, message + " (" + std::to_string(actual) + ")");
}
}

int main()
{
    {
        // Abaixo do threshold o sinal passa; acima, o excesso cai pela razão.
        StudioCompressor compressor;
        set(compressor, "threshold", -20.0f);
        set(compressor, "ratio", 4.0f);
        set(compressor, "knee", 0.0f);
        compressor.prepare(kSampleRate, 512);
        auto quiet = sine(1000.0, 0.03, 48000);
        compressor.process(quiet);
        near(rmsDb(quiet, 24000), rmsDb(sine(1000.0, 0.03, 48000), 24000), 0.2, "sinal baixo passa sem compressão");
        auto loud = sine(1000.0, 1.0, 48000);
        compressor.process(loud);
        // Pico 0 dBFS, 20 dB acima do threshold: 4:1 tira 15 dB.
        near(rmsDb(loud, 24000) - rmsDb(sine(1000.0, 1.0, 48000), 24000), -15.0, 1.0, "4:1 tira 3/4 do excesso");
        check(compressor.gainReductionDb() > 13.0f, "medidor de redução acompanha");
    }
    {
        // Mix em zero devolve o sinal seco.
        StudioCompressor compressor;
        set(compressor, "mix", 0.0f);
        compressor.prepare(kSampleRate, 512);
        auto loud = sine(1000.0, 1.0, 9600);
        compressor.process(loud);
        near(rmsDb(loud, 4800), rmsDb(sine(1000.0, 1.0, 9600), 4800), 0.05, "mix zero é bypass paralelo");
    }
    {
        // Detecção ligada: um golpe só na esquerda abaixa os dois lados igual.
        StudioCompressor compressor;
        compressor.prepare(kSampleRate, 512);
        auto left = sine(1000.0, 1.0, 9600);
        auto right = sine(1000.0, 0.05, 9600);
        compressor.processStereo(left, right);
        const double leftDrop = rmsDb(left, 4800) - rmsDb(sine(1000.0, 1.0, 9600), 4800);
        const double rightDrop = rmsDb(right, 4800) - rmsDb(sine(1000.0, 0.05, 9600), 4800);
        near(leftDrop, rightDrop, 0.05, "L e R caem juntos");
        check(rightDrop < -3.0, "o lado baixo também foi comprimido");
    }
    {
        // Maximizer: +12 dB de drive e nada acima do teto.
        Maximizer maximizer;
        set(maximizer, "threshold", -12.0f);
        set(maximizer, "ceiling", -1.0f);
        maximizer.prepare(kSampleRate, 512);
        check(maximizer.latencySamples() > 0 && maximizer.latencySamples() < 96, "antecipação curta declarada");
        auto left = sine(220.0, 0.2, 48000);
        auto right = sine(330.0, 0.2, 48000);
        for (std::size_t i = 1000; i < 1010; ++i) left[i] = 1.0f; // pico isolado
        const double before = rmsDb(left, 0);
        maximizer.processStereo(left, right);
        const float ceiling = std::pow(10.0f, -1.0f / 20.0f);
        check(peak(left) <= ceiling + 1e-6f && peak(right) <= ceiling + 1e-6f, "nenhuma amostra passa do teto");
        check(rmsDb(left, 0) > before + 6.0, "o drive deixa mais alto");
        check(maximizer.gainReductionDb() > 0.0f, "medidor de redução acompanha");
    }
    {
        // Sem drive e abaixo do teto, só atrasa.
        Maximizer maximizer;
        maximizer.prepare(kSampleRate, 512);
        auto signal = sine(440.0, 0.3, 4800);
        const auto original = signal;
        maximizer.process(signal);
        const std::size_t delay = maximizer.latencySamples();
        float error = 0.0f;
        for (std::size_t i = delay + 100; i < signal.size(); ++i) error = std::max(error, std::abs(signal[i] - original[i - delay]));
        check(error < 1e-5f, "sinal baixo sai igual, atrasado pela antecipação");
    }
    {
        // BS.1770: um seno de 1 kHz em -20 dBFS nos dois canais lê ~-20 LUFS
        // (a curva K vale ~0 dB em 1 kHz; os dois canais somam +3 dB e o
        // -0,691 da norma compensa o seno, que tem RMS 3 dB abaixo do pico).
        OutputAnalyzer analyzer;
        analyzer.prepare(kSampleRate);
        const auto tone = sine(1000.0, 0.1, 48000 * 4);
        analyzer.process(tone.data(), tone.data(), tone.size());
        const auto loudness = analyzer.loudness();
        near(loudness.momentary, -20.0, 0.3, "momentary de um seno de -20 dBFS");
        near(loudness.integrated, -20.0, 0.3, "integrated estável");
        near(loudness.truePeakDb, -20.0, 0.2, "true peak de um seno lento é o pico");
        // Um canal só conta como os dois iguais (a guitarra sai nas duas caixas).
        OutputAnalyzer mono;
        mono.prepare(kSampleRate);
        mono.process(tone.data(), nullptr, tone.size());
        near(mono.loudness().momentary, loudness.momentary, 0.01, "mono mede como dual-mono");
    }
    {
        // Seno em fs/4 com fase de 45°: as amostras ficam em 0,707 do pico real.
        OutputAnalyzer analyzer;
        analyzer.prepare(kSampleRate);
        const auto tone = sine(kSampleRate / 4.0, 1.0, 9600, kTwoPi / 8.0);
        analyzer.process(tone.data(), tone.data(), tone.size());
        check(analyzer.loudness().truePeakDb > -1.0f && peak(tone) < 0.71f, "true peak acha o pico entre as amostras");
        analyzer.requestReset();
        const std::vector<float> silence(4800, 0.0f);
        analyzer.process(silence.data(), silence.data(), silence.size());
        check(analyzer.loudness().truePeakDb < -100.0f, "reset zera o pico");
    }
    {
        // O espectro acende a banda do tom, ~0 dB para escala cheia.
        OutputAnalyzer analyzer;
        analyzer.prepare(kSampleRate);
        const auto tone = sine(OutputAnalyzer::bandCenter(30), 1.0, 8192);
        analyzer.process(tone.data(), tone.data(), tone.size());
        std::array<float, OutputAnalyzer::kBands> bands{};
        check(analyzer.spectrum(bands), "espectro pronto depois do prepare");
        near(bands[30], 0.0, 1.0, "tom de escala cheia lê ~0 dB");
        check(bands[30] > bands[18] + 40.0f && bands[30] > bands[42] + 40.0f, "bandas longe do tom ficam baixas");
    }
    {
        GearLibrary library;
        const GearModel* compressor = library.find("rack.studio-compressor");
        const GearModel* maximizer = library.find("rack.maximizer");
        check(compressor && compressor->controls.size() == 8, "Studio Compressor no catálogo com 8 controles");
        check(maximizer && maximizer->controls.size() == 3, "Maximizer no catálogo com 3 controles");
    }
    return reportResults();
}
