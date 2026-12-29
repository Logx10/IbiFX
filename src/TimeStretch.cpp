#include "TimeStretch.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

namespace
{
constexpr double kPi = 3.14159265358979323846;

float at(const std::vector<float>& signal, std::int64_t index)
{
    if (index < 0 || static_cast<std::size_t>(index) >= signal.size()) return 0.0f;
    return signal[static_cast<std::size_t>(index)];
}

// Semelhança entre o trecho que começa em `candidate` e a continuação
// natural da janela anterior (a cada duas amostras, como no original).
float similarity(const std::vector<float>& signal, std::int64_t natural, std::int64_t candidate, std::int64_t hop)
{
    float cross = 0.0f, energy = 1e-9f;
    for (std::int64_t i = 0; i < hop; i += 2)
    {
        const float a = at(signal, natural + i), b = at(signal, candidate + i);
        cross += a * b;
        energy += b * b;
    }
    return cross / std::sqrt(energy);
}

// Busca grossa de 4 em 4 amostras e depois refinada ±3 em volta do melhor.
std::int64_t bestStart(const std::vector<float>& signal, std::int64_t nominal, std::int64_t natural, std::int64_t tolerance,
                       std::int64_t hop)
{
    const std::int64_t low = std::max<std::int64_t>(nominal - tolerance, 0), high = nominal + tolerance;
    std::int64_t best = std::max<std::int64_t>(nominal, 0);
    float bestScore = -std::numeric_limits<float>::infinity();
    auto consider = [&](std::int64_t candidate) {
        const float score = similarity(signal, natural, candidate, hop);
        if (score > bestScore)
        {
            bestScore = score;
            best = candidate;
        }
    };
    for (std::int64_t candidate = low; candidate <= high; candidate += 4) consider(candidate);
    const std::int64_t refineLow = std::max(best - 3, low), refineHigh = std::min(best + 3, high);
    for (std::int64_t candidate = refineLow; candidate <= refineHigh; ++candidate) consider(candidate);
    return best;
}

// Estica `guide` e, se houver, `follower` com os recortes escolhidos nele.
void stretch(std::vector<float>& guide, std::vector<float>* follower, double ratio, double sampleRate)
{
    if (!std::isfinite(ratio)) ratio = 1.0;
    ratio = std::clamp(ratio, 0.1, 10.0);
    const auto outputLength = static_cast<std::size_t>(std::llround(static_cast<double>(guide.size()) * ratio));
    if (guide.empty() || std::abs(ratio - 1.0) < 1e-9) return;

    const double rate = std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0;
    const auto frame = std::clamp<std::size_t>(static_cast<std::size_t>(rate * 0.04) & ~std::size_t{1}, 64, 8192);
    const auto hop = static_cast<std::int64_t>(frame / 2);
    const auto tolerance = static_cast<std::int64_t>(std::clamp(rate * 0.010, 8.0, 2048.0));

    std::vector<float> window(frame);
    for (std::size_t i = 0; i < frame; ++i)
        window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(frame)));

    std::vector<float> output(outputLength + frame, 0.0f), weight(outputLength + frame, 0.0f);
    std::vector<float> followerOutput(follower ? outputLength + frame : 0, 0.0f);
    const auto overlapAdd = [&](const std::vector<float>& from, std::vector<float>& to, std::int64_t inPosition, std::size_t outPosition) {
        for (std::size_t i = 0; i < frame; ++i)
            to[outPosition + i] += at(from, inPosition + static_cast<std::int64_t>(i)) * window[i];
    };
    std::int64_t previous = 0;
    for (std::size_t k = 0;; ++k)
    {
        const std::size_t outPosition = k * static_cast<std::size_t>(hop);
        if (outPosition >= outputLength) break;
        const std::int64_t inPosition = k == 0
            ? 0
            : bestStart(guide, std::llround(static_cast<double>(outPosition) / ratio), previous + hop, tolerance, hop);
        overlapAdd(guide, output, inPosition, outPosition);
        if (follower) overlapAdd(*follower, followerOutput, inPosition, outPosition);
        for (std::size_t i = 0; i < frame; ++i) weight[outPosition + i] += window[i];
        previous = inPosition;
    }
    const auto finish = [&](std::vector<float>& result, std::vector<float>& destination) {
        for (std::size_t i = 0; i < outputLength; ++i)
            if (weight[i] > 1e-3f) result[i] /= weight[i];
        result.resize(outputLength);
        destination = std::move(result);
    };
    finish(output, guide);
    if (follower) finish(followerOutput, *follower);
}
}

std::vector<float> timeStretch(const std::vector<float>& input, double ratio, double sampleRate)
{
    std::vector<float> output(input);
    stretch(output, nullptr, ratio, sampleRate);
    return output;
}

void timeStretchPair(std::vector<float>& guide, std::vector<float>& follower, double ratio, double sampleRate)
{
    if (guide.size() != follower.size()) throw std::invalid_argument("os dois sinais precisam ter o mesmo tamanho");
    stretch(guide, &follower, ratio, sampleRate);
}
