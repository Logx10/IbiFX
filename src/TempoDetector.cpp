#include "TempoDetector.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <span>

#include "Fft.h"

namespace
{
constexpr double kMinBpm = 40.0, kMaxBpm = 240.0;

// Abaixo disto não há repetições suficientes para confiar no resultado.
constexpr double kMinSeconds = 4.0;

// Limite de periodicidade: abaixo, o "andamento" é coincidência de ruído.
constexpr double kMinConfidence = 0.12;

struct BandWeight
{
    std::size_t bin;
    float weight;
};

// Filtros triangulares, 24 por oitava, de 30 Hz a 20 kHz, sem repetir quando
// os bins são mais largos que isso. Os pesos de cada um somam 1.
std::vector<std::vector<BandWeight>> logBands(std::size_t size, double sampleRate)
{
    const double binHertz = sampleRate / static_cast<double>(size);
    const double top = std::min(20000.0, sampleRate * 0.45);
    std::vector<std::size_t> centres;
    for (double hertz = 30.0; hertz <= top; hertz *= std::exp2(1.0 / 24.0))
    {
        const auto bin = static_cast<std::size_t>(std::llround(hertz / binHertz));
        if (centres.empty() || bin > centres.back()) centres.push_back(bin);
    }

    std::vector<std::vector<BandWeight>> bands;
    for (std::size_t i = 0; i + 2 < centres.size(); ++i)
    {
        const std::size_t low = centres[i], middle = centres[i + 1], high = centres[i + 2];
        std::vector<BandWeight> band;
        float sum = 0.0f;
        for (std::size_t bin = low + 1; bin < high; ++bin)
        {
            const float weight = bin <= middle ? static_cast<float>(bin - low) / static_cast<float>(middle - low)
                                               : static_cast<float>(high - bin) / static_cast<float>(high - middle);
            band.push_back({bin, weight});
            sum += weight;
        }
        for (BandWeight& entry : band) entry.weight /= sum;
        bands.push_back(std::move(band));
    }
    return bands;
}

// A curva de ataques: um valor a cada hop amostras.
struct Novelty
{
    std::size_t window = 0;
    std::size_t hop = 0;
    std::vector<float> flux;
    std::vector<float> energy;
};

Novelty analyzeNovelty(const std::vector<float>& signal, double sampleRate)
{
    Novelty result;
    const std::size_t size = std::bit_ceil(std::clamp<std::size_t>(static_cast<std::size_t>(sampleRate * 0.012), 64, 8192));
    result.window = size;
    result.hop = size / 4;
    if (signal.size() < size) return result;

    const auto bands = logBands(size, sampleRate);
    Fft fft;
    fft.prepare(size);
    std::vector<float> window(size);
    for (std::size_t i = 0; i < size; ++i)
        window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(size)));

    // Magnitude relativa a uma senoide de fundo de escala; abaixo de uns
    // -80 dB a banda quase não conta.
    const float gain = 1.0e4f / (static_cast<float>(size) / 4.0f);
    const std::size_t frames = (signal.size() - size) / result.hop + 1;
    result.flux.reserve(frames);
    result.energy.reserve(frames);

    std::vector<Fft::Complex> buffer(size);
    std::vector<float> magnitude(size / 2 + 1), current(bands.size()), previous;

    const auto addFrame = [&] {
        float energy = 0.0f;
        for (const float value : magnitude) energy += value * value;
        result.energy.push_back(energy);
        for (std::size_t b = 0; b < bands.size(); ++b)
        {
            float level = 0.0f;
            for (const BandWeight& entry : bands[b]) level += magnitude[entry.bin] * entry.weight;
            current[b] = std::log10(1.0f + gain * level);
        }
        float flux = 0.0f;
        if (!previous.empty())
            for (std::size_t b = 0; b < bands.size(); ++b)
            {
                float before = previous[b];
                if (b > 0) before = std::max(before, previous[b - 1]);
                if (b + 1 < bands.size()) before = std::max(before, previous[b + 1]);
                flux += std::max(current[b] - before, 0.0f);
            }
        result.flux.push_back(flux);
        previous = current;
    };

    // Dois quadros por FFT, um na parte real e outro na imaginária: o
    // espectro de um sinal real é simétrico, e isso permite separá-los.
    for (std::size_t frame = 0; frame < frames; frame += 2)
    {
        const bool pair = frame + 1 < frames;
        for (std::size_t i = 0; i < size; ++i)
        {
            const auto sample = [&](std::size_t start) {
                const float value = signal[start + i];
                return std::isfinite(value) ? value * window[i] : 0.0f;
            };
            buffer[i] = {sample(frame * result.hop), pair ? sample((frame + 1) * result.hop) : 0.0f};
        }
        fft.forward(buffer);
        const auto split = [&](bool second) {
            for (std::size_t bin = 0; bin <= size / 2; ++bin)
            {
                const Fft::Complex a = buffer[bin], b = std::conj(buffer[(size - bin) % size]);
                magnitude[bin] = 0.5f * std::abs(second ? a - b : a + b);
            }
        };
        split(false);
        addFrame();
        if (pair)
        {
            split(true);
            addFrame();
        }
    }
    return result;
}

