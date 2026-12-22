#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "ModuleChain.h"
#include "NamDiagnostics.h"
#include "NamFile.h"
#include "NamModel.h"
#include "get_dsp.h"
#include "GearLibrary.h"
#include "Preset.h"
#include "PresetManager.h"
#include "Serialization.h"
#include "WavFile.h"
#include "offline.h"
#include "test_helpers.h"

namespace
{
namespace fs = std::filesystem;
using json = nlohmann::json;
constexpr double kPi = 3.14159265358979323846;

std::string example(const std::string& name)
{
    return std::string(IBIFX_NAM_EXAMPLES) + "/" + name;
}

std::string readText(const std::string& path)
{
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

std::vector<float> guitarLike(double rate, std::size_t length)
{
    std::vector<float> signal(length);
    for (std::size_t i = 0; i < length; ++i)
    {
        const double t = static_cast<double>(i) / rate;
        const double envelope = std::exp(-std::fmod(t, 0.2) * 8.0);
        signal[i] = static_cast<float>(0.3 * envelope * (std::sin(2 * kPi * 196.0 * t) + 0.4 * std::sin(2 * kPi * 587.0 * t)));
    }
    return signal;
}

// Uso do core como o plugin oficial: get_dsp, Reset na taxa e process em
// blocos. Com chunks, usa exatamente essa partição; o próprio core arredonda
// diferente conforme o tamanho do bloco (até 5e-6 no slimmable_wavenet).
std::vector<float> officialCore(const std::string& path, double rate, int block, std::vector<float> input,
                                const std::vector<int>* chunks = nullptr)
{
    auto dsp = nam::get_dsp(fs::path(path));
    dsp->Reset(rate, block);
    std::vector<float> output(input.size());
    std::size_t offset = 0;
    for (std::size_t chunk = 0; offset < input.size(); ++chunk)
    {
        const int wanted = chunks != nullptr ? (*chunks)[chunk] : block;
        const int frames = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(wanted), input.size() - offset));
        float* in[] = {input.data() + offset};
        float* out[] = {output.data() + offset};
        dsp->process(in, out, frames);
        offset += static_cast<std::size_t>(frames);
    }
    return output;
}

// O adaptador do IbiFX com blocos de tamanho variável, como a cadeia entrega.
// chunks recebe os blocos que o core recebe: o adaptador divide cada pedaço
// em blocos do tamanho preparado.
std::vector<float> ibifx(NamModel& model, double rate, int block, const std::vector<float>& input, unsigned seed,
                         std::vector<int>* chunks = nullptr)
{
    model.prepare(rate, block);
    std::mt19937 random(seed);
    std::uniform_int_distribution<int> size(1, 3 * block);
    std::vector<float> output;
    std::size_t offset = 0;
    while (offset < input.size())
    {
        const std::size_t frames = std::min<std::size_t>(static_cast<std::size_t>(size(random)), input.size() - offset);
        std::vector<float> piece(input.begin() + static_cast<std::ptrdiff_t>(offset),
                                 input.begin() + static_cast<std::ptrdiff_t>(offset + frames));
        model.process(piece);
        output.insert(output.end(), piece.begin(), piece.end());
        offset += frames;
        for (std::size_t left = frames; chunks != nullptr && left > 0;)
        {
            const std::size_t chunk = std::min<std::size_t>(left, static_cast<std::size_t>(block));
            chunks->push_back(static_cast<int>(chunk));
            left -= chunk;
        }
    }
    return output;
}

