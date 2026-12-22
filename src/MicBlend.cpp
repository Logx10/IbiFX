#include "MicBlend.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

#include "Fft.h"
#include "IRLoader.h"
#include "Resampler.h"

namespace micblend
{
namespace
{
constexpr double kLowHz = 80.0;
constexpr double kHighHz = 8000.0;

std::size_t nextPowerOfTwo(std::size_t value)
{
    std::size_t size = 1;
    while (size < value) size <<= 1;
    return size;
}

std::vector<Fft::Complex> spectrum(std::span<const float> ir, const Fft& fft)
{
    std::vector<Fft::Complex> data(fft.size());
    for (std::size_t i = 0; i < ir.size() && i < data.size(); ++i) data[i] = ir[i];
    fft.forward(data);
    return data;
}

// Correlação ponderada de A com B atrasado por delay amostras.
double correlationAt(const std::vector<std::complex<double>>& cross, const std::vector<double>& omega,
                     double norm, double delay)
{
    double sum = 0.0;
    for (std::size_t k = 0; k < cross.size(); ++k)
        sum += (cross[k] * std::polar(1.0, -omega[k] * delay)).real();
    return norm > 0.0 ? sum / norm : 0.0;
}
}

Report analyze(std::span<const float> a, std::span<const float> b, double sampleRate,
               float blend, float offsetMs, bool invert)
{
    Report report;
    if (a.empty() || b.empty() || sampleRate <= 0.0) return report;

    const double maxOffset = kMaxOffsetMs * 1e-3 * sampleRate;
    // Bin de no máximo 1 Hz, para a banda de 80 Hz ter bins de sobra, e
    // espaço para o atraso sem dar a volta na FFT.
    const std::size_t length = std::max(a.size(), b.size()) + static_cast<std::size_t>(std::ceil(maxOffset)) + 1;
    Fft fft;
    fft.prepare(nextPowerOfTwo(std::max(length, static_cast<std::size_t>(sampleRate))));
    const auto spectrumA = spectrum(a, fft);
    const auto spectrumB = spectrum(b, fft);
    const double binHz = sampleRate / static_cast<double>(fft.size());
    const double top = std::min(kHighHz, 0.45 * sampleRate);
    const auto first = static_cast<std::size_t>(std::ceil(kLowHz / binHz));
    const auto last = static_cast<std::size_t>(std::floor(top / binHz));

    // Espectro cruzado ponderado por 1/f, e a norma correspondente.
    std::vector<std::complex<double>> cross;
    std::vector<double> omega;
    double energyA = 0.0, energyB = 0.0;
    for (std::size_t k = first; k <= last; ++k)
    {
        const double weight = 1.0 / (k * binHz);
        const std::complex<double> ha(spectrumA[k]), hb(spectrumB[k]);
        cross.push_back(std::conj(ha) * hb * weight);
        omega.push_back(2.0 * std::numbers::pi * k / static_cast<double>(fft.size()));
        energyA += std::norm(ha) * weight;
        energyB += std::norm(hb) * weight;
    }
    const double norm = std::sqrt(energyA * energyB);

    const double delay = offsetMs * 1e-3 * sampleRate;
    const double sign = invert ? -1.0 : 1.0;
    report.correlation = static_cast<float>(sign * correlationAt(cross, omega, norm, delay));

    // Busca em passos de 0,01 ms, nos dois sentidos.
    const int steps = static_cast<int>(std::lround(kMaxOffsetMs / 0.01f));
    double best = 0.0;
    int bestStep = 0;
    for (int step = -steps; step <= steps; ++step)
    {
        const double value = correlationAt(cross, omega, norm, step * 0.01e-3 * sampleRate);
        // Empate fica com o atraso menor.
        if (std::abs(value) > std::abs(best) + 1e-9
            || (std::abs(std::abs(value) - std::abs(best)) <= 1e-9 && std::abs(step) < std::abs(bestStep)))
        {
            best = value;
            bestStep = step;
        }
    }
    report.suggestedOffsetMs = static_cast<float>(bestStep * 0.01);
    report.suggestedInvert = best < 0.0;
    report.suggestedCorrelation = static_cast<float>(std::abs(best));

    // Perda por terço de oitava, contra a soma sempre em fase.
    const double weightA = 1.0 - blend, weightB = blend;
    for (double center = kLowHz; center <= top * 1.0001; center *= std::pow(2.0, 1.0 / 3.0))
    {
        const double low = center * std::pow(2.0, -1.0 / 6.0), high = center * std::pow(2.0, 1.0 / 6.0);
        double mixed = 0.0, ideal = 0.0;
        for (std::size_t k = static_cast<std::size_t>(std::ceil(low / binHz));
             k <= static_cast<std::size_t>(std::floor(high / binHz)) && k < fft.size() / 2; ++k)
        {
            const std::complex<double> ha(spectrumA[k]), hb(spectrumB[k]);
            const double w = 2.0 * std::numbers::pi * k / static_cast<double>(fft.size());
            const auto sum = weightA * ha + weightB * sign * hb * std::polar(1.0, -w * delay);
            const double in = weightA * std::abs(ha) + weightB * std::abs(hb);
            mixed += std::norm(sum);
            ideal += in * in;
        }
        if (ideal <= 0.0) continue;
        const double loss = 10.0 * std::log10(std::max(mixed, 1e-30) / ideal);
        if (loss < report.worstLossDb)
        {
            report.worstLossDb = static_cast<float>(loss);
            report.worstLossHz = static_cast<float>(center);
        }
    }
    return report;
}

Report analyzeFiles(const std::string& pathA, const std::string& pathB, double sampleRate,
                    float blend, float offsetMs, bool invert)
{
    const auto load = [&](const std::string& path) {
        ImpulseResponse ir = readImpulseResponse(path);
        normalizeImpulseResponseLevel(ir.samples, ir.sampleRate);
        if (ir.sampleRate <= 0.0 || ir.sampleRate == sampleRate) return ir.samples;
        auto converted = resample(ir.samples, ir.sampleRate, sampleRate);
        for (float& tap : converted) tap *= static_cast<float>(ir.sampleRate / sampleRate);
        return converted;
    };
    const auto a = load(pathA);
    const auto b = load(pathB);
    return analyze(a, b, sampleRate, blend, offsetMs, invert);
}
}