struct Attack
{
    std::size_t sample;
    double contrast;
};

// Onde começa o ataque achado num quadro. O espectro sobe assim que a janela
// encosta no ataque, então ele pode estar até meia janela depois do quadro.
// Procura o degrau de energia (com passa-altas): o ponto em que os 3 ms
// seguintes mais ganham dos 6 ms anteriores; depois volta até onde a energia
// cruza o meio, em dB, entre os dois.
Attack attackStart(const std::vector<float>& signal, std::size_t frame, std::size_t size, double sampleRate)
{
    const auto length = [&](double seconds) { return std::max<std::size_t>(static_cast<std::size_t>(sampleRate * seconds), 1); };
    const std::size_t before = length(0.006), after = length(0.003), brief = length(0.0005);
    const std::size_t from = frame - std::min(frame, before), to = frame + size + size / 2 + after;

    const auto sample = [&](std::size_t i) {
        return i < signal.size() && std::isfinite(signal[i]) ? static_cast<double>(signal[i]) : 0.0;
    };
    std::vector<double> cumulative(to - from + 1, 0.0);
    for (std::size_t i = from; i < to; ++i)
    {
        const double difference = sample(i) - (i > 0 ? sample(i - 1) : 0.0);
        cumulative[i - from + 1] = cumulative[i - from] + difference * difference;
    }
    const auto mean = [&](std::size_t a, std::size_t b) {
        a = std::clamp(a, from, to);
        b = std::clamp(b, from, to);
        return (cumulative[b - from] - cumulative[a - from]) / static_cast<double>(std::max<std::size_t>(b - a, 1));
    };
    const auto back = [&](std::size_t k) { return k - std::min(k, before); };
    const auto contrast = [&](std::size_t k) { return std::log((mean(k, k + after) + 1e-12) / (mean(back(k), k) + 1e-12)); };

    Attack best{frame, contrast(frame)};
    for (std::size_t k = frame + 1; k < frame + size + size / 2; ++k)
        if (const double value = contrast(k); value > best.contrast) best = {k, value};

    const double level = std::sqrt(mean(back(best.sample), best.sample) * mean(best.sample, best.sample + after));
    for (std::size_t i = best.sample - std::min(best.sample, after); i <= best.sample; ++i)
        if (mean(i, i + brief) > level) return {i, best.contrast};
    return best;
}