void testExampleModelsMatchOfficialCore()
{
    for (const auto& entry : fs::directory_iterator(IBIFX_NAM_EXAMPLES))
    {
        if (entry.path().extension() != ".nam")
            continue;
        const std::string name = entry.path().filename().string();
        const json model = namfile::read(entry.path());
        const namfile::Summary summary = namfile::validate(model);
        check(namfile::expectedWeights(model) == summary.weights,
              name + ": a contagem de pesos do IbiFX bate com o arquivo");

        NamModel adapter;
        try
        {
            adapter.loadModel(entry.path().string());
        }
        catch (const std::exception& error)
        {
            // Modelos de exemplo com mais de um canal ficam de fora do IbiFX.
            check(std::string(error.what()).find("mono") != std::string::npos,
                  name + ": só é recusado por não ser mono (" + error.what() + ")");
            continue;
        }
        const double rate = summary.sampleRate > 0.0 ? summary.sampleRate : 48000.0;
        const std::vector<float> input = guitarLike(rate, 12000);
        std::vector<int> chunks;
        const std::vector<float> actual = ibifx(adapter, rate, 64, input, 11, &chunks);
        const std::vector<float> expected = officialCore(entry.path().string(), rate, 64, input, &chunks);
        // O adaptador só limita a saída bruta a ±16 (+24 dBFS); o core não
        // realimenta a saída, então o resto fica idêntico. O exemplo
        // slimmable_wavenet, de pesos sintéticos, passa desse limite.
        float worst = 0.0f;
        std::uint64_t beyond = 0;
        for (std::size_t i = 0; i < expected.size(); ++i)
        {
            beyond += std::abs(expected[i]) > 16.0f ? 1u : 0u;
            worst = std::max(worst, std::abs(std::clamp(expected[i], -16.0f, 16.0f) - actual[i]));
        }
        check(worst < 1e-7f, name + ": a saída é igual à do core oficial nos mesmos blocos");
        check(adapter.correctedSamples() == beyond, name + ": só as amostras acima de +24 dBFS são corrigidas");
        check(!adapter.resampled() && adapter.latencySamples() == 0, name + ": na taxa do modelo não há conversão");
    }
}

// Amplitude do harmônico h de um tom de f Hz, sobre um número inteiro de ciclos.
double harmonicDb(const std::vector<float>& signal, std::size_t start, std::size_t length, double frequency, double rate)
{
    double re = 0.0;
    double im = 0.0;
    for (std::size_t i = 0; i < length; ++i)
    {
        const double phase = 2.0 * kPi * frequency * static_cast<double>(i) / rate;
        re += signal[start + i] * std::cos(phase);
        im += signal[start + i] * std::sin(phase);
    }
    const double amplitude = 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(length);
    return 20.0 * std::log10(amplitude + 1e-12);
}

void testResampledMatchesOfficialCore()
{
    // O mesmo tom de 1 kHz, a -12 dBFS: o core oficial a 48 kHz, na taxa do
    // modelo, e o IbiFX num motor a 44,1 kHz, com conversão. A distorção do
    // amp aparece nos harmônicos; fundamental e harmônicos devem coincidir.
    for (const std::string name : {"A2.nam", "lstm.nam", "wavenet.nam"})
    {
        const std::vector<float> at48 = officialCore(example(name), 48000.0, 128,
                                                     [] {
                                                         std::vector<float> tone(48000);
                                                         for (std::size_t i = 0; i < tone.size(); ++i)
                                                             tone[i] = static_cast<float>(0.25 * std::sin(2 * kPi * 1000.0 * i / 48000.0));
                                                         return tone;
                                                     }());
        std::vector<float> tone44(44100);
        for (std::size_t i = 0; i < tone44.size(); ++i)
            tone44[i] = static_cast<float>(0.25 * std::sin(2 * kPi * 1000.0 * i / 44100.0));
        NamModel model;
        model.loadModel(example(name));
        const std::vector<float> at44 = ibifx(model, 44100.0, 128, tone44, 5);
        check(model.resampled(), name + ": a 44,1 kHz o modelo é convertido");

        bool close = true;
        for (int harmonic = 1; harmonic <= 5; ++harmonic)
        {
            // 500 ciclos de 1 kHz no fim de cada sinal.
            const double reference = harmonicDb(at48, 24000, 24000, 1000.0 * harmonic, 48000.0);
            const double converted = harmonicDb(at44, 22050, 22050, 1000.0 * harmonic, 44100.0);
            const double tolerance = harmonic == 1 ? 0.1 : 0.5;
            if (reference > -70.0 && std::abs(reference - converted) > tolerance)
            {
                std::cout << "  " << name << " harmônico " << harmonic << ": core " << reference
                          << " dB, IbiFX " << converted << " dB\n";
                close = false;
            }
        }
        check(close, name + ": fundamental e harmônicos a 44,1 kHz batem com o core oficial a 48 kHz");
        check(model.correctedSamples() == 0, name + ": nenhuma amostra precisou de correção");
    }
}

