// Mede cada modo de oversampling (1×, 2×, 4× e 8×) nos equipamentos do
// catálogo que têm curva sobreamostrada.
//
// Para cada equipamento, o modo vale para todos os módulos dele, como na
// interface. Os controles ficam nos valores da receita. A taxa padrão é
// 48 kHz, com blocos de 128.
//
// - Aliasing: um seno de 1319 Hz (mi agudo na 24ª casa) e outro de 3500 Hz,
//   a −6 dBFS. A análise usa 65.536 amostras depois de 1 s de acomodação.
//   As frequências caem em bins exatos, e o bin da fundamental é ímpar.
//   Assim, nenhum harmônico espelhado coincide com um harmônico
//   verdadeiro. A energia fora dos harmônicos, entre 20 Hz e 20 kHz, é
//   dada em dB relativos à energia total da faixa. A maior componente
//   espelhada é dada em dB relativos à fundamental.
// - Resposta: sete senos simultâneos a −60 dBFS, de 200 Hz a 20 kHz. O
//   ganho de cada modo é comparado ao do 8×.
// - Atraso: a diferença de fase em 200 Hz para o modo 1×, convertida em
//   amostras. É comparada com a latência que o módulo declara.
// - Custo: o menor tempo médio por bloco em cinco passagens de 2 s de uma
//   nota sintética, em µs e em fração do prazo do bloco.
//
// Uso: ibifx_oversampling_audit [taxa] [arquivo.csv]

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "GearLibrary.h"
#include "ModuleChain.h"
#include "Preset.h"

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kFft = 65536;
constexpr std::size_t kBlock = 128;
constexpr int kModes[] = {1, 2, 4, 8};

using Complex = std::complex<double>;

void fft(std::vector<Complex>& data)
{
    const std::size_t n = data.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(data[i], data[j]);
    }
    for (std::size_t length = 2; length <= n; length <<= 1)
    {
        const Complex step = std::polar(1.0, -2.0 * kPi / static_cast<double>(length));
        for (std::size_t start = 0; start < n; start += length)
        {
            Complex w = 1.0;
            for (std::size_t k = 0; k < length / 2; ++k, w *= step)
            {
                const Complex a = data[start + k];
                const Complex b = data[start + k + length / 2] * w;
                data[start + k] = a + b;
                data[start + k + length / 2] = a - b;
            }
        }
    }
}

// Espectro com janela de Hann do trecho final de kFft amostras.
std::vector<Complex> spectrum(const std::vector<float>& signal)
{
    std::vector<Complex> data(kFft);
    const std::size_t start = signal.size() - kFft;
    for (std::size_t n = 0; n < kFft; ++n)
    {
        const double window = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(n) / kFft);
        data[n] = window * signal[start + n];
    }
    fft(data);
    return data;
}

struct Bench
{
    ModuleChain chain;
    std::size_t latency = 0;
};

// Monta o equipamento com o modo em todos os módulos que sobreamostram.
// Devolve false se nenhum módulo do equipamento sobreamostra.
bool build(const GearModel& model, int mode, double rate, Bench& rig)
{
    Preset preset;
    preset.name = model.id;
    preset.modules = model.modules;
    for (Preset::ModuleState& state : preset.modules)
    {
        state.irPath.clear();
        state.modelPath.clear();
    }

    ModuleChain probe;
    preset::apply(preset, probe);
    bool any = false;
    for (std::size_t i = 0; i < probe.size(); ++i)
        if (probe.moduleAt(i).oversampling() != 0)
        {
            preset.modules[i].oversampling = mode;
            any = true;
        }
    if (!any) return false;

    preset::apply(preset, rig.chain);
    rig.chain.prepare(rate, static_cast<int>(kBlock));
    rig.latency = rig.chain.latencySamples();
    return true;
}