std::vector<std::size_t> pickOnsets(const std::vector<float>& signal, const Novelty& novelty, double sampleRate, float sensitivity)
{
    std::vector<std::size_t> onsets;
    const std::vector<float>& flux = novelty.flux;
    const auto framesOf = [&](double seconds) {
        return std::max<std::size_t>(static_cast<std::size_t>(seconds * sampleRate) / novelty.hop, 1);
    };
    const std::size_t near = framesOf(0.03), before = framesOf(0.1), after = framesOf(0.07);
    const float delta = 2.5f * std::exp2((0.5f - sensitivity) * 4.0f);

    std::size_t last = 0;
    bool any = false;
    for (std::size_t m = 0; m < flux.size(); ++m)
    {
        const auto span = [&](std::size_t a, std::size_t b) {
            const std::size_t start = m - std::min(m, a), end = std::min(m + b + 1, flux.size());
            return std::span(flux).subspan(start, end - start);
        };
        const float current = flux[m];
        const auto nearby = span(near, near), around = span(before, after);
        float sum = 0.0f;
        for (const float value : around) sum += value;
        if (current <= 0.0f || current < *std::max_element(nearby.begin(), nearby.end())
            || current < sum / static_cast<float>(around.size()) + delta || (any && m - last < near))
            continue;

        // Um corte rápido espalha energia entre os parciais e parece uma
        // subida. A borda é fraca e a energia não cresce, ao contrário de um
        // ataque de verdade.
        const Attack attack = attackStart(signal, m * novelty.hop, novelty.window, sampleRate);
        const float was = novelty.energy[m - std::min<std::size_t>(m, 1)];
        const bool grows = novelty.energy[m] > was || (m + 1 < flux.size() && novelty.energy[m + 1] > was);
        if (attack.contrast < std::numbers::ln2 && !grows) continue;

        last = m;
        any = true;
        if (onsets.empty() || attack.sample > onsets.back()) onsets.push_back(attack.sample);
    }
    return onsets;
}

// Tira a média local (0,4 s para cada lado), corta o que ficou negativo e
// suaviza ~15 ms: sobra um pico arredondado por ataque, e uma parede de
// guitarra distorcida deixa de contar como ataque contínuo.
std::vector<double> pulseCurve(const std::vector<float>& flux, double framesPerSecond)
{
    const auto count = static_cast<std::ptrdiff_t>(flux.size());
    std::vector<double> cumulative(flux.size() + 1, 0.0);
    for (std::size_t i = 0; i < flux.size(); ++i) cumulative[i + 1] = cumulative[i] + static_cast<double>(flux[i]);

    const auto half = static_cast<std::ptrdiff_t>(0.4 * framesPerSecond);
    std::vector<double> sharp(flux.size());
    for (std::ptrdiff_t i = 0; i < count; ++i)
    {
        const std::ptrdiff_t a = std::max<std::ptrdiff_t>(i - half, 0), b = std::min(i + half + 1, count);
        const double mean = (cumulative[static_cast<std::size_t>(b)] - cumulative[static_cast<std::size_t>(a)]) / static_cast<double>(b - a);
        sharp[static_cast<std::size_t>(i)] = std::max(static_cast<double>(flux[static_cast<std::size_t>(i)]) - mean, 0.0);
    }

    const double sigma = 0.015 * framesPerSecond;
    const auto reach = static_cast<std::ptrdiff_t>(std::ceil(3.0 * sigma));
    std::vector<double> kernel;
    for (std::ptrdiff_t k = -reach; k <= reach; ++k)
        kernel.push_back(std::exp(-0.5 * static_cast<double>(k * k) / (sigma * sigma)));
    std::vector<double> smooth(flux.size(), 0.0);
    for (std::ptrdiff_t i = 0; i < count; ++i)
        for (std::ptrdiff_t k = -reach; k <= reach; ++k)
            if (i + k >= 0 && i + k < count)
                smooth[static_cast<std::size_t>(i)] += sharp[static_cast<std::size_t>(i + k)] * kernel[static_cast<std::size_t>(k + reach)];
    return smooth;
}

// Autocorrelação normalizada (1 no atraso zero) da curva sem a média.
std::vector<double> autocorrelation(std::span<const double> curve, std::size_t maxLag)
{
    double mean = 0.0;
    for (const double value : curve) mean += value;
    mean /= static_cast<double>(curve.size());
    std::vector<double> centred(curve.begin(), curve.end());
    for (double& value : centred) value -= mean;

    std::vector<double> result(std::min(maxLag + 1, curve.size()), 0.0);
    for (std::size_t lag = 0; lag < result.size(); ++lag)
    {
        double sum = 0.0;
        for (std::size_t i = lag; i < centred.size(); ++i) sum += centred[i] * centred[i - lag];
        result[lag] = sum / static_cast<double>(centred.size() - lag);
    }
    const double zero = result[0];
    for (double& value : result) value = zero > 0.0 ? value / zero : 0.0;
    return result;
}