void testInvalidModels()
{
    const json lstm = json::parse(readText(example("lstm.nam")));
    const json wavenet = json::parse(readText(example("wavenet.nam")));
    const json container = json::parse(readText(example("slimmable_container.nam")));
    const json condition = json::parse(readText(example("wavenet_condition_dsp.nam")));
    const json slimmable = json::parse(readText(example("slimmable_wavenet.nam")));

    std::vector<std::pair<std::string, std::string>> cases = {
        {"arquivo vazio", ""},
        {"texto qualquer", "hello"},
        {"lista na raiz", "[1, 2]"},
    };
    const auto add = [&cases](const std::string& label, const json& model) { cases.emplace_back(label, model.dump()); };
    const auto edited = [](json model, const auto& change) {
        change(model);
        return model;
    };
    add("sem pesos", edited(lstm, [](json& m) { m.erase("weights"); }));
    add("versão futura", edited(lstm, [](json& m) { m["version"] = "9.0.0"; }));
    add("versão numérica", edited(lstm, [](json& m) { m["version"] = 7; }));
    add("arquitetura desconhecida", edited(lstm, [](json& m) { m["architecture"] = "Transformer"; }));
    add("LSTM com pesos a menos", edited(lstm, [](json& m) { m["weights"].erase(m["weights"].end() - 5, m["weights"].end()); }));
    add("LSTM com pesos a mais", edited(lstm, [](json& m) { m["weights"].push_back(0.1); }));
    add("pesos em texto", edited(lstm, [](json& m) { m["weights"][0] = "a"; }));
    add("config vazia", edited(lstm, [](json& m) { m["config"] = json::object(); }));
    add("config numérica", edited(lstm, [](json& m) { m["config"] = 3; }));
    add("taxa zero", edited(lstm, [](json& m) { m["sample_rate"] = 0; }));
    add("taxa negativa", edited(lstm, [](json& m) { m["sample_rate"] = -5; }));
    add("taxa absurda", edited(lstm, [](json& m) { m["sample_rate"] = 1e12; }));
    add("taxa em texto", edited(lstm, [](json& m) { m["sample_rate"] = "x"; }));
    add("loudness em texto", edited(lstm, [](json& m) { m["metadata"]["loudness"] = "alto"; }));
    add("LSTM gigante", edited(lstm, [](json& m) { m["config"]["hidden_size"] = 1000000; }));
    add("WaveNet com pesos a menos", edited(wavenet, [](json& m) { m["weights"].erase(m["weights"].end() - 3, m["weights"].end()); }));
    add("WaveNet com pesos a mais", edited(wavenet, [](json& m) { m["weights"].push_back(0.5); }));
    add("WaveNet sem camadas", edited(wavenet, [](json& m) { m["config"].erase("layers"); }));
    add("WaveNet com dilatação enorme", edited(wavenet, [](json& m) { m["config"]["layers"][0]["dilations"][0] = 100000000; }));
    add("condição com pesos a menos", edited(condition, [](json& m) { m["config"]["condition_dsp"]["weights"].erase(m["config"]["condition_dsp"]["weights"].begin()); }));
    add("slimmable com pesos a menos", edited(slimmable, [](json& m) { m["weights"].erase(m["weights"].begin()); }));
    add("submodelo sem versão", edited(container, [](json& m) { m["config"]["submodels"][0]["model"].erase("version"); }));
    add("submodelo sem pesos", edited(container, [](json& m) { m["config"]["submodels"][0]["model"].erase("weights"); }));
    add("submodelo com pesos a menos", edited(container, [](json& m) { m["config"]["submodels"][1]["model"]["weights"].erase(m["config"]["submodels"][1]["model"]["weights"].begin()); }));
    add("submodelos com taxas diferentes", edited(container, [](json& m) { m["config"]["submodels"][0]["model"]["sample_rate"] = 44100; }));
    add("contêiner vazio", edited(container, [](json& m) { m["config"]["submodels"] = json::array(); }));
    add("Linear estéreo", json{{"version", "0.5.4"}, {"architecture", "Linear"}, {"sample_rate", 48000},
                                {"config", {{"receptive_field", 4}, {"bias", false}, {"in_channels", 1}, {"out_channels", 2}}},
                                {"weights", std::vector<float>(8, 0.1f)}});

    NamModel model;
    model.loadModel(IBIFX_NAM_TEST_MODEL);
    model.prepare(48000.0, 64);
    for (const auto& [label, text] : cases)
    {
        bool rejected = false;
        try
        {
            model.loadModelText(text, label + ".nam");
        }
        catch (const std::runtime_error& error)
        {
            rejected = std::string(error.what()).size() > 10;
        }
        check(rejected, "modelo inválido recusado com mensagem: " + label);
    }
    check(model.modelPath() == IBIFX_NAM_TEST_MODEL, "uma recusa mantém o modelo anterior");
    std::vector<float> still(64, 0.1f);
    model.process(still);
    check(std::any_of(still.begin(), still.end(), [](float x) { return std::abs(x - 0.1f) > 1e-4f; }),
          "o modelo anterior continua processando depois das recusas");

    const auto accepted = [&model](const std::string& label, const json& candidate) {
        try
        {
            model.loadModelText(candidate.dump(), label + ".nam");
            return true;
        }
        catch (const std::exception& error)
        {
            std::cout << "  " << label << ": " << error.what() << "\n";
            return false;
        }
    };
    check(accepted("taxa ausente", edited(lstm, [](json& m) { m.erase("sample_rate"); })),
          "um modelo sem taxa é aceito e roda na taxa do motor");
    check(model.summary().sampleRate == 0.0 && !model.resampled(), "sem taxa, não há conversão");
    check(accepted("contêiner dentro de contêiner",
                   edited(container, [&container](json& m) { m["config"]["submodels"][0]["model"] = container; })),
          "um contêiner aninhado válido é aceito");
}