std::vector<float> render(ModuleChain& chain, const std::vector<float>& input)
{
    std::vector<float> output(input.size());
    std::vector<float> block;
    block.reserve(kBlock);
    for (std::size_t start = 0; start < input.size(); start += kBlock)
    {
        const std::size_t count = std::min(kBlock, input.size() - start);
        block.assign(input.begin() + static_cast<std::ptrdiff_t>(start),
                     input.begin() + static_cast<std::ptrdiff_t>(start + count));
        chain.process(block);
        std::copy(block.begin(), block.end(), output.begin() + static_cast<std::ptrdiff_t>(start));
    }
    return output;
}

std::vector<float> tones(const std::vector<std::size_t>& bins, double amplitude, std::size_t length)
{
    std::vector<float> signal(length);
    for (std::size_t n = 0; n < length; ++n)
    {
        double sum = 0.0;
        for (std::size_t bin : bins)
            sum += std::sin(2.0 * kPi * static_cast<double>(bin) * static_cast<double>(n) / kFft);
        signal[n] = static_cast<float>(amplitude * sum);
    }
    return signal;
}

struct Aliasing
{
    double totalDb = 0.0;
    double worstDb = 0.0;
};

Aliasing aliasing(const std::vector<float>& output, std::size_t bin0, double rate)
{
    const std::vector<Complex> x = spectrum(output);
    const auto low = static_cast<std::size_t>(std::ceil(20.0 * kFft / rate));
    const auto high = static_cast<std::size_t>(std::floor(20000.0 * kFft / rate));

    const auto harmonic = [&](std::size_t bin) {
        const std::size_t nearest = (bin + bin0 / 2) / bin0 * bin0;
        const std::size_t distance = bin > nearest ? bin - nearest : nearest - bin;
        return distance <= 2;
    };

    double total = 0.0, folded = 0.0, worst = 0.0;
    const double fundamental = std::norm(x[bin0]);
    for (std::size_t bin = low; bin <= high; ++bin)
    {
        const double power = std::norm(x[bin]);
        total += power;
        if (!harmonic(bin))
        {
            folded += power;
            worst = std::max(worst, power);
        }
    }
    const auto db = [](double ratio) { return 10.0 * std::log10(std::max(ratio, 1e-30)); };
    // Tons em bins exatos: os picos das duas componentes se comparam direto.
    return {db(folded / total), db(worst / fundamental)};
}

double us(std::chrono::steady_clock::duration duration)
{
    return std::chrono::duration<double, std::micro>(duration).count();
}

// Nota sintética: lá de 220 Hz com harmônicos e decaimento, a −10 dBFS.
std::vector<float> pluck(double rate)
{
    std::vector<float> signal(static_cast<std::size_t>(2.0 * rate));
    for (std::size_t n = 0; n < signal.size(); ++n)
    {
        const double t = static_cast<double>(n) / rate;
        const double note = std::fmod(t, 0.5);
        double sum = 0.0;
        for (int h = 1; h <= 8; ++h)
            sum += std::sin(2.0 * kPi * 220.0 * h * t) / h;
        signal[n] = static_cast<float>(0.32 * std::exp(-4.0 * note) * sum / 2.7);
    }
    return signal;
}

double cost(ModuleChain& chain, const std::vector<float>& input)
{
    double best = 1e30;
    std::vector<float> block(kBlock);
    for (int pass = 0; pass < 5; ++pass)
    {
        chain.reset();
        std::size_t blocks = 0;
        const auto start = std::chrono::steady_clock::now();
        for (std::size_t at = 0; at + kBlock <= input.size(); at += kBlock, ++blocks)
        {
            std::copy(input.begin() + static_cast<std::ptrdiff_t>(at),
                      input.begin() + static_cast<std::ptrdiff_t>(at + kBlock), block.begin());
            chain.process(block);
        }
        best = std::min(best, us(std::chrono::steady_clock::now() - start) / static_cast<double>(blocks));
    }
    return best;
}

struct Row
{
    std::string id, name, category;
    int mode = 0;
    std::size_t declared = 0;
    double measured = 0.0;
    Aliasing low, high;
    double responseDeviation = 0.0, response20k = 0.0, response10k = 0.0;
    double micros = 0.0;
    std::vector<Complex> response;
};
}