double interpolate(const std::vector<double>& values, double position)
{
    const auto index = static_cast<std::size_t>(position);
    if (index + 1 >= values.size()) return 0.0;
    const double fraction = position - static_cast<double>(index);
    return values[index] * (1.0 - fraction) + values[index + 1] * fraction;
}

struct Period
{
    double frames = 0.0;
    double strength = 0.0;
};

// Múltiplos da batida que são comparados. Os maiores (4, 6 e 8) valem um ou
// dois compassos e desfazem o engano mais comum: três semicolcheias seguidas
// também se repetem bem, mas não fecham o compasso.
constexpr std::array<int, 6> kMultiples{1, 2, 3, 4, 6, 8};

// Passo da busca (0,2 %) e quanto o andamento pode variar de um trecho para
// outro sem deixar de contar como o mesmo (3 %).
constexpr double kBpmStep = 1.002;
constexpr std::ptrdiff_t kDriftSteps = 15;

// Andamento favorito no desempate entre metade e dobro. É um meio-termo: mais
// baixo, músicas de 140 a 150 BPM saem pela metade; mais alto, um blues lento
// ao vivo sai em dobro.
constexpr double kFavouriteBpm = 112.0;

// Cada trecho de 24 s dá uma nota a cada andamento, e as notas são somadas.
// Medir a faixa inteira de uma vez não serve para gravação ao vivo: 2 % de
// variação já desalinha dois compassos inteiros, e sobra só a colcheia.
Period findPeriod(const std::vector<double>& curve, double framesPerSecond)
{
    std::vector<double> tempos;
    for (double bpm = kMinBpm; bpm <= kMaxBpm; bpm *= kBpmStep) tempos.push_back(bpm);
    const auto count = static_cast<std::ptrdiff_t>(tempos.size());

    const std::size_t length = std::min(static_cast<std::size_t>(24.0 * framesPerSecond), curve.size());
    const std::size_t maxLag = std::min(static_cast<std::size_t>(kMultiples.back() * framesPerSecond * 60.0 / kMinBpm) + 2, length / 2);
    std::vector<double> exact(tempos.size(), 0.0), tolerant(tempos.size(), 0.0), strength(tempos.size());
    std::size_t sections = 0;
    for (std::size_t start = 0; start + length <= curve.size(); start += std::max<std::size_t>(length / 2, 1), ++sections)
    {
        const std::vector<double> correlation = autocorrelation(std::span(curve).subspan(start, length), maxLag);
        for (std::size_t i = 0; i < tempos.size(); ++i)
        {
            const double period = framesPerSecond * 60.0 / tempos[i];
            double sum = 0.0;
            int used = 0;
            for (const int k : kMultiples)
            {
                if (used > 0 && period * k + 1.0 >= static_cast<double>(correlation.size())) break;
                sum += interpolate(correlation, period * k);
                ++used;
            }
            strength[i] = std::max(sum / used, 0.0);
            exact[i] += strength[i];
        }
        for (std::ptrdiff_t i = 0; i < count; ++i)
            tolerant[static_cast<std::size_t>(i)] += *std::max_element(strength.begin() + std::max<std::ptrdiff_t>(i - kDriftSteps, 0),
                                                                       strength.begin() + std::min(i + kDriftSteps + 1, count));
    }

    // Primeiro a região (com tolerância), depois o melhor ponto dentro dela.
    std::ptrdiff_t region = 0;
    double bestScore = 0.0;
    for (std::ptrdiff_t i = 0; i < count; ++i)
    {
        const double octaves = std::log2(tempos[static_cast<std::size_t>(i)] / kFavouriteBpm);
        const double score = tolerant[static_cast<std::size_t>(i)] * std::exp(-0.5 * octaves * octaves / (0.9 * 0.9));
        if (score > bestScore)
        {
            bestScore = score;
            region = i;
        }
    }

    // A preferência por andamentos médios só serve para escolher entre metade
    // e dobro. Entre a batida e um grupo de três (4:3, 3:2) não há dúvida
    // musical: vale o que se repete melhor.
    const std::ptrdiff_t chosen = region;
    for (const double ratio : {3.0 / 4.0, 4.0 / 3.0, 2.0 / 3.0, 3.0 / 2.0})
    {
        const std::ptrdiff_t i = chosen + std::lround(std::log(ratio) / std::log(kBpmStep));
        if (i >= 0 && i < count && tolerant[static_cast<std::size_t>(i)] > 1.05 * tolerant[static_cast<std::size_t>(region)]) region = i;
    }
    if (bestScore <= 0.0) return {};
    const auto best = static_cast<std::size_t>(std::max_element(exact.begin() + std::max<std::ptrdiff_t>(region - kDriftSteps, 0),
                                                                exact.begin() + std::min(region + kDriftSteps + 1, count)) - exact.begin());
    return {framesPerSecond * 60.0 / tempos[best], tolerant[best] / static_cast<double>(sections)};
}