void testRunawayOutput()
{
    json lstm = json::parse(readText(IBIFX_NAM_TEST_MODEL));
    for (auto& weight : lstm["weights"])
        weight = 1e30;
    NamModel model;
    model.loadModelText(lstm.dump(), "explosivo.nam");
    model.prepare(48000.0, 64);
    std::vector<float> buffer(256, 0.1f);
    model.process(buffer);
    check(model.correctedSamples() > 0, "saída absurda do modelo é contada");
    check(std::all_of(buffer.begin(), buffer.end(), [](float x) { return std::isfinite(x) && std::abs(x) <= 16.0f; }),
          "saída absurda é limitada a +24 dBFS antes de seguir na cadeia");
    model.prepare(48000.0, 64);
    check(model.correctedSamples() == 0, "o contador recomeça no prepare");
}

void testDiagnostics()
{
    const namdiag::Report report = namdiag::analyzeFile(example("A2.nam"), 44100.0, 128, 0.1);
    check(report.summary.architecture == "SlimmableContainer" && report.summary.core == "WaveNet",
          "diagnóstico lê o contêiner e a arquitetura que processa");
    check(report.summary.sizes == std::vector<std::size_t>{1871, 12146}, "diagnóstico lista os tamanhos do contêiner");
    check(report.resampled && report.latencySamples > 0 && report.processingRate == 48000.0,
          "diagnóstico mostra a conversão de 44,1 para 48 kHz");
    check(report.load > 0.0 && report.worstBlock >= report.load, "diagnóstico mede o custo");
    check(report.summary.loudness.has_value() && report.summary.inputLevel.has_value(),
          "diagnóstico traz loudness e nível de entrada do arquivo");
    const json parsed = json::parse(namdiag::toJson(report));
    check(parsed.at("latency").get<std::size_t>() == report.latencySamples && parsed.at("notes").size() == report.notes.size(),
          "o relatório em JSON tem os mesmos números");
    const auto lines = namdiag::describe(report);
    check(std::any_of(lines.begin(), lines.end(), [](const std::string& line) { return line.find("converte de 44,1 kHz") != std::string::npos; }),
          "o texto explica a conversão em português");

    bool rejected = false;
    try
    {
        namdiag::analyzeText("{}", "vazio.nam", 48000.0, 128, 0.05);
    }
    catch (const std::runtime_error&)
    {
        rejected = true;
    }
    check(rejected, "diagnóstico de arquivo inválido falha com erro");
}
}