int main(int argc, char** argv)
{
    const double rate = argc > 1 ? std::stod(argv[1]) : 48000.0;
    const std::string csvPath = argc > 2 ? argv[2] : "";
    const auto binOf = [&](double hz, bool odd) {
        auto bin = static_cast<std::size_t>(std::lround(hz * kFft / rate));
        if (odd && bin % 2 == 0) ++bin;
        return bin;
    };

    const std::size_t settle = static_cast<std::size_t>(rate);
    const std::size_t length = settle + kFft;
    const std::size_t lowBin = binOf(1319.0, true), highBin = binOf(3500.0, true);
    const std::vector<double> responseHz = {200, 1000, 5000, 10000, 15000, 18000, 20000};
    std::vector<std::size_t> responseBins;
    for (double hz : responseHz) responseBins.push_back(binOf(hz, false));

    const std::vector<float> lowTone = tones({lowBin}, 0.5, length);
    const std::vector<float> highTone = tones({highBin}, 0.5, length);
    const std::vector<float> probe = tones(responseBins, 0.001, length);
    const std::vector<float> note = pluck(rate);
    const double deadline = 1e6 * static_cast<double>(kBlock) / rate;

    GearLibrary library;
    std::vector<Row> rows;
    for (const GearModel& model : library.models())
    {
        std::vector<Row> modelRows;
        for (int mode : kModes)
        {
            Bench rig;
            if (!build(model, mode, rate, rig)) break;

            Row row;
            row.id = model.id;
            row.name = model.name;
            row.category = gearCategoryName(model.category);
            row.mode = mode;
            row.declared = rig.latency;

            rig.chain.reset();
            row.low = aliasing(render(rig.chain, lowTone), lowBin, rate);
            rig.chain.reset();
            row.high = aliasing(render(rig.chain, highTone), highBin, rate);
            rig.chain.reset();
            const std::vector<Complex> x = spectrum(render(rig.chain, probe));
            for (std::size_t bin : responseBins) row.response.push_back(x[bin]);
            row.micros = cost(rig.chain, note);
            modelRows.push_back(std::move(row));
        }
        if (modelRows.empty()) continue;

        const Row& reference = modelRows.back();  // 8×
        const Row& direct = modelRows.front();    // 1×
        for (Row& row : modelRows)
        {
            double deviation = 0.0;
            for (std::size_t i = 0; i < responseHz.size(); ++i)
            {
                const double db = 20.0 * std::log10(std::abs(row.response[i]) / std::abs(reference.response[i]));
                if (responseHz[i] <= 15000.0) deviation = std::max(deviation, std::fabs(db));
                if (responseHz[i] == 10000.0) row.response10k = db;
                if (responseHz[i] == 20000.0) row.response20k = db;
            }
            row.responseDeviation = deviation;
            const double phase = std::arg(row.response[0] / direct.response[0]);
            row.measured = -phase / (2.0 * kPi * static_cast<double>(responseBins[0]) / kFft);
            rows.push_back(row);
        }
        std::cerr << model.name << " medido\n";
    }

    std::ostringstream csv;
    csv << "rate,id,name,category,mode,latency_declared,latency_measured,alias_1319_db,worst_1319_db,"
           "alias_3500_db,worst_3500_db,response_max_dev_db,response_10k_db,response_20k_db,us_per_block,load_pct\n";
    char line[512];
    for (const Row& row : rows)
    {
        std::snprintf(line, sizeof(line), "%.0f,%s,\"%s\",%s,%d,%zu,%.2f,%.1f,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.2f,%.3f\n",
                      rate, row.id.c_str(), row.name.c_str(), row.category.c_str(), row.mode, row.declared,
                      row.measured, row.low.totalDb, row.low.worstDb, row.high.totalDb, row.high.worstDb,
                      row.responseDeviation, row.response10k, row.response20k, row.micros,
                      100.0 * row.micros / deadline);
        csv << line;
    }
    if (csvPath.empty()) std::cout << csv.str();
    else std::ofstream(csvPath) << csv.str();
    return 0;
}