// Programação dinâmica: para cada quadro, a melhor sequência de batidas que
// termina nele. Vale a força do ataque menos uma multa por sair do período.
std::vector<std::size_t> trackBeats(const std::vector<double>& curve, double period)
{
    double energy = 0.0;
    for (const double value : curve) energy += value * value;
    const double scale = 1.0 / std::sqrt(energy / static_cast<double>(curve.size()));
    constexpr double kTightness = 100.0;

    const auto nearest = static_cast<std::size_t>(std::max(period / 2.0, 1.0)), farthest = static_cast<std::size_t>(period * 2.0);
    std::vector<double> penalty(farthest + 1, 0.0);
    for (std::size_t lag = nearest; lag <= farthest; ++lag)
    {
        const double deviation = std::log(static_cast<double>(lag) / period);
        penalty[lag] = -kTightness * deviation * deviation;
    }

    std::vector<double> score(curve.size());
    std::vector<std::size_t> previous(curve.size(), SIZE_MAX);
    for (std::size_t i = 0; i < curve.size(); ++i)
    {
        double best = 0.0;  // começar aqui, sem batida anterior
        for (std::size_t lag = nearest; lag <= std::min(farthest, i); ++lag)
            if (const double value = score[i - lag] + penalty[lag]; value > best)
            {
                best = value;
                previous[i] = i - lag;
            }
        score[i] = curve[i] * scale + best;
    }

    const std::size_t tail = curve.size() - std::min(curve.size(), farthest);
    std::size_t at = static_cast<std::size_t>(std::max_element(score.begin() + static_cast<std::ptrdiff_t>(tail), score.end()) - score.begin());
    std::vector<std::size_t> beats;
    for (; at != SIZE_MAX; at = previous[at]) beats.push_back(at);
    std::reverse(beats.begin(), beats.end());
    return beats;
}

struct Line
{
    double start = 0.0;
    double step = 0.0;
};

// Mínimos quadrados: tempo = start + step × número da batida.
Line fitLine(const std::vector<double>& numbers, const std::vector<double>& times)
{
    const auto count = static_cast<double>(numbers.size());
    double meanX = 0.0, meanY = 0.0;
    for (std::size_t i = 0; i < numbers.size(); ++i)
    {
        meanX += numbers[i] / count;
        meanY += times[i] / count;
    }
    double xy = 0.0, xx = 0.0;
    for (std::size_t i = 0; i < numbers.size(); ++i)
    {
        xy += (numbers[i] - meanX) * (times[i] - meanY);
        xx += (numbers[i] - meanX) * (numbers[i] - meanX);
    }
    const double step = xx > 0.0 ? xy / xx : 0.0;
    return {meanY - step * meanX, step};
}
}

std::vector<std::size_t> detectOnsets(const std::vector<float>& mono, double sampleRate, float sensitivity)
{
    if (!std::isfinite(sampleRate) || sampleRate < 8000.0) return {};
    sensitivity = std::isfinite(sensitivity) ? std::clamp(sensitivity, 0.0f, 1.0f) : 0.5f;
    return pickOnsets(mono, analyzeNovelty(mono, sampleRate), sampleRate, sensitivity);
}