int main()
{
    const std::string path = IBIFX_NAM_TEST_MODEL;
    NamModel empty;
    std::vector<float> dry(80, 0.1f);
    empty.prepare(48000.0, 32);
    empty.process(dry);
    check(std::all_of(dry.begin(), dry.end(), [](float x) { return x == 0.1f; }),
          "NAM sem arquivo passa o sinal direto");

    auto model = std::make_unique<NamModel>();
    model->loadModel(path);
    model->findParameter("input")->setValue(3.0f);
    model->findParameter("output")->setValue(-2.0f);
    model->prepare(48000.0, 32);
    std::vector<float> processed(80, 0.1f);
    model->process(processed);
    check(std::all_of(processed.begin(), processed.end(), [](float x) { return std::isfinite(x); }),
          "NAM produz amostras finitas em bloco maior que o preparado");
    check(std::any_of(processed.begin(), processed.end(), [](float x) { return std::abs(x - 0.1f) > 1e-4f; }),
          "NAM processa o sinal carregado");

    ModuleChain chain;
    chain.add(std::move(model));
    const Preset captured = preset::capture("NAM", chain);
    check(captured.modules[0].modelPath == path, "preset captura caminho do modelo");
    const Preset restored = preset::deserialize(preset::serialize(captured));
    check(restored.modules[0].modelPath == path, "texto preserva caminho do modelo");

    ModuleChain rebuilt;
    preset::apply(restored, rebuilt);
    rebuilt.prepare(48000.0, 32);
    std::vector<float> replay(80, 0.1f);
    rebuilt.process(replay);
    bool same = true;
    for (std::size_t i = 0; i < replay.size(); ++i)
        same = same && std::abs(replay[i] - processed[i]) < 1e-4f;
    check(same, "preset restaurado produz o mesmo audio");

    WavFile stereo;
    stereo.sampleRate = 48000.0;
    stereo.channels = {std::vector<float>(80, 0.1f), std::vector<float>(80, 0.1f)};
    const WavFile rendered = offline::processFile(stereo, rebuilt, 32);
    check(rendered.channels[0] == rendered.channels[1],
          "render offline reinicia o NAM entre canais iguais");

    rebuilt.prepare(44100.0, 32);
    const auto& converted = dynamic_cast<const NamModel&>(rebuilt.moduleAt(0));
    check(converted.resampled() && converted.processingRate() == 48000.0,
          "modelo de 48 kHz roda na taxa dele num motor a 44,1 kHz");
    check(converted.latencySamples() > 0 && rebuilt.latencySamples() == converted.latencySamples(),
          "a conversão declara o atraso, e a cadeia soma esse atraso");
    std::vector<float> at44(300, 0.1f);
    rebuilt.process(at44);
    check(std::all_of(at44.begin(), at44.end(), [](float x) { return std::isfinite(x); }),
          "modelo convertido produz amostras finitas");
    rebuilt.prepare(48000.0, 32);
    check(!converted.resampled() && converted.latencySamples() == 0, "na taxa do modelo não há conversão");

    bool rejectedMissing = false;
    try
    {
        empty.loadModel("/arquivo/que/nao/existe.nam");
    }
    catch (const std::runtime_error&)
    {
        rejectedMissing = true;
    }
    check(rejectedMissing, "arquivo NAM ausente e rejeitado");

    namespace fs = std::filesystem;
    const fs::path tempRoot = fs::temp_directory_path()
        / ("ibifx_nam_catalog_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tempRoot / "models");
    fs::create_directories(tempRoot / "presets");
    const fs::path localModel = (tempRoot / "models/Example Head.nam").lexically_normal();
    fs::copy_file(path, localModel);

    GearLibrary library;
    check(library.scanNamModels((tempRoot / "models").string()) == 1,
          "catalogo encontra o modelo NAM local");
    check(library.scanNamModels((tempRoot / "models").string()) == 1,
          "releitura nao duplica o modelo NAM");
    const GearModel* gear = library.find("amp.nam-file.example-head");
    check(gear != nullptr && fs::path(gear->modules[0].modelPath).lexically_normal() == localModel,
          "modelo local aparece como ampli Neural");

    Preset portable;
    portable.name = "NAM relativo";
    Preset::ModuleState state;
    state.type = "NamModel";
    state.modelPath = "models/Example Head.nam";
    portable.modules.push_back(state);
    const fs::path presetPath = tempRoot / "presets/nam.ibifxpreset";
    preset::save(portable, presetPath.string());
    const Preset reloaded = preset::load(presetPath.string());
    check(fs::path(reloaded.modules[0].modelPath).lexically_normal() == localModel,
          "preset resolve modelo relativo a partir da pasta do projeto");
    fs::remove_all(tempRoot);

    testExampleModelsMatchOfficialCore();
    testResampledMatchesOfficialCore();
    testInvalidModels();
    testRunawayOutput();
    testDiagnostics();

    std::cout << "\n=== testes do NAM ===\n";
    return failures == 0 ? 0 : 1;
}
