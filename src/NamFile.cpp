#include "NamFile.h"

#include <fstream>
#include <iterator>
#include <sstream>
#include <utility>

#include "container.h"
#include "convnet.h"
#include "get_dsp.h"
#include "linear.h"
#include "lstm.h"
#include "sequential.h"
#include "wavenet/model.h"

namespace namfile
{
namespace
{
using json = nlohmann::json;
using Count = unsigned long long;

// Limites de sanidade. Os modelos reais ficam muito abaixo: o WaveNet padrão
// tem 13.802 pesos e campo receptivo de 8.192 amostras.
constexpr Count kMaxWeights = 50'000'000;
constexpr Count kMaxReceptiveField = 1u << 20;
constexpr long long kMaxDimension = 1 << 16;
constexpr int kMaxDepth = 4;
constexpr double kMinRate = 8000.0;
constexpr double kMaxRate = 384000.0;

// Cada arquitetura se registra por um inicializador estático no core. Numa
// biblioteca estática o linker só inclui o objeto se houver referência
// explícita, e estas referências garantem que todas estejam disponíveis.
void registerArchitectures()
{
    auto& registry = nam::ConfigParserRegistry::instance();
    const auto add = [&registry](const char* name, nam::ConfigParserFunction parser) {
        if (!registry.has(name))
            registry.registerParser(name, std::move(parser));
    };
    add("LSTM", nam::lstm::create_config);
    add("WaveNet", nam::wavenet::create_config);
    add("ConvNet", nam::convnet::create_config);
    add("Linear", nam::linear::create_config);
    add("Sequential", nam::sequential::create_config);
    add("SlimmableContainer", nam::container::create_config);
}

[[noreturn]] void fail(const std::string& where, const std::string& message)
{
    throw Error(where + message);
}

Count limited(Count value, const std::string& where)
{
    if (value > kMaxWeights)
        fail(where, "o modelo pede pesos demais");
    return value;
}

long long dimension(long long value, const std::string& where, const char* what)
{
    if (value <= 0 || value > kMaxDimension)
        fail(where, std::string("dimensão inválida em ") + what + ": " + std::to_string(value));
    return value;
}

// Pesos de uma convolução 1×1 ou de núcleo k, com grupos, como o core lê.
Count convolution(long long in, long long out, long long kernel, bool bias, long long groups, const std::string& where)
{
    dimension(in, where, "entradas da convolução");
    dimension(out, where, "saídas da convolução");
    dimension(kernel, where, "núcleo da convolução");
    dimension(groups, where, "grupos da convolução");
    if (in % groups != 0 || out % groups != 0)
        fail(where, "canais da convolução não se dividem pelos grupos");
    return static_cast<Count>(out) * static_cast<Count>(in / groups) * static_cast<Count>(kernel)
           + (bias ? static_cast<Count>(out) : 0u);
}

Count film(const nam::wavenet::_FiLMParams& params, long long condition, long long dimensionOut, const std::string& where)
{
    if (!params.active)
        return 0;
    return convolution(condition, (params.shift ? 2 : 1) * dimensionOut, 1, true, params.groups, where);
}

const json& waveNetSource(const json& config)
{
    // O WaveNet "slimmable" pode vir embrulhado em {"model": {...}}.
    const auto model = config.find("model");
    return model != config.end() && model->is_object() ? *model : config;
}

Count waveNetWeights(const json& config, double rate, const std::string& where)
{
    const nam::wavenet::WaveNetConfig parsed = nam::wavenet::parse_config_json(waveNetSource(config), rate);
    if (parsed.layer_array_params.empty())
        fail(where, "WaveNet sem camadas");

    Count total = 0;
    Count receptive = 0;
    for (const auto& array : parsed.layer_array_params)
    {
        const long long channels = dimension(array.channels, where, "channels");
        const long long bottleneck = dimension(array.bottleneck, where, "bottleneck");
        const long long condition = dimension(array.condition_size, where, "condition_size");
        if (array.kernel_sizes.size() != array.dilations.size() || array.gating_modes.size() != array.dilations.size())
            fail(where, "listas de camadas com tamanhos diferentes");

        total += convolution(array.input_size, channels, 1, false, 1, where);
        for (std::size_t layer = 0; layer < array.dilations.size(); ++layer)
        {
            const long long kernel = dimension(array.kernel_sizes[layer], where, "kernel_size");
            const long long dilation = dimension(array.dilations[layer], where, "dilation");
            receptive += static_cast<Count>(dilation) * static_cast<Count>(kernel - 1);
            if (receptive > kMaxReceptiveField)
                fail(where, "campo receptivo grande demais");

            const long long gated = array.gating_modes[layer] != nam::wavenet::GatingMode::NONE ? 2 * bottleneck
                                                                                               : bottleneck;
            total += convolution(channels, gated, kernel, true, array.groups_input, where);
            total += convolution(condition, gated, 1, false, array.groups_input_mixin, where);
            if (array.layer1x1_params.active)
                total += convolution(bottleneck, channels, 1, true, array.layer1x1_params.groups, where);
            if (array.head1x1_params.active)
                total += convolution(bottleneck, array.head1x1_params.out_channels, 1, true,
                                     array.head1x1_params.groups, where);
            total += film(array.conv_pre_film_params, condition, channels, where);
            total += film(array.conv_post_film_params, condition, gated, where);
            total += film(array.input_mixin_pre_film_params, condition, condition, where);
            total += film(array.input_mixin_post_film_params, condition, gated, where);
            total += film(array.activation_pre_film_params, condition, gated, where);
            total += film(array.activation_post_film_params, condition, bottleneck, where);
            if (array.layer1x1_params.active)
                total += film(array._layer1x1_post_film_params, condition, channels, where);
            if (array.head1x1_params.active)
                total += film(array.head1x1_post_film_params, condition, array.head1x1_params.out_channels, where);
            limited(total, where);
        }
        const long long headIn = array.head1x1_params.active ? array.head1x1_params.out_channels : bottleneck;
        total += convolution(headIn, array.head_size, array.head_kernel_size, array.head_bias, 1, where);
        receptive += static_cast<Count>(dimension(array.head_dilation, where, "head_dilation"))
                     * static_cast<Count>(array.head_kernel_size - 1);
    }
    if (receptive > kMaxReceptiveField)
        fail(where, "campo receptivo grande demais");

    if (parsed.with_head && parsed.head_params.has_value())
    {
        const auto& head = *parsed.head_params;
        long long in = head.in_channels;
        for (std::size_t i = 0; i < head.kernel_sizes.size(); ++i)
        {
            const long long out = i + 1 == head.kernel_sizes.size() ? head.out_channels : head.channels;
            total += convolution(in, out, head.kernel_sizes[i], true, 1, where);
            in = out;
        }
    }
    return limited(total + 1, where); // head_scale
}

int integerField(const json& config, const char* key, const std::string& where, int fallback = -1)
{
    const auto value = config.find(key);
    if (value == config.end())
    {
        if (fallback >= 0)
            return fallback;
        fail(where, std::string("falta o campo config.") + key);
    }
    if (!value->is_number_integer())
        fail(where, std::string("config.") + key + " precisa ser inteiro");
    return value->get<int>();
}

Count lstmWeights(const json& config, const std::string& where)
{
    const long long layers = integerField(config, "num_layers", where);
    const long long input = dimension(integerField(config, "input_size", where), where, "input_size");
    const long long hidden = dimension(integerField(config, "hidden_size", where), where, "hidden_size");
    const long long out = dimension(integerField(config, "out_channels", where, 1), where, "out_channels");
    if (layers <= 0 || layers > 64)
        fail(where, "número de camadas LSTM inválido");
    Count total = 0;
    for (long long layer = 0; layer < layers; ++layer)
    {
        const long long in = layer == 0 ? input : hidden;
        // Pesos e bias das quatro portas, mais o estado inicial (h e c).
        total += static_cast<Count>(4 * hidden) * static_cast<Count>(in + hidden) + static_cast<Count>(6 * hidden);
        limited(total, where);
    }
    return limited(total + static_cast<Count>(out * hidden + out), where);
}

Count convNetWeights(const json& config, const std::string& where)
{
    const long long channels = dimension(integerField(config, "channels", where), where, "channels");
    const long long in = dimension(integerField(config, "in_channels", where, 1), where, "in_channels");
    const long long out = dimension(integerField(config, "out_channels", where, 1), where, "out_channels");
    const long long groups = dimension(integerField(config, "groups", where, 1), where, "groups");
    const auto dilations = config.find("dilations");
    const auto batchnorm = config.find("batchnorm");
    if (dilations == config.end() || !dilations->is_array() || dilations->empty())
        fail(where, "config.dilations precisa ser uma lista não vazia");
    if (batchnorm == config.end() || !batchnorm->is_boolean())
        fail(where, "config.batchnorm precisa ser verdadeiro ou falso");

    Count total = 0;
    Count receptive = 0;
    for (std::size_t i = 0; i < dilations->size(); ++i)
    {
        const auto& value = (*dilations)[i];
        if (!value.is_number_integer())
            fail(where, "config.dilations precisa ter inteiros");
        receptive += static_cast<Count>(dimension(value.get<long long>(), where, "dilation"));
        total += convolution(i == 0 ? in : channels, channels, 2, !batchnorm->get<bool>(), groups, where);
        if (batchnorm->get<bool>())
            total += static_cast<Count>(4 * channels + 1); // média, variância, escala, deslocamento e eps
        limited(total, where);
    }
    if (receptive > kMaxReceptiveField)
        fail(where, "campo receptivo grande demais");
    return limited(total + static_cast<Count>(channels * out + out), where);
}

double rateOf(const json& model, const std::string& where)
{
    const auto value = model.find("sample_rate");
    if (value == model.end() || value->is_null())
        return 0.0;
    if (!value->is_number())
        fail(where, "sample_rate precisa ser um número");
    const double rate = value->get<double>();
    if (rate == -1.0)
        return 0.0;
    if (!(rate >= kMinRate && rate <= kMaxRate))
        fail(where, "taxa do modelo inválida: " + value->dump() + " Hz");
    return rate;
}

struct Node
{
    Count weights = 0;
    std::string core;
    double rate = 0.0;
};

Node check(const json& model, const std::string& where, int depth);

Node checkContainer(const json& config, const std::string& where, int depth, Summary* summary)
{
    const auto submodels = config.find("submodels");
    if (submodels == config.end() || !submodels->is_array() || submodels->empty())
        fail(where, "o contêiner precisa de uma lista de submodelos");
    Node result;
    double previous = -1.0;
    for (std::size_t i = 0; i < submodels->size(); ++i)
    {
        const json& entry = (*submodels)[i];
        const std::string here = where + "submodelo " + std::to_string(i + 1) + ": ";
        if (!entry.is_object() || !entry.contains("model") || !entry.contains("max_value")
            || !entry["max_value"].is_number())
            fail(here, "precisa de model e max_value");
        const double maxValue = entry["max_value"].get<double>();
        if (!(maxValue > previous))
            fail(here, "max_value precisa crescer");
        previous = maxValue;
        const Node node = check(entry["model"], here, depth + 1);
        if (summary != nullptr)
            summary->sizes.push_back(static_cast<std::size_t>(node.weights));
        result.weights += node.weights;
        result.core = node.core;
    }
    if (previous < 1.0)
        fail(where, "o último submodelo precisa cobrir o tamanho 1");
    return result;
}

Node check(const json& model, const std::string& where, int depth)
{
    if (depth > kMaxDepth)
        fail(where, "modelos aninhados demais");
    if (!model.is_object())
        fail(where, "o modelo precisa ser um objeto JSON");
    for (const char* key : {"version", "architecture", "config", "weights"})
        if (!model.contains(key))
            fail(where, std::string("falta o campo ") + key);
    if (!model["version"].is_string())
        fail(where, "version precisa ser texto");
    if (!model["architecture"].is_string())
        fail(where, "architecture precisa ser texto");
    if (!model["config"].is_object())
        fail(where, "config precisa ser um objeto");
    if (!model["weights"].is_array())
        fail(where, "weights precisa ser uma lista");

    const std::string version = model["version"].get<std::string>();
    nam::Supported support = nam::Supported::NO;
    try
    {
        support = nam::is_version_supported(version);
    }
    catch (const std::exception&)
    {
    }
    if (support == nam::Supported::NO)
        fail(where, "versão " + version + " do formato NAM não é suportada por este IbiFX (aceita de "
                        + nam::EARLIEST_SUPPORTED_NAM_FILE_VERSION + " a "
                        + nam::LATEST_FULLY_SUPPORTED_NAM_FILE_VERSION + ")");

    const json& weights = model["weights"];
    if (weights.size() > kMaxWeights)
        fail(where, "o arquivo tem pesos demais");
    for (const json& weight : weights)
        if (!weight.is_number())
            fail(where, "weights precisa ter só números");

    if (model.contains("metadata") && !model["metadata"].is_null())
    {
        if (!model["metadata"].is_object())
            fail(where, "metadata precisa ser um objeto");
        for (const char* key : {"loudness", "input_level_dbu", "output_level_dbu"})
            if (model["metadata"].contains(key) && !model["metadata"][key].is_null()
                && !model["metadata"][key].is_number())
                fail(where, std::string("metadata.") + key + " precisa ser um número");
    }

    Node node;
    node.rate = rateOf(model, where);
    const std::string architecture = model["architecture"].get<std::string>();
    const json& config = model["config"];
    node.core = architecture;

    registerArchitectures();
    if (!nam::ConfigParserRegistry::instance().has(architecture))
        fail(where, "arquitetura " + architecture + " não é suportada");

    Count expected = 0;
    try
    {
        if (architecture == "SlimmableContainer")
        {
            const Node inner = checkContainer(config, where, depth, nullptr);
            node.core = inner.core;
            return {static_cast<Count>(weights.size()) + inner.weights, inner.core, node.rate};
        }
        if (architecture == "Sequential")
        {
            const auto models = config.find("models");
            if (models == config.end() || !models->is_array() || models->empty())
                fail(where, "a sequência precisa de uma lista de modelos");
            if (!weights.empty())
                fail(where, "os pesos de uma sequência ficam nos modelos dela");
            for (std::size_t i = 0; i < models->size(); ++i)
                node.weights += check((*models)[i], where + "modelo " + std::to_string(i + 1) + ": ", depth + 1).weights;
            return node;
        }
        if (architecture == "WaveNet")
        {
            const json& source = waveNetSource(config);
            if (source.contains("condition_dsp") && !source["condition_dsp"].is_null())
                check(source["condition_dsp"], where + "condition_dsp: ", depth + 1);
            expected = waveNetWeights(config, node.rate > 0.0 ? node.rate : -1.0, where);
        }
        else if (architecture == "LSTM")
            expected = lstmWeights(config, where);
        else if (architecture == "ConvNet")
            expected = convNetWeights(config, where);
        else
            expected = weights.size(); // Linear confere o tamanho antes de ler
    }
    catch (const Error&)
    {
        throw;
    }
    catch (const std::exception& error)
    {
        fail(where, std::string("configuração inválida: ") + error.what());
    }

    if (expected != weights.size())
        fail(where, "o arquivo tem " + std::to_string(weights.size()) + " pesos, e a configuração " + architecture
                        + " pede " + std::to_string(expected));
    node.weights = expected;
    return node;
}

std::string text(const json& object, const char* key)
{
    const auto value = object.find(key);
    return value != object.end() && value->is_string() ? value->get<std::string>() : std::string();
}

std::optional<double> number(const json& object, const char* key)
{
    const auto value = object.find(key);
    if (value == object.end() || !value->is_number())
        return std::nullopt;
    return value->get<double>();
}
}

json parse(std::string_view source)
{
    try
    {
        return json::parse(source.begin(), source.end());
    }
    catch (const json::exception& error)
    {
        throw Error(std::string("o arquivo não é um JSON válido: ") + error.what());
    }
}

json read(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw Error("não foi possível abrir o modelo NAM: " + path.string());
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return parse(buffer.str());
}

Summary validate(const json& model)
{
    Summary summary;
    const Node node = check(model, "", 0);
    summary.version = model["version"].get<std::string>();
    summary.architecture = model["architecture"].get<std::string>();
    summary.core = node.core;
    summary.sampleRate = node.rate;
    summary.weights = static_cast<std::size_t>(node.weights);
    if (summary.architecture == "SlimmableContainer")
    {
        Summary sizes;
        checkContainer(model["config"], "", 0, &sizes);
        summary.sizes = std::move(sizes.sizes);
    }

    if (model.contains("metadata") && model["metadata"].is_object())
    {
        const json& metadata = model["metadata"];
        summary.name = text(metadata, "name");
        summary.modeledBy = text(metadata, "modeled_by");
        std::string gear = text(metadata, "gear_make");
        const std::string gearModel = text(metadata, "gear_model");
        if (!gearModel.empty() && gearModel != gear)
            gear += (gear.empty() ? "" : " ") + gearModel;
        const std::string type = text(metadata, "gear_type");
        summary.gear = type.empty() ? gear : gear.empty() ? type : type + " · " + gear;
        summary.loudness = number(metadata, "loudness");
        summary.inputLevel = number(metadata, "input_level_dbu");
        summary.outputLevel = number(metadata, "output_level_dbu");
        const auto training = metadata.find("training");
        if (training != metadata.end() && training->is_object())
            summary.validationEsr = number(*training, "validation_esr");
    }
    return summary;
}

std::unique_ptr<nam::DSP> build(const json& model)
{
    registerArchitectures();
    nam::DspLoadOptions options;
    // O preaquecimento acontece uma vez, no prepare, já na taxa certa.
    options.prewarm = false;
    try
    {
        return nam::get_dsp(model, options);
    }
    catch (const std::exception& error)
    {
        throw Error(std::string("o core NAM recusou o modelo: ") + error.what());
    }
}

std::size_t expectedWeights(const json& model)
{
    return static_cast<std::size_t>(check(model, "", 0).weights);
}
}