TempoEstimate detectTempo(const std::vector<float>& mono, double sampleRate)
{
    TempoEstimate estimate;
    if (!std::isfinite(sampleRate) || sampleRate < 8000.0 || static_cast<double>(mono.size()) < kMinSeconds * sampleRate)
        return estimate;

    const Novelty novelty = analyzeNovelty(mono, sampleRate);
    const std::vector<std::size_t> onsets = pickOnsets(mono, novelty, sampleRate, 0.5f);
    if (onsets.size() < 4) return estimate;

    const double framesPerSecond = sampleRate / static_cast<double>(novelty.hop);
    const std::vector<double> curve = pulseCurve(novelty.flux, framesPerSecond);
    const Period period = findPeriod(curve, framesPerSecond);
    if (period.strength < kMinConfidence) return estimate;

    // Batida no quadro -> início do ataque mais próximo, se houver um a até
    // 40 ms. O quadro sozinho erra por até meia janela.
    const std::vector<std::size_t> frames = trackBeats(curve, period.frames);
    std::vector<double> numbers, times;
    const double beatSeconds = period.frames / framesPerSecond;
    double number = 0.0;
    for (std::size_t i = 0; i < frames.size(); ++i)
    {
        const double centre = static_cast<double>(frames[i] * novelty.hop + novelty.window / 2);
        if (i > 0) number += std::max(1.0, std::round(static_cast<double>(frames[i] - frames[i - 1]) / period.frames));
        double seconds = centre / sampleRate;
        auto next = std::lower_bound(onsets.begin(), onsets.end(), static_cast<std::size_t>(centre));
        double distance = 0.04;
        for (const auto candidate : {next, next == onsets.begin() ? next : next - 1})
        {
            if (candidate == onsets.end()) continue;
            const double at = static_cast<double>(*candidate) / sampleRate;
            if (std::abs(at - centre / sampleRate) < distance)
            {
                distance = std::abs(at - centre / sampleRate);
                seconds = at;
            }
        }
        if (distance < 0.04)
        {
            numbers.push_back(number);
            times.push_back(seconds);
        }
        estimate.beats.push_back(seconds);
    }
    if (numbers.size() < 4)
    {
        estimate.beats.clear();
        return estimate;
    }

    // Segunda reta sem as batidas que caíram longe da primeira (uma síncope,
    // um ataque vizinho), para elas não puxarem o BPM.
    Line line = fitLine(numbers, times);
    std::vector<double> keptNumbers, keptTimes;
    for (std::size_t i = 0; i < numbers.size(); ++i)
        if (std::abs(times[i] - line.start - line.step * numbers[i]) < 0.03)
        {
            keptNumbers.push_back(numbers[i]);
            keptTimes.push_back(times[i]);
        }
    const double onGrid = static_cast<double>(keptNumbers.size()) / static_cast<double>(numbers.size());
    if (keptNumbers.size() >= 4 && onGrid >= 0.5) line = fitLine(keptNumbers, keptTimes);
    if (line.step < beatSeconds * 0.8 || line.step > beatSeconds * 1.25) line = {estimate.beats.front(), beatSeconds};

    estimate.bpm = 60.0 / line.step;
    estimate.confidence = std::clamp(period.strength, 0.0, 1.0);
    estimate.steady = onGrid >= 0.8;

    // A grade começa no primeiro som: antes dele não há batida para marcar.
    // Sem andamento fixo a reta passa longe das batidas do começo, então vale
    // a primeira batida achada.
    const double earliest = static_cast<double>(onsets.front()) / sampleRate - 0.05;
    if (estimate.steady)
        estimate.firstBeatSeconds = std::max(line.start + std::ceil((earliest - line.start) / line.step) * line.step, 0.0);
    else if (const auto first = std::lower_bound(estimate.beats.begin(), estimate.beats.end(), earliest); first != estimate.beats.end())
        estimate.firstBeatSeconds = *first;
    return estimate;
}
