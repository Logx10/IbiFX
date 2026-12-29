#include "GearLibrary.h"

#include "AmpToneNetwork.h"
#include "BlackfacePreamp.h"
#include "BritPreamp.h"
#include "CleanBoost.h"
#include "IronClamp.h"
#include "JubileePreamp.h"
#include "ModernPreamp.h"
#include "MicBlend.h"
#include "OrangeSqueeze.h"
#include "Wah.h"
#include "ModuleChain.h"

#include <algorithm>
#include <tuple>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <utility>

namespace
{
using ParameterList = std::vector<std::pair<std::string, float>>;

constexpr GearLibrary::AmpToneRevision kMajorEq{AmpToneNetwork::Major, 2.0f, 2.0f, 1.1f, 1.52f};
constexpr GearLibrary::AmpToneRevision kJubileeEq{AmpToneNetwork::Jubilee, 2.0f, 2.0f, 0.26f, 1.04f};
constexpr GearLibrary::AmpToneRevision kRectifierEq{AmpToneNetwork::Rectifier, 2.5f, 1.2f, 0.22f, 0.58f};
constexpr GearLibrary::AmpToneRevision kTweedEq{0, 2.5f, 1.6f, 0.27f, 0.36f};
constexpr GearLibrary::AmpToneRevision kPlexiEq{1, 3.5f, 1.1f, 0.28f, 0.54f};
constexpr GearLibrary::AmpToneRevision kJcmEq{1, 2.5f, 0.72f, 0.22f, 0.40f};

// Sag: a posição que dá, pela curva do PowerAmp.h, a queda da fonte do
// circuito original: Twin 8%, Bassman 13%, Plexi 17%, 2203 e 2555 14%,
// Rectifier com silício 7,5%, Major 6%. Quedas e tempos vêm de esquemas,
// medições e relatos reunidos em docs/sag-e-gain.md. A mais bem medida é a do
// Bassman (72 ms); as de Twin, AC30, 2203, 2555 e Major são estimativas. O
// AC30 real cede uns 5%; os 8% cobrem também a compressão do bias catódico.
constexpr GearLibrary::AmpFeel kAmericanCleanFeel{0.0f, 0.0f, 0.0f, 0.1f, 0.22f, 2.5f, 20.0f, 1.0f};
constexpr GearLibrary::AmpFeel kTweedFeel{1.2f, 10.0f, 1.0f, 0.7f, 0.31f, 1.45f, 70.0f, 1.135f};
constexpr GearLibrary::AmpFeel kPlexiFeel{1.3f, 8.0f, 0.65f, 0.5f, 0.37f, 1.6f, 25.0f, 1.12f};
// 45: GZ34 e a fonte do Bassman, com a mesma queda.
constexpr GearLibrary::AmpFeel kBrit45Feel{kPlexiFeel.drive, kPlexiFeel.stage2, kPlexiFeel.stage3, kTweedFeel.previousSag, kTweedFeel.sag,
                                           kPlexiFeel.sagLoad, kTweedFeel.sagTimeMs, 1.0f};
constexpr GearLibrary::AmpFeel kChimeFeel{1.0f, 6.0f, 0.4f, 0.45f, 0.22f, 4.0f, 20.0f, 1.05f};
constexpr GearLibrary::AmpFeel kJcmFeel{1.9f, 9.0f, 0.85f, 0.3f, 0.33f, 1.6f, 50.0f, 1.12f};
constexpr GearLibrary::AmpFeel kModernFeel{2.4f, 9.5f, 0.9f, 0.2f, 0.22f, 2.2f, 28.0f, 1.06f};
constexpr GearLibrary::AmpFeel kMajorFeel{1.0f, 10.0f, 1.0f, 0.15f, 0.19f, 2.5f, 30.0f, 1.035f};
constexpr GearLibrary::AmpFeel kJubileeFeel{1.6f, 10.0f, 1.0f, 0.3f, 0.33f, 4.0f, 50.0f, 1.07f};

constexpr GearLibrary::BritVoicing kPlexiVoice{BritPreamp::Plexi, 100.0f, 1.5f, kPlexiEq.powerMaster, 2.2f,
                                               kPlexiEq.output * kPlexiFeel.level, 2.0f, 0.5f, 2.2f, 0.30f, 0.5f,
                                               {-13.8f, -7.6f, 0.7f, 5.2f, 7.2f}};
constexpr GearLibrary::BritVoicing kLeadVoice{BritPreamp::Lead800, 120.0f, 2.0f, kJcmEq.powerMaster, 1.5f,
                                              kJcmEq.output * kJcmFeel.level, 2.0f, 0.2f, 2.2f, 0.366f, 0.5f,
                                              {-2.9f, -0.4f, 2.1f, 3.4f, 4.1f}};
constexpr GearLibrary::BritVoicing kMajorVoice{BritPreamp::Major200, 90.0f, 1.5f, kMajorEq.powerMaster, 0.8f,
                                               kMajorEq.output * kMajorFeel.level, 2.0f, 4.0f, 0.8f, 0.733f, 0.35f,
                                               {-2.8f, -1.7f, 0.0f, -1.2f, -0.4f}};
// A voz nova do pré empurra mais a potência; o Output traz o volume de volta. Os
// presets antigos continuam com kMajorVoice.
constexpr float kMajorVoicedOutput = 0.45f * kMajorVoice.output;
constexpr GearLibrary::BritVoicing kChimeVoice{BritPreamp::Chime30, 70.0f, 1.6f, 4.0f, 2.4f,
                                               0.55f * kChimeFeel.level, 2.0f, 4.0f, 2.4f, 0.214f, 0.35f,
                                               {-4.7f, -3.4f, 0.0f, 1.4f, 3.9f}};

constexpr GearLibrary::BritVoicing kTweedVoice{BritPreamp::Tweed59, 80.0f, 1.5f, kTweedEq.powerMaster, 2.0f,
                                               kTweedEq.output * kTweedFeel.level, 2.0f, kTweedEq.powerMaster, 2.0f,
                                               kTweedEq.output * kTweedFeel.level, 0.5f, {-1.0f, -1.0f, -1.2f, -1.2f, -1.4f}};
constexpr GearLibrary::BritVoicing kModernVoice{ModernPreamp::Modern, 140.0f, 1.2f, kRectifierEq.powerMaster, 1.2f,
                                                kRectifierEq.output * kModernFeel.level, 1.0f, 1.2f, 1.2f, 0.24f, 0.26f,
                                                {-1.8f, -0.5f, 0.4f, -0.5f, 0.2f}};

Preset::ModuleState module(const std::string& type, ParameterList parameters = {})
{
    Preset::ModuleState state;
    state.type = type;
    state.parameters = std::move(parameters);
    return state;
}

Preset::ModuleState powerModule(const GearLibrary::AmpFeel& feel, ParameterList parameters)
{
    parameters.insert(parameters.end(), {{"sag", feel.sag}, {"sagLoad", feel.sagLoad}, {"sagTime", feel.sagTimeMs}});
    return module("PowerAmp", std::move(parameters));
}

GearControl control(std::string label, std::size_t moduleOffset, std::string parameterId,
                    float minValue, float maxValue)
{
    GearControl result;
    result.label = std::move(label);
    result.moduleOffset = moduleOffset;
    result.parameterId = std::move(parameterId);
    result.minValue = minValue;
    result.maxValue = maxValue;
    return result;
}

GearModel gear(std::string id,
               std::string name,
               GearCategory category,
               std::string character,
               std::string description,
               std::vector<Preset::ModuleState> modules)
{
    GearModel model;
    model.id = std::move(id);
    model.name = std::move(name);
    model.category = category;
    model.character = std::move(character);
    model.description = std::move(description);
    model.modules = std::move(modules);
    return model;
}

// Posição do primeiro módulo do tipo type na receita. Só para os amplis do
// próprio catálogo, que sempre têm os módulos procurados.
std::size_t moduleIndex(const GearModel& model, const std::string& type)
{
    for (std::size_t i = 0; i < model.modules.size(); ++i)
    {
        if (model.modules[i].type == type)
            return i;
    }
    throw std::logic_error("receita " + model.id + " sem modulo " + type);
}

// A receita define este parâmetro explicitamente?
bool recipeSets(const Preset::ModuleState& state, const std::string& parameterId)
{
    for (const auto& parameter : state.parameters)
    {
        if (parameter.first == parameterId)
            return true;
    }
    return false;
}

// Os pedais: cada um é a curva de saturação (ou o efeito) que mais se parece
// com o circuito original, mais o filtro e o volume em volta dela.
void addStomps(std::vector<GearModel>& models)
{
    models.push_back(gear("stomp.gate", "Noise Gate", GearCategory::Stomp, "Dynamics",
        "Silencia o ruído entre as notas. Suba o Threshold até o ruído sumir com as cordas abafadas; Release é o tempo para fechar.",
        {module("NoiseGate", {{"threshold", 0.03f}, {"release", 0.406f}, {"voice", 1.0f}})}));
    // A faixa total do parâmetro vai até 0.3 para casos extremos, mas esse
    // painel concentra o knob nos níveis baixos usados por uma DI passiva. Com
    // voice = 1 os dois valores são posições do botão (ver NoiseGate.h).
    models.back().controls = {control("Threshold", 0, "threshold", 0.0f, 0.05f),
                              control("Release", 0, "release", 0.01f, 1.0f)};

    // MXR Dyna Comp com CA3080. Sensitivity é o RV1 que limita a corrente
    // de polarização do OTA e Output é o potenciômetro de saída.
    models.push_back(gear("stomp.orange-squeeze", "Orange Squeeze", GearCategory::Stomp, "Dynamics",
        "Compressor de pedal: nivela a palhetada e alonga o sustain.",
        {module("OrangeSqueeze", {{"sensitivity", OrangeSqueeze::kDefaultSensitivity},
                                  {"output", OrangeSqueeze::kDefaultOutput}})}));
    models.back().controls = {control("Sensitivity", 0, "sensitivity", 0.0f, 1.0f),
                              control("Output", 0, "output", 0.0f, 1.0f)};

    // Compressor de metal do IbiFX, para ir antes de um ampli high gain:
    // ataque de 1 ms, release curto, ratio 12 e Blend com o seco em ganho
    // unitário para manter a definição da palhetada.
    models.push_back(gear("stomp.iron-clamp", "Iron Clamp", GearCategory::Stomp, "Dynamics",
        "Compressor de metal: ataque rápido e ratio alto para riffs tight, com Blend para manter a palhetada.",
        {module("IronClamp", {{"sensitivity", IronClamp::kWideSensitivity},
                              {"blend", IronClamp::kDefaultBlend},
                              {"output", IronClamp::kDefaultOutput},
                              {"taper", 1.0f}})}));
    models.back().controls = {control("Sensitivity", 0, "sensitivity", 0.0f, 1.0f),
                              control("Blend", 0, "blend", 0.0f, 1.0f),
                              control("Output", 0, "output", 0.0f, 1.0f)};

    models.push_back(gear("stomp.clean-boost", "Clean Boost", GearCategory::Stomp, "Boost",
        "Booster limpo de ganho variável com margem correspondente à alimentação de 9 V.",
        {module("CleanBoost", {{"gain", CleanBoost::positionForGain(2.0f)}})}));
    models.back().controls = {control("Gain", 0, "gain", 0.0f, 1.0f)};

    // Rodada 1 do plano de revisão: o Green Screamer é o estágio de ganho
    // do TS808 (ScreamerDrive) seguido da rede ativa de Tone
    // (ScreamerTone), com os valores do circuito em Yeh, Abel e Smith,
    // DAFx-07. As variantes da comparação (assimétrica, simétrica e com
    // Tone simples) migram para este ID ao abrir um preset.
    const std::vector<Preset::ModuleState> screamer{module("HighPass", {{"frequency", 20.0f}}),
                                                    module("ScreamerDrive", {{"drive", 0.25f}}),
                                                    module("ScreamerTone", {{"tone", 0.5f}}),
                                                    module("Gain", {{"gain", 1.2f}})};
    const std::vector<GearControl> screamerControls{control("Drive", 1, "drive", 0.0f, 1.0f),
                                                    control("Tone", 2, "tone", 0.0f, 1.0f),
                                                    control("Level", 3, "gain", 0.0f, 3.0f),
                                                    // Opção do IbiFX, fora do TS808: em 20 Hz só
                                                    // bloqueia DC; subindo, enxuga o grave antes da
                                                    // clipagem para um amp já saturado.
                                                    control("Low Cut", 0, "frequency", 20.0f, 900.0f)};
    models.push_back(gear("stomp.green-screamer", "Green Screamer", GearCategory::Stomp, "Overdrive",
        "Overdrive de médios salientes: clipagem suave simétrica e Tone ativo do circuito do TS808.", screamer));
    models.back().controls = screamerControls;
    // ID da última variante, mantido fora do navegador para receitas que
    // ainda o citam. Os presets salvos com ele abrem como Green Screamer.
    models.push_back(gear("stomp.green-screamer-808-circuit", "Green Screamer", GearCategory::Stomp, "Overdrive",
        "Nome anterior do Green Screamer.", screamer));
    models.back().controls = screamerControls;
    models.back().hidden = true;

    models.push_back(gear("stomp.yellow-drive", "Yellow Drive", GearCategory::Stomp, "Overdrive",
        "Overdrive de clipagem assimétrica, graves contidos e Tone ativo.",
        {module("YellowDrive", {{"drive", 2.5f / 9.5f}, {"tone", 0.5f}}),
         module("Gain", {{"gain", 0.4f}})}));
    models.back().controls = {control("Drive", 0, "drive", 0.0f, 1.0f),
                              control("Tone", 0, "tone", 0.0f, 1.0f),
                              control("Level", 1, "gain", 0.0f, 1.0f)};

    models.push_back(gear("stomp.black-rodent", "Black Rodent", GearCategory::Stomp, "Distortion",
        "Distorção de diodos com ganho dependente da frequência e Filter que corta agudos.",
        {module("RodentDrive", {{"distortion", 0.6f}, {"voice", 1.0f}}),
         module("RodentFilter", {{"position", 0.5f}, {"taper", 1.0f}}),
         module("Gain", {{"gain", 0.5f}})}));
    models.back().controls = {control("Distortion", 0, "distortion", 0.0f, 1.0f),
                              control("Filter", 1, "position", 0.0f, 1.0f),
                              control("Volume", 2, "gain", 0.0f, 1.0f)};

    models.push_back(gear("stomp.round-fuzz", "Round Fuzz", GearCategory::Stomp, "Fuzz",
        "Fuzz de dois transistores de germânio com realimentação e Bias ajustável.",
        {module("RoundFuzz", {{"level", 0.6f}, {"voice", 2.0f}})}));
    models.back().controls = {control("Fuzz", 0, "fuzz", 0.0f, 1.0f),
                              control("Level", 0, "level", 0.0f, 1.0f),
                              control("Bias", 0, "bias", 0.0f, 1.0f)};

    // --- O rig do John Frusciante ---
    // Os pedais que aparecem nos boards dele de Blood Sugar a Stadium
    // Arcadium. Os números de frequência vêm de medições publicadas de cada
    // circuito — ver docs/assets-equipamentos.md. O wah, o phaser e o
    // flanger usam os módulos Wah, Phaser e Flanger, cada um com os números
    // do pedal dele no header.

    // O seletor do DS-2 troca o caminho antes do ganho e a rede de saída.
    models.push_back(gear("stomp.orange-turbo", "Orange Turbo", GearCategory::Stomp, "Distortion",
        "Distorção de diodos com Tone ativo e dois modos Turbo. O modo II realça os médios.",
        {module("OrangeTurbo", {{"distortion", 0.8f}, {"tone", 0.5f}, {"level", 0.25f}, {"mode", 1.0f}, {"taper", 1.0f}})}));
    models.back().controls = {control("Dist", 0, "distortion", 0.0f, 1.0f),
                              control("Tone", 0, "tone", 0.0f, 1.0f),
                              control("Level", 0, "level", 0.0f, 1.0f),
                              control("Turbo", 0, "mode", 0.0f, 1.0f)};
    models.back().controls.back().choices = {"I", "II"};

    models.push_back(gear("stomp.green-siberian", "Green Siberian", GearCategory::Stomp, "Fuzz",
        "Fuzz russo Tall Font com duas malhas de diodos e Tone passivo entre graves e agudos.",
        {module("GreenSiberian", {{"sustain", 0.5f}, {"voice", 2.0f}})}));
    models.back().controls = {control("Sustain", 0, "sustain", 0.0f, 1.0f),
                              control("Tone", 0, "tone", 0.0f, 1.0f),
                              control("Volume", 0, "volume", 0.0f, 1.0f)};

    models.push_back(gear("stomp.bakersfield-fuzz", "Bakersfield Fuzz", GearCategory::Stomp, "Fuzz",
        "Fuzz dos anos 60, áspero e cortante: a nota estoura no ataque e some rápido. Depth muda o corpo e o brilho.",
        {module("BakersfieldFuzz", {{"depth", 0.5f}, {"volume", 0.5f}, {"voice", 2.0f}})}));
    models.back().controls = {control("Depth", 0, "depth", 0.0f, 1.0f),
                              control("Volume", 0, "volume", 0.0f, 1.0f)};

    // Ibanez WH-10: sinal seco mais um passa-banda de amplificador
    // operacional, com Depth de +6 a +12 dB e chave de faixa guitarra/baixo.
    // A voz 1 segue a referência medida: Depth vai de +7 a +16 dB e, ao subir,
    // tira o som seco em volta do pico.
    models.push_back(gear("stomp.chrome-wah", "Chrome Wah", GearCategory::Stomp, "Filter",
        "Wah de pico largo e quente, menos espetado que o clássico de indutor.",
        {module("Wah", {{"position", 0.5f}, {"depth", Wah::kDefaultDepthDb}, {"range", 0.0f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Pedal", 0, "position", 0.0f, 1.0f),
                              control("Depth", 0, "depth", 6.0f, 12.0f),
                              control("Range", 0, "range", 0.0f, 1.0f)};
    models.back().controls.back().choices = {"Guitarra", "Baixo"};

    // No espírito do MXR Phase 90: quatro all-pass, dois vales. A voz 1 segue
    // a referência medida, um "block logo" com Feedback em 0,37. Em 0, vira o
    // "script" do board de Californication.
    models.push_back(gear("stomp.orange-swirl", "Orange Swirl", GearCategory::Stomp, "Modulation",
        "Phaser de quatro estágios, um knob só: o rodamoinho clássico dos anos 70.",
        {module("Phaser", {{"rate", 0.5f}, {"feedback", 0.37f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Speed", 0, "rate", 0.1f, 8.0f),
                              control("Feedback", 0, "feedback", 0.0f, 0.7f)};

    // No espírito do Electric Mistress (Stadium Arcadium, o brilho
    // "líquido" de Snow): flanger de pente curto com realimentação. Rate,
    // Range e Color são os três knobs do original. A voz 1 segue a referência
    // medida.
    models.push_back(gear("stomp.silver-siren", "Silver Siren", GearCategory::Stomp, "Modulation",
        "Flanger de pente varrendo devagar, metálico e líquido.",
        {module("Flanger", {{"rate", 0.3f}, {"range", 0.7f}, {"color", 0.5f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Rate", 0, "rate", 0.07f, 10.0f),
                              control("Range", 0, "range", 0.0f, 1.0f),
                              control("Color", 0, "color", 0.0f, 0.9f)};

    // No espírito do CE-1 Chorus Ensemble (Californication, Stadium
    // Arcadium): chorus lento, metade seco metade molhado — o modo chorus do
    // original sai mono com a mistura fixa em 50%. A voz 1 usa o atraso curto
    // do chip dele, que não esvazia as cordas graves.
    models.push_back(gear("stomp.ensemble-chorus", "Ensemble Chorus", GearCategory::Stomp, "Modulation",
        "Chorus dos anos 70, encorpado: ondula devagar sem tirar o grave.",
        {module("Chorus", {{"rate", 1.3f}, {"depth", 1.0f}, {"mix", 0.5f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Rate", 0, "rate", 0.1f, 5.0f),
                              control("Depth", 0, "depth", 0.0f, 1.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    // No espírito do Holy Grail (By the Way, Stadium Arcadium) no modo hall:
    // cauda longa e escura, por baixo do som.
    models.push_back(gear("stomp.chapel-reverb", "Chapel Reverb", GearCategory::Stomp, "Reverb",
        "Reverb de pedal com cauda longa e escura, no modo hall.",
        {module("HallReverb", {{"decay", 0.8f}, {"damping", 0.45f}, {"mix", 0.3f}})}));

    // Sete bandas + Level; tudo em 0 dB é o pedal flat. Na voz 1 os sinos se
    // somam, como na referência medida.
    models.push_back(gear("stomp.seven-band", "Seven Band EQ", GearCategory::Stomp, "EQ",
        "EQ gráfico de 7 bandas, 100 Hz a 6,4 kHz: esculpe o médio antes ou depois do ampli.",
        {module("GraphicEQ", {{"voice", 1.0f}})}));
    models.back().controls = {control("100", 0, "band100", -15.0f, 15.0f), control("200", 0, "band200", -15.0f, 15.0f),
                              control("400", 0, "band400", -15.0f, 15.0f), control("800", 0, "band800", -15.0f, 15.0f),
                              control("1.6k", 0, "band1600", -15.0f, 15.0f), control("3.2k", 0, "band3200", -15.0f, 15.0f),
                              control("6.4k", 0, "band6400", -15.0f, 15.0f), control("Level", 0, "level", -15.0f, 15.0f)};

    // No espírito do CE-2. A voz 3 põe na cópia os filtros do circuito.
    models.push_back(gear("stomp.blue-chorus", "Blue Chorus", GearCategory::Stomp, "Modulation",
        "Chorus clássico dos anos 80: uma cópia mais escura e levemente desafinada ondula junto com o som.",
        {module("Chorus", {{"rate", 1.5f}, {"depth", 0.8f}, {"mix", 0.5f}, {"voice", 3.0f}})}));
    models.back().controls = {control("Rate", 0, "rate", 0.1f, 5.0f),
                              control("Depth", 0, "depth", 0.0f, 1.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    models.push_back(gear("stomp.rotovibe", "Rotovibe", GearCategory::Stomp, "Modulation",
        "Vibe de quatro estágios: prancha controla a velocidade; alterna Chorus e Vibrato.",
        {module("Rotovibe", {{"position", 0.2f}, {"intensity", 0.7f}, {"mode", 0.0f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Treadle", 0, "position", 0.0f, 1.0f),
                              control("Intensity", 0, "intensity", 0.0f, 1.0f),
                              control("Mode", 0, "mode", 0.0f, 1.0f)};

    // Transposição (PitchShifter.h): afinar meio tom abaixo sem tocar nas
    // tarraxas, ou somar uma oitava abaixo por baixo do som original.
    models.push_back(gear("stomp.transpose", "Transpositor", GearCategory::Stomp, "Pitch",
        "Afina a guitarra em semitons, de uma oitava abaixo a uma acima; funciona com acordes.",
        {module("PitchShifter", {{"semitones", -1.0f}, {"mix", 1.0f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Semitons", 0, "semitones", -12.0f, 12.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};
    models.push_back(gear("stomp.octave-down", "Oitava Abaixo", GearCategory::Stomp, "Pitch",
        "Soma ao som uma cópia uma oitava abaixo, como um baixo dobrando a guitarra.",
        {module("PitchShifter", {{"semitones", -12.0f}, {"mix", 0.5f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Semitons", 0, "semitones", -12.0f, 12.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    // Eco de BBD no espírito do Boss DM-2: repetições escurecem a cada volta
    // e o Time desliza em vez de saltar. A voz 1 segue a referência medida.
    models.push_back(gear("stomp.analog-echo", "Analog Echo", GearCategory::Stomp, "Delay",
        "Delay de pedal escuro e curto para base e solos.",
        {module("AnalogEcho", {{"time", 0.32f}, {"feedback", 0.38f}, {"mix", 0.28f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Time", 0, "time", 0.02f, 0.6f),
                              control("Feedback", 0, "feedback", 0.0f, 0.95f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    // Tanque de duas molas pelo modelo paramétrico de Välimäki, Parker e
    // Abel: cada passagem chega como um chirp, graves antes dos agudos.
    models.push_back(gear("stomp.spring-room", "Spring Room", GearCategory::Stomp, "Reverb",
        "Reverb de mola de amplificador, curto e com o drip das molas.",
        {module("SpringReverb", {{"decay", 0.45f}, {"damping", 0.72f}, {"mix", 0.22f}})}));

    // Pedais criativos portados do SoundCraft (HarmonicEffects.h e
    // ModulationEffects.h).
    models.push_back(gear("stomp.saturator", "Saturator", GearCategory::Stomp, "Saturation",
        "Saturação suave de válvula: engorda e comprime sem virar distorção. Asymmetry põe o segundo harmônico.",
        {module("Saturator", {{"drive", 12.0f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Drive", 0, "drive", 0.0f, 36.0f),
                              control("Asymmetry", 0, "asymmetry", 0.0f, 1.0f),
                              control("Tone", 0, "tone", 1000.0f, 20000.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f),
                              control("Output", 0, "output", -24.0f, 12.0f)};

    models.push_back(gear("stomp.bit-crusher", "Bit Crusher", GearCategory::Stomp, "Lo-Fi",
        "Menos bits e menos amostras: som de videogame antigo ou de rádio ruim.",
        {module("BitCrusher", {{"bits", 6.0f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Bit Depth", 0, "bits", 1.0f, 24.0f),
                              control("Sample Rate", 0, "rate", 500.0f, 48000.0f),
                              control("Noise", 0, "noise", 0.0f, 1.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    models.push_back(gear("stomp.ring-modulator", "Ring Modulator", GearCategory::Stomp, "Modulation",
        "Multiplica a guitarra por um oscilador: sinos, robôs e sons metálicos fora de afinação.",
        {module("RingModulator", {{"mix", 0.6f}})}));
}

// No American Clean o pré contém o EQ entre os dois estágios. Nas receitas
// com Preamp separado, ganho, bias e rede de tom dão a voz de cada amp.
void addAmps(std::vector<GearModel>& models)
{
    models.push_back(gear("amp.american-clean", "American Clean", GearCategory::Amp, "Clean",
        "Limpo grande e cristalino, com EQ e Volume entre as duas válvulas do pré. O canal Vibrato tem uma a mais e quebra antes.",
        {module("BlackfacePreamp", {{"volume", BlackfacePreamp::kDefaultVolume},
                                     {"bass", 0.5f}, {"mid", 0.5f}, {"treble", 0.5f}, {"bright", 1.0f}, {"taper", 1.0f}, {"voice", 1.0f}}),
         module("Gain", {{"gain", 3.0f}}),
         powerModule(kAmericanCleanFeel, {{"drive", 0.8f}, {"load", 0.2f}}),
         module("Gain", {{"gain", 0.714f * kAmericanCleanFeel.level}})}));

    // O ToneStack do IbiFX É o do '59 Bassman (ver ToneStack.h) — este é o
    // modelo mais fiel ao circuito que a gente simula.
    models.push_back(gear("amp.tweed-59", "Tweed '59", GearCategory::Amp, "Crunch",
        "Crunch quente que 'respira' com a palhetada (muito sag). Dois canais, Bright e Normal, juntos ou separados.",
        {module("HighPass", {{"frequency", GearLibrary::kBritHighPass}}),
         module("Gain", {{"gain", kTweedVoice.input}}),
         module("BritPreamp", {{"gain", kTweedVoice.gainAtHalf}, {"circuit", kTweedVoice.circuit}, {"voice", 2.0f}}),
         module("ToneStack", {{"bass", 0.5f}, {"mid", 0.6f}, {"treble", 0.55f}, {"circuit", kTweedEq.circuit}}),
         module("Gain", {{"gain", kTweedVoice.powerMaster}}),
         powerModule(kTweedFeel, {{"drive", kTweedVoice.powerDrive}, {"load", 0.2f}}),
         module("Gain", {{"gain", kTweedVoice.output}})}));

    // O id é o de quando ele era um Plexi: presets salvos guardam aquele circuito
    // e aquele EQ nos próprios módulos, e continuam com o som que tinham.
    models.push_back(gear("amp.brit-plexi", "Brit 45", GearCategory::Amp, "Crunch",
        "O primeiro cabeçote britânico de rock, dos anos 60: 45 W, encorpado e aberto, com crunch de blues.",
        {module("HighPass", {{"frequency", GearLibrary::kBritHighPass}}),
         module("Gain", {{"gain", kPlexiVoice.input}}),
         module("BritPreamp", {{"gain", 0.35f}, {"circuit", static_cast<float>(BritPreamp::Brit45)}, {"voice", 2.0f}}),
         module("ToneStack", {{"bass", 0.5f}, {"mid", 0.5f}, {"treble", 0.5f}, {"circuit", kTweedEq.circuit}}),
         module("Gain", {{"gain", kPlexiVoice.powerMaster}}),
         powerModule(kBrit45Feel, {{"drive", kPlexiVoice.powerDrive}, {"presence", 0.5f}, {"load", 0.2f}}),
         module("Gain", {{"gain", 1.4f * kPlexiVoice.output}})}));

    // No espírito do combo britânico de 30 W com Top Boost: pré brilhante,
    // rede de tom só com Treble e Bass (AmpToneNetwork::TopBoost) e quatro
    // EL84 em classe A sem realimentação negativa, por isso sem Presence.
    // O Cut do original é um passa-baixas entre as saídas do inversor de
    // fase, que no fim do curso começa perto de 450 Hz; aqui é o LowPass
    // depois da potência (High Cut).
    models.push_back(gear("amp.chime-30", "Chime 30", GearCategory::Amp, "Clean",
        "Limpo brilhante e cristalino que quebra cedo, com médio-agudo para frente. Normal e Brilliant são os canais sem Top Boost.",
        {module("HighPass", {{"frequency", GearLibrary::kBritHighPass}}),
         module("Gain", {{"gain", kChimeVoice.input}}),
         module("BritPreamp", {{"gain", 0.45f}, {"circuit", kChimeVoice.circuit}, {"voice", 2.0f}}),
         module("ToneStack", {{"bass", 0.4f}, {"mid", 0.5f}, {"treble", 0.6f}, {"circuit", static_cast<float>(AmpToneNetwork::TopBoost)}}),
         module("Gain", {{"gain", kChimeVoice.powerMaster}}),
         powerModule(kChimeFeel, {{"drive", kChimeVoice.powerDrive}, {"load", 1.0f}}),
         module("LowPass", {{"frequency", 9000.0f}}),
         module("Gain", {{"gain", 2.2f * kChimeVoice.output}})}));

    models.push_back(gear("amp.brit-800", "Brit 800", GearCategory::Amp, "High Gain",
        "Hard rock dos anos 80: médio para frente, grave apertado.",
        {module("HighPass", {{"frequency", GearLibrary::kBritHighPass}}),
         module("Gain", {{"gain", kLeadVoice.input}}),
         module("BritPreamp", {{"gain", 0.65f}, {"circuit", kLeadVoice.circuit}}),
         module("ToneStack", {{"bass", 0.5f}, {"mid", 0.75f}, {"treble", 0.6f}, {"circuit", kJcmEq.circuit}}),
         module("Gain", {{"gain", kLeadVoice.powerMaster}}),
         powerModule(kJcmFeel, {{"drive", kLeadVoice.powerDrive}, {"presence", 0.5f}}),
         module("Gain", {{"gain", kLeadVoice.output}})}));

    models.push_back(gear("amp.modern-hi-gain", "Modern Hi-Gain", GearCategory::Amp, "High Gain",
        "Três canais: Clean aberto, Vintage encorpado e Modern denso, de médio cavado e grave firme.",
        {module("HighPass", {{"frequency", GearLibrary::kBritHighPass}}),
         module("Gain", {{"gain", kModernVoice.input}}),
         module("ModernPreamp", {{"gain", 0.35f}, {"channel", kModernVoice.circuit}}),
         module("ToneStack", {{"bass", 0.65f}, {"mid", 0.3f}, {"treble", 0.65f}, {"circuit", kRectifierEq.circuit}}),
         module("Gain", {{"gain", kModernVoice.powerMaster}}),
         powerModule(kModernFeel, {{"drive", kModernVoice.powerDrive}}),
         module("Gain", {{"gain", kModernVoice.output}})}));

    // --- Os dois Marshall do John Frusciante ---
    // De Californication a Stadium Arcadium ele dividia a guitarra entre
    // os dois, cada um no seu par de 4x12: o Major para o corpo limpo e
    // largo, o Silver Jubilee para a sujeira.

    // No espírito do Major 200 W: o pré do 1967 Lead, sem seguidor de cátodo,
    // com muito mais headroom na potência (válvulas KT88 e um transformador
    // enorme). Power amp folgado e quase sem sag — limpo alto e firme, que
    // só abre quando a guitarra (ou um DS-2) empurra. Master calibrado para
    // a palhetada média sair no nível do American Clean (~-11 dBFS).
    models.push_back(gear("amp.brit-200", "Brit 200", GearCategory::Amp, "Clean",
        "Plexi de 200 W: limpo grande e firme, quebra só quando empurrado.",
        {module("HighPass", {{"frequency", GearLibrary::kBritHighPass}}),
         module("Gain", {{"gain", kMajorVoice.input}}),
         module("BritPreamp", {{"gain", 0.3f}, {"circuit", kMajorVoice.circuit}, {"voice", 2.0f}}),
         module("ToneStack", {{"bass", 0.4f}, {"mid", 0.6f}, {"treble", 0.65f}, {"circuit", kMajorEq.circuit}}),
         module("Gain", {{"gain", kMajorVoice.powerMaster}}),
         powerModule(kMajorFeel, {{"drive", kMajorVoice.powerDrive}, {"presence", 0.4f}}),
         module("Gain", {{"gain", kMajorVoicedOutput}})}));

    // Os três canais seguem o esquema do 2555 (JubileePreamp.h). O EQ também,
    // com Bass duplo e ramos de Mid próprios. Os Gain em 1 ocupam o lugar dos módulos
    // que entraram no pré: as posições gravadas em presets continuam valendo.
    models.push_back(gear("amp.brit-silver", "Brit Silver", GearCategory::Amp, "Crunch",
        "Três canais: Lead denso de clipagem por LED, Rhythm limpo e aberto, e Rhythm Clip para crunch.",
        {module("Gain", {{"gain", 1.0f}}),
         module("Gain", {{"gain", 1.0f}}),
         module("JubileePreamp", {{"gain", 0.35f}, {"channel", JubileePreamp::Lead}, {"lead", 0.5f}}),
         module("Gain", {{"gain", 1.0f}}),
         module("ToneStack", {{"bass", 0.5f}, {"mid", 0.65f}, {"treble", 0.55f}, {"circuit", kJubileeEq.circuit}}),
         module("Gain", {{"gain", kJubileeEq.powerMaster}}),
         powerModule(kJubileeFeel, {{"drive", 1.5f}, {"presence", 0.5f}}),
         module("Gain", {{"gain", kJubileeEq.output * kJubileeFeel.level}})}));

    // Vincula os knobs pelo tipo de módulo. O Blackface reúne Volume e EQ
    // no mesmo módulo. O teto do Output é 2,5x o volume calibrado da receita.
    //
    // Presence aparece entre Treble e Sag, onde ele fica num painel
    // Marshall de verdade, nos amplis cuja receita define presence. Os
    // outros deixam o presence em 0 (neutro), e o knob não existe nos
    // amplis que eles lembram.
    for (GearModel& model : models)
    {
        if (model.category != GearCategory::Amp)
            continue;

        const bool blackface = model.id == "amp.american-clean";
        const bool jubilee = model.id == "amp.brit-silver";
        const bool modern = model.id == "amp.modern-hi-gain";
        const std::size_t preamp = moduleIndex(model, blackface ? "BlackfacePreamp" : jubilee ? "JubileePreamp" : modern ? "ModernPreamp"
                                                       : GearLibrary::britVoicing(model.id) ? "BritPreamp" : "Preamp");
        const std::size_t toneStack = blackface ? preamp : moduleIndex(model, "ToneStack");
        const std::size_t powerAmp = moduleIndex(model, "PowerAmp");
        const std::size_t masterGain = model.modules.size() - 1;
        const std::size_t powerMaster = powerAmp - 1;
        const auto* revision = GearLibrary::ampToneRevision(model.id);
        float powerLevel = revision ? revision->previousPowerMaster : model.modules[powerMaster].parameters[0].second;
        // O knob dos amps com BritPreamp fica na posição que tinha.
        if (const auto* voice = GearLibrary::britVoicing(model.id))
            powerLevel = (revision ? powerLevel : voice->previousPowerMaster) * voice->powerMaster / voice->previousPowerMaster;
        if (!jubilee)
            model.modules[powerAmp].parameters.emplace_back("coupling", 5.0f);

        const float master = model.modules[masterGain].parameters[0].second;
        model.controls = {blackface ? control("Volume", preamp, "volume", 0.0f, 1.0f)
                                    : control("Gain", preamp, "gain", 0.0f, 1.0f),
                          control("Bass", toneStack, "bass", 0.0f, 1.0f),
                          control("Middle", toneStack, "mid", 0.0f, 1.0f),
                          control("Treble", toneStack, "treble", 0.0f, 1.0f)};

        if (recipeSets(model.modules[powerAmp], "presence"))
            model.controls.push_back(control("Presence", powerAmp, "presence", 0.0f, 1.0f));

        model.controls.push_back(control("Sag", powerAmp, "sag", 0.0f, 1.0f));
        model.controls.push_back(control("Power Master", powerMaster, "gain", 0.0f, powerLevel * 2.0f));
        model.controls.push_back(control("Output", masterGain, "gain", 0.0f, master * 2.5f));

        // A chave fica depois do Treble. Presets salvos sem ela abrem com o
        // Bright desligado, com o som que tinham.
        if (blackface)
        {
            GearControl bright = control("Bright", preamp, "bright", 0.0f, 1.0f);
            bright.choices = {"Off", "On"};
            model.controls.insert(model.controls.begin() + 4, std::move(bright));
        }
        if (jubilee)
        {
            GearControl channel = control("Channel", preamp, "channel", 0.0f, 2.0f);
            channel.choices = {"Lead", "Rhythm", "Rhythm Clip"};
            model.controls.insert(model.controls.begin(), std::move(channel));
            model.controls.insert(model.controls.begin() + 2, control("Lead Master", preamp, "lead", 0.0f, 1.0f));
        }

        // Os canais do painel do amp original, na ordem gravada nos presets.
        const std::vector<std::string> channels = modern ? std::vector<std::string>{"Clean", "Vintage", "Modern"}
            : model.id == "amp.chime-30" ? std::vector<std::string>{"Top Boost", "Normal", "Brilliant"}
            : blackface ? std::vector<std::string>{"Normal", "Vibrato"}
            : model.id == "amp.brit-plexi" || model.id == "amp.brit-200" || model.id == "amp.tweed-59"
                ? std::vector<std::string>{"Both", "Bright", "Normal"} : std::vector<std::string>{};
        if (!channels.empty())
        {
            GearControl channel = control("Channel", preamp, "channel", 0.0f, static_cast<float>(channels.size() - 1));
            channel.choices = channels;
            model.controls.insert(model.controls.begin(), std::move(channel));
        }

        // A rede Top Boost não tem Middle; o Cut fica no lugar do Presence.
        if (model.id == "amp.chime-30")
        {
            std::erase_if(model.controls, [](const GearControl& c) { return c.label == "Middle"; });
            model.controls.insert(model.controls.begin() + 4,
                                  control("High Cut", moduleIndex(model, "LowPass"), "frequency", 450.0f, 12000.0f));
        }
    }

    models.push_back(gear("amp.nam", "NAM Model", GearCategory::Amp, "Neural",
        "Carregue uma captura .nam mono e ajuste os niveis de entrada e saida.",
        {module("NamModel")}));
    models.back().controls = {control("Input", 0, "input", -24.0f, 24.0f),
                              control("Output", 0, "output", -24.0f, 24.0f)};
}

// O rack de estúdio: os efeitos de ambiência, depois do microfone.
void addRack(std::vector<GearModel>& models)
{
    models.push_back(gear("rack.slapback", "Slapback", GearCategory::Rack, "Delay",
        "Uma repetição curta de fita, estilo rockabilly.",
        {module("Delay", {{"time", 0.09f}, {"feedback", 0.1f}, {"mix", 0.3f}, {"voice", 2.0f}})}));
    models.back().controls = {control("Time", 0, "time", 0.0f, 2.0f),
                              control("Feedback", 0, "feedback", 0.0f, 0.95f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    models.push_back(gear("rack.digital-delay", "Digital Delay", GearCategory::Rack, "Delay",
        "Repetições limpas e definidas.",
        {module("Delay", {{"time", 0.25f}, {"feedback", 0.3f}, {"mix", 0.2f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Time", 0, "time", 0.0f, 2.0f),
                              control("Feedback", 0, "feedback", 0.0f, 0.95f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    models.push_back(gear("rack.long-echo", "Long Echo", GearCategory::Rack, "Delay",
        "Eco longo para solos: cada repetição fica mais escura e abre espaço para a guitarra.",
        {module("Delay", {{"time", 0.45f}, {"feedback", 0.5f}, {"mix", 0.25f}, {"voice", 3.0f}})}));
    models.back().controls = {control("Time", 0, "time", 0.0f, 2.0f),
                              control("Feedback", 0, "feedback", 0.0f, 0.95f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    models.push_back(gear("rack.room", "Room Reverb", GearCategory::Rack, "Reverb",
        "Sala pequena: dá ar sem afastar a guitarra.",
        {module("Reverb", {{"decay", 0.6f}, {"damping", 0.25f}, {"mix", 0.2f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Decay", 0, "decay", 0.0f, 0.98f),
                              control("Damping", 0, "damping", 0.0f, 1.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    models.push_back(gear("rack.hall", "Hall Reverb", GearCategory::Rack, "Reverb",
        "Salão grande, cauda longa e brilhante.",
        {module("Reverb", {{"decay", 0.65f}, {"damping", 0.25f}, {"mix", 0.25f}, {"voice", 2.0f}})}));
    models.back().controls = {control("Decay", 0, "decay", 0.0f, 0.98f),
                              control("Damping", 0, "damping", 0.0f, 1.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    // Efeitos estéreo (StereoEffects.h): abrem L e R diferentes. No fim da
    // cadeia, depois do gabinete, porque o que vem depois roda duas vezes.
    models.push_back(gear("rack.stereo-chorus", "Stereo Chorus", GearCategory::Rack, "Modulation",
        "Chorus largo e cheio: cada lado ondula ao contrário do outro. O grave fica no lugar.",
        {module("StereoChorus", {{"rate", 0.6f}, {"depth", 0.5f}, {"mix", 0.5f}, {"width", 1.0f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Rate", 0, "rate", 0.1f, 5.0f),
                              control("Depth", 0, "depth", 0.0f, 1.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f),
                              control("Width", 0, "width", 0.0f, 1.0f)};

    models.push_back(gear("rack.ping-pong", "Ping-Pong Delay", GearCategory::Rack, "Delay",
        "Ecos que alternam entre a esquerda e a direita.",
        {module("PingPongDelay", {{"time", 0.32f}, {"feedback", 0.45f}, {"mix", 0.31f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Time", 0, "time", 0.02f, 1.0f), control("Feedback", 0, "feedback", 0.0f, 0.9f),
                              control("Mix", 0, "mix", 0.0f, 1.0f)};

    models.push_back(gear("rack.stereo-hall", "Stereo Hall", GearCategory::Rack, "Reverb",
        "Salão grande com caudas diferentes em cada lado: abre o som sem afastar o centro.",
        {module("StereoHall", {{"decay", 0.6f}, {"damping", 0.35f}, {"mix", 0.22f}, {"width", 1.0f}, {"voice", 1.0f}})}));
    models.back().controls = {control("Decay", 0, "decay", 0.0f, 0.98f),
                              control("Damping", 0, "damping", 0.0f, 1.0f),
                              control("Mix", 0, "mix", 0.0f, 1.0f),
                              control("Width", 0, "width", 0.0f, 1.0f)};

    models.push_back(gear("rack.tape-finish", "Tape Finish", GearCategory::Rack, "Saturation",
        "Acabamento de fita: suaviza os picos, escurece o agudo e realça levemente o grave.",
        {module("TapeFinish", {{"drive", 0.35f}, {"color", 0.30f}, {"level", 1.0f}})}));

    models.push_back(gear("rack.output-limiter", "Output Limiter", GearCategory::Rack, "Dynamics",
        "Proteção de saída que segura picos acima de 0 dBFS.",
        {module("Limiter")}));

    // Pós-produção (ver StudioDynamics.h): compressor de mesa e o
    // maximizador que fecha a cadeia com teto de pico.
    models.push_back(gear("rack.studio-compressor", "Studio Compressor", GearCategory::Rack, "Dynamics",
        "Compressor de mixagem com detecção estéreo ligada: segura a dinâmica sem mexer na imagem. Mix faz compressão paralela.",
        {module("StudioCompressor", {{"makeup", 1.5f}})}));  // devolve o que o Threshold de fábrica tira

    models.push_back(gear("rack.maximizer", "Maximizer", GearCategory::Rack, "Dynamics",
        "Limitador de masterização com antecipação: deixa o som mais alto e cheio sem passar do teto.",
        {module("Maximizer")}));

    // Série 05: mais peças do SoundCraft. Os estéreo ficam no rack, depois
    // do gabinete, como os outros efeitos estéreo.
    models.push_back(gear("rack.plate-reverb", "Plate Reverb", GearCategory::Rack, "Reverb",
        "Reverb de placa de estúdio: denso, brilhante e sem eco de sala. Clássico em solo e voz.",
        {module("PlateReverb", {{"mix", 0.25f}})}));

    models.push_back(gear("rack.auto-pan", "Auto Pan", GearCategory::Rack, "Modulation",
        "O som passeia entre a esquerda e a direita. Em mono vira um leve tremolo.",
        {module("AutoPan", {{"rate", 0.5f}, {"depth", 0.8f}})}));

    models.push_back(gear("rack.frequency-shifter", "Frequency Shifter", GearCategory::Rack, "Pitch",
        "Desloca todas as frequências pelo mesmo número de Hz: de um batimento lento a sons metálicos.",
        {module("FrequencyShifter", {{"frequency", 3.0f}, {"mode", 3.0f}, {"mix", 0.5f}, {"voice", 1.0f}})}));

    models.push_back(gear("rack.channel-strip", "Channel Strip", GearCategory::Rack, "Mixing",
        "Canal de mesa de som num módulo só: gate, compressor, EQ de quatro bandas e volume.",
        {module("ChannelStrip")}));
}

void addEqualizers(std::vector<GearModel>& models)
{
    models.push_back(gear("eq.high-pass", "High Pass", GearCategory::Equalizer, "Filter",
        "Remove subgrave e excesso de grave antes ou depois da saturação.",
        {module("HighPass", {{"frequency", 100.0f}})}));

    // O tone stack é passivo: com os knobs no meio ele tira ~8 dB na faixa
    // da guitarra (~11 dB perto de 1 kHz). Dentro de um ampli, o estágio de
    // ganho seguinte repõe isso; avulso, a receita precisa do mesmo
    // estágio, senão inserir o EQ derruba o volume da cadeia. 2,5x (+8 dB)
    // devolve o nível médio entre 100 Hz e 3 kHz com os knobs no meio.
    models.push_back(gear("eq.tone-stack", "3-Band Tone Stack", GearCategory::Equalizer, "Tone Stack",
        "Equalização passiva de três bandas baseada em circuito de amplificador.",
        {module("ToneStack", {{"bass", 0.5f}, {"mid", 0.5f}, {"treble", 0.5f}}),
         module("Gain", {{"gain", 2.5f}})}));
    models.back().controls = {control("Bass", 0, "bass", 0.0f, 1.0f),
                              control("Mid", 0, "mid", 0.0f, 1.0f),
                              control("Treble", 0, "treble", 0.0f, 1.0f),
                              control("Level", 1, "gain", 0.0f, 6.0f)};

    // O EQ de canal de uma mesa (ver StudioEQ.h): o acabamento depois do
    // cabinet e dos efeitos, como na mixagem.
    models.push_back(gear("eq.studio", "Studio EQ", GearCategory::Equalizer, "Mixing",
        "EQ de mesa de mixagem para o fim da cadeia: cortes de grave e agudo, prateleiras e três médios com frequência e largura ajustáveis.",
        {module("StudioEQ")}));
}

// Os marcadores de caminhos paralelos, para até três amps com as suas
// caixas, como no AmpliTube. Na GUI, inserir o Split já traz um caminho
// extra e o Merge; "Caminho" acrescenta o terceiro. Level e Phase de cada
// caminho saem automáticos dos parâmetros do ParallelMarker.
void addRouting(std::vector<GearModel>& models)
{
    models.push_back(gear("route.split", "Split", GearCategory::Routing, "Routing",
        "Divide o sinal em caminhos paralelos. O caminho A tem volume, polaridade e panorama L/R próprios.",
        {module("Split")}));

    models.push_back(gear("route.branch", "Caminho", GearCategory::Routing, "Routing",
        "Começa outro caminho, com volume, polaridade e panorama L/R próprios para o amp e cabinet.",
        {module("Branch")}));

    models.push_back(gear("route.merge", "Merge", GearCategory::Routing, "Routing",
        "Junta os caminhos paralelos: o que vem depois recebe a soma.",
        {module("Merge")}));
}

// Um knob por parâmetro do módulo, na faixa e com o rótulo do próprio
// Parameter. Constrói o módulo de verdade (via preset::apply) para ler
// essas faixas, em vez de copiá-las à mão para cá e deixá-las divergir.
std::vector<GearControl> controlsFromModule(const Preset::ModuleState& state)
{
    Preset single;
    single.modules = {state};

    ModuleChain chain;
    preset::apply(single, chain);

    std::vector<GearControl> result;
    const AudioModule& audioModule = chain.moduleAt(0);
    for (std::size_t p = 0; p < audioModule.parameterCount(); ++p)
    {
        const Parameter& parameter = audioModule.parameterAt(p);
        result.push_back(control(parameter.label(), 0, parameter.id(),
                                 parameter.minValue(), parameter.maxValue()));
    }
    return result;
}

// Chaves com posições nomeadas dos módulos da Série 05, e o Auto Pan sem
// os controles de disparo, que pouco servem na guitarra ao vivo.
void nameChoices(std::vector<GearModel>& models)
{
    const std::vector<std::tuple<std::string, std::string, std::vector<std::string>>> choices = {
        {"stomp.ring-modulator", "mode", {"Ring", "FM", "Resonator +", "Resonator −"}},
        {"stomp.ring-modulator", "source", {"LFO", "Envelope", "S&H"}},
        {"rack.frequency-shifter", "mode", {"Up", "Down", "Up & Down", "Stereo"}},
        {"rack.auto-pan", "shape", {"Sine", "Triangle", "Square", "Saw Up", "Saw Down", "Half Sine", "Steps"}},
        {"rack.auto-pan", "direction", {"L → R", "R → L"}},
        {"rack.auto-pan", "source", {"LFO", "Envelope"}},
        {"rack.channel-strip", "gate_on", {"Off", "On"}},
        {"rack.channel-strip", "comp_on", {"Off", "On"}},
        {"rack.channel-strip", "eq_on", {"Off", "On"}},
        {"rack.channel-strip", "eq_hpf_on", {"Off", "On"}},
    };
    for (GearModel& model : models)
    {
        if (model.id == "rack.auto-pan")
            std::erase_if(model.controls, [](const GearControl& c) {
                return c.parameterId == "trigger" || c.parameterId == "retrigger" || c.parameterId == "threshold"
                    || c.parameterId == "attack" || c.parameterId == "release";
            });
        if (model.id == "rack.frequency-shifter")
            std::erase_if(model.controls, [](const GearControl& c) { return c.parameterId == "voice"; });
        for (const auto& [id, parameter, names] : choices)
            if (model.id == id)
                for (GearControl& c : model.controls)
                    if (c.parameterId == parameter) c.choices = names;
    }
}

void addIronheart(std::vector<GearModel>& models)
{
    Preset defaults;
    defaults.modules = {module("IronheartPreamp"), module("IronheartMaster")};
    ModuleChain defaultChain;
    preset::apply(defaults, defaultChain);
    defaults = preset::capture("Ironheart", defaultChain);
    // O Reset do painel usa a receita, que precisa conter todos os padrões.
    const auto& preamp = defaults.modules[0];
    const auto& master = defaults.modules[1];
    auto controls = controlsFromModule(preamp);
    auto masterControls = controlsFromModule(master);
    for (auto& c : masterControls) c.moduleOffset = 1;
    controls.insert(controls.end(), masterControls.begin(), masterControls.end());
    for (auto& c : controls)
    {
        if (c.parameterId == "lead") c.choices = {"Cln/Rhy", "Lead"};
        else if (c.parameterId == "clean") c.choices = {"Rhythm", "Clean"};
        else if (c.parameterId == "play") c.choices = {"Standby", "Play"};
        else if (c.parameterId == "boostEnabled" || c.parameterId == "reverbEnabled"
                 || c.parameterId == "power" || c.parameterId.ends_with("Deep")
                 || c.parameterId.ends_with("Shift"))
            c.choices = {"Off", "On"};
    }
    models.push_back(gear("amp.ironheart-120", "Ironheart 120", GearCategory::Amp, "High Gain",
        "Inspirado no Laney IRT120H: Clean, Rhythm, Lead, Pre-Boost, EQ pull e master completo.",
        {preamp, master}));
    models.back().controls = controls;

    std::erase_if(controls, [](const GearControl& c) { return c.moduleOffset != 0; });
    models.push_back(gear("amp.ironheart-preamp", "Ironheart Preamp", GearCategory::Amp, "Preamp",
        "Somente o pre do IRT120H: combine com efeitos, outra potencia e uma IR.", {preamp}));
    models.back().controls = controls;

    // Seções separadas tornam o FX loop uma posição real na cadeia livre.
    auto tail = models[models.size() - 2].controls;
    std::erase_if(tail, [](const GearControl& c) { return c.moduleOffset != 1; });
    for (auto& c : tail) c.moduleOffset = 0;
    models.push_back(gear("rack.ironheart-master", "Ironheart Master", GearCategory::Rack, "Power Amp",
        "Reverb, potencia, Dynamics, Tone e Watts; use depois do pre e dos efeitos do loop.", {master}));
    models.back().controls = std::move(tail);
}

bool isWavFile(const std::filesystem::path& path)
{
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".wav";
}

// "4x12 Brit" -> "4x12-brit", para montar um id estável a partir do nome
// da pasta/arquivo.
std::string slug(const std::string& text)
{
    std::string result;
    for (unsigned char c : text)
    {
        if (std::isalnum(c))
            result += static_cast<char>(std::tolower(c));
        else if (!result.empty() && result.back() != '-')
            result += '-';
    }
    while (!result.empty() && result.back() == '-')
        result.pop_back();
    return result;
}
}

const char* gearCategoryName(GearCategory category)
{
    switch (category)
    {
    case GearCategory::Stomp: return "Stomp";
    case GearCategory::Amp: return "Amp";
    case GearCategory::Cabinet: return "Cabinet";
    case GearCategory::Rack: return "Rack";
    case GearCategory::Equalizer: return "EQ";
    case GearCategory::Routing: return "Routing";
    }
    return "?";
}

std::optional<std::size_t> GearLibrary::loopPoint(const GearModel& model)
{
    if (model.category != GearCategory::Amp) return std::nullopt;
    const auto& modules = model.modules;
    for (std::size_t k = 0; k < modules.size(); ++k)
        if (modules[k].type == "IronheartMaster") return k;
    for (std::size_t k = 0; k < modules.size(); ++k)
        if (modules[k].type == "PowerAmp") return k > 0 && modules[k - 1].type == "Gain" ? k - 1 : k;
    return std::nullopt;
}

bool GearLibrary::loopable(const GearModel& model)
{
    const bool effect = model.category == GearCategory::Stomp || model.category == GearCategory::Rack
        || model.category == GearCategory::Equalizer;
    return effect && std::none_of(model.modules.begin(), model.modules.end(), [](const auto& module) {
        return module.type == "PowerAmp" || module.type == "IronheartMaster" || module.type == "Cabinet"
            || module.type == "NamModel";
    });
}

const GearLibrary::BritVoicing* GearLibrary::britVoicing(std::string_view id)
{
    if (id == "amp.brit-plexi") return &kPlexiVoice;
    if (id == "amp.brit-800") return &kLeadVoice;
    if (id == "amp.brit-200") return &kMajorVoice;
    if (id == "amp.chime-30") return &kChimeVoice;
    if (id == "amp.modern-hi-gain") return &kModernVoice;
    if (id == "amp.tweed-59") return &kTweedVoice;
    return nullptr;
}

const GearLibrary::AmpToneRevision* GearLibrary::ampToneRevision(std::string_view id)
{
    if (id == "amp.brit-200") return &kMajorEq;
    if (id == "amp.brit-silver") return &kJubileeEq;
    if (id == "amp.modern-hi-gain") return &kRectifierEq;
    if (id == "amp.tweed-59") return &kTweedEq;
    if (id == "amp.brit-plexi") return &kPlexiEq;
    if (id == "amp.brit-800") return &kJcmEq;
    return nullptr;
}

const GearLibrary::AmpFeel* GearLibrary::ampFeel(std::string_view id)
{
    if (id == "amp.american-clean") return &kAmericanCleanFeel;
    if (id == "amp.tweed-59") return &kTweedFeel;
    if (id == "amp.brit-plexi") return &kPlexiFeel;
    if (id == "amp.chime-30") return &kChimeFeel;
    if (id == "amp.brit-800") return &kJcmFeel;
    if (id == "amp.modern-hi-gain") return &kModernFeel;
    if (id == "amp.brit-200") return &kMajorFeel;
    if (id == "amp.brit-silver") return &kJubileeFeel;
    return nullptr;
}

GearLibrary::GearLibrary()
{
    addStomps(m_models);
    addAmps(m_models);
    addIronheart(m_models);
    addRack(m_models);
    addEqualizers(m_models);
    addRouting(m_models);

    for (GearModel& model : m_models)
    {
        if (model.controls.empty() && model.modules.size() == 1)
            model.controls = controlsFromModule(model.modules[0]);
    }
    nameChoices(m_models);
}

std::size_t GearLibrary::scanNamModels(const std::string& directory)
{
    namespace fs = std::filesystem;

    std::erase_if(m_models, [](const GearModel& model) {
        return model.id.rfind("amp.nam-file.", 0) == 0;
    });

    std::error_code error;
    if (!fs::is_directory(directory, error))
        return 0;

    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(directory, error))
    {
        if (!entry.is_regular_file())
            continue;
        std::string extension = entry.path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (extension == ".nam")
            paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());

    for (const fs::path& path : paths)
    {
        Preset::ModuleState state = module("NamModel");
        state.modelPath = path.string();
        GearModel model = gear("amp.nam-file." + slug(path.stem().string()),
                               path.stem().string(), GearCategory::Amp, "Neural",
                               "Captura NAM: " + path.filename().string(), {state});
        model.controls = {control("Input", 0, "input", -24.0f, 24.0f),
                          control("Output", 0, "output", -24.0f, 24.0f)};
        m_models.push_back(std::move(model));
    }
    return paths.size();
}

std::size_t GearLibrary::scanImpulseResponses(const std::string& directory)
{
    namespace fs = std::filesystem;

    std::erase_if(m_models, [](const GearModel& model) {
        return model.category == GearCategory::Cabinet;
    });

    std::error_code error;
    if (!fs::is_directory(directory, error))
        return 0;

    // Ordenado por caminho: directory_iterator não garante ordem, e o
    // navegador não deveria embaralhar a lista a cada execução.
    std::vector<fs::path> cabinetDirs;
    for (const auto& entry : fs::directory_iterator(directory, error))
    {
        if (entry.is_directory())
            cabinetDirs.push_back(entry.path());
    }
    std::sort(cabinetDirs.begin(), cabinetDirs.end());

    std::size_t found = 0;
    for (const fs::path& cabinetDir : cabinetDirs)
    {
        std::vector<fs::path> irFiles;
        for (const auto& entry : fs::directory_iterator(cabinetDir, error))
        {
            if (entry.is_regular_file() && isWavFile(entry.path()))
                irFiles.push_back(entry.path());
        }
        std::sort(irFiles.begin(), irFiles.end());

        const std::string cabinetName = cabinetDir.filename().string();
        for (const fs::path& irFile : irFiles)
        {
            const std::string microphone = irFile.stem().string();

            Preset::ModuleState cabinet = module("Cabinet", {{"mix", 1.0f}});
            cabinet.irPath = irFile.string();

            GearModel model = gear("cab." + slug(cabinetName) + "." + slug(microphone),
                                   cabinetName, GearCategory::Cabinet, "Cabinet",
                                   "Impulse response: " + irFile.filename().string(),
                                   {cabinet});
            model.microphone = microphone;

            // Sem controlsFromModule(): isso carregaria a IR do disco só
            // para descobrir a faixa do mix, que já se sabe ser 0..1.
            model.controls = cabinetControls();

            m_models.push_back(std::move(model));
            ++found;
        }
    }

    return found;
}

std::vector<GearControl> GearLibrary::cabinetControls()
{
    std::vector<GearControl> result = {control("Mix", 0, "mix", 0.0f, 1.0f),
                                       control("Mic B", 0, "blend", 0.0f, 1.0f),
                                       control("Atraso B", 0, "offset", -micblend::kMaxOffsetMs, micblend::kMaxOffsetMs),
                                       control("Fase B", 0, "invert", 0.0f, 1.0f)};
    result.back().choices = {"Normal", "Invertida"};
    return result;
}

bool GearLibrary::isSecondMicControl(const std::string& parameterId)
{
    return parameterId == "blend" || parameterId == "offset" || parameterId == "invert";
}

const std::vector<GearModel>& GearLibrary::models() const
{
    return m_models;
}

std::vector<const GearModel*> GearLibrary::modelsIn(GearCategory category) const
{
    std::vector<const GearModel*> result;
    for (const GearModel& model : m_models)
    {
        if (model.category == category && !model.hidden)
            result.push_back(&model);
    }
    return result;
}

const GearModel* GearLibrary::find(const std::string& id) const
{
    for (const GearModel& model : m_models)
    {
        if (model.id == id)
            return &model;
    }
    return nullptr;
}

std::vector<const GearModel*> GearLibrary::rigModels(const Rig& rig) const
{
    std::vector<const GearModel*> result;

    for (const std::string& id : rig.stomps)
        result.push_back(&require(id, GearCategory::Stomp));

    if (!rig.amp.empty())
        result.push_back(&require(rig.amp, GearCategory::Amp));

    if (!rig.cabinet.empty())
        result.push_back(&require(rig.cabinet, GearCategory::Cabinet));

    for (const std::string& id : rig.rack)
        result.push_back(&require(id, GearCategory::Rack));

    return result;
}

Preset GearLibrary::buildPreset(const Rig& rig, const std::string& name) const
{
    Preset result;
    result.name = name;

    for (const GearModel* model : rigModels(rig))
        result.modules.insert(result.modules.end(), model->modules.begin(), model->modules.end());

    result.modules.push_back(module("Limiter"));
    return result;
}

Preset GearLibrary::buildSignalChain(const std::vector<std::string>& equipmentIds,
                                     const std::string& name) const
{
    Preset result;
    result.name = name;

    for (const std::string& id : equipmentIds)
    {
        const GearModel* model = find(id);
        if (model == nullptr)
            throw std::runtime_error("equipamento desconhecido: " + id);

        result.modules.insert(result.modules.end(), model->modules.begin(), model->modules.end());
        result.chainItems.push_back({model->id, model->modules.size()});
    }

    return result;
}

namespace
{
// Dois caminhos de IR apontam para o mesmo arquivo? Compara a forma
// normalizada, porque um preset salvo no Windows guarda "irs\X\y.wav" e o
// scan pode montar "irs/X\y.wav" — mesmo arquivo, texto diferente.
bool samePath(const std::string& a, const std::string& b)
{
    std::filesystem::path left = std::filesystem::path(a).lexically_normal();
    std::filesystem::path right = std::filesystem::path(b).lexically_normal();
    return left.make_preferred() == right.make_preferred();
}

// A receita cabe em modules a partir de `at`, com os mesmos tipos na mesma
// ordem (e o mesmo arquivo externo, quando houver)?
bool recipeFitsAt(const std::vector<Preset::ModuleState>& recipe,
                  const std::vector<Preset::ModuleState>& modules, std::size_t at)
{
    if (recipe.empty() || at + recipe.size() > modules.size())
        return false;

    for (std::size_t i = 0; i < recipe.size(); ++i)
    {
        const Preset::ModuleState& expected = recipe[i];
        const Preset::ModuleState& actual = modules[at + i];

        if (expected.type != actual.type)
            return false;

        if (!expected.irPath.empty() && !samePath(expected.irPath, actual.irPath))
            return false;
        if (!expected.modelPath.empty() && !samePath(expected.modelPath, actual.modelPath))
            return false;
    }
    return true;
}

// O quanto os valores salvos se afastaram da receita — desempata receitas
// de mesma estrutura (ver GearLibrary::inferRig()). Distância, não "quantos
// ficaram iguais": quem salvou depois de girar TODOS os knobs não deixou
// nenhum igual, mas continua mais perto da receita de onde partiu. Cada
// diferença é relativa ao tamanho do valor, para uma frequência em hertz
// não pesar mais que um mix de 0 a 1.
float recipeDistance(const std::vector<Preset::ModuleState>& recipe,
                     const std::vector<Preset::ModuleState>& modules, std::size_t at)
{
    float distance = 0.0f;
    for (std::size_t i = 0; i < recipe.size(); ++i)
    {
        for (const auto& [id, value] : recipe[i].parameters)
        {
            for (const auto& [savedId, savedValue] : modules[at + i].parameters)
            {
                if (savedId == id)
                    distance += std::fabs(savedValue - value) / std::max(1.0f, std::fabs(value));
            }
        }
    }
    return distance;
}

// Em que ponto da ordem stomp -> amp -> cab -> rack a busca está. Cada
// estágio só aceita equipamentos dele em diante: um stomp depois do amp não
// é um rig que a GearLibrary monta.
enum class RigStage
{
    Stomps,
    AfterAmp,
    AfterCabinet,
    Rack
};

bool parseRig(const std::vector<GearModel>& catalog, const std::vector<Preset::ModuleState>& modules,
              std::size_t position, RigStage stage, Rig& rig)
{
    // O fim de todo rig é o Limiter que buildPreset() acrescenta.
    if (position + 1 == modules.size() && modules[position].type == "Limiter")
        return true;

    struct Candidate
    {
        const GearModel* model;
        RigStage next;
        float distance;
    };
    std::vector<Candidate> candidates;

    for (const GearModel& model : catalog)
    {
        if (model.hidden) continue;
        RigStage next = stage;
        switch (model.category)
        {
        case GearCategory::Stomp:
            if (stage != RigStage::Stomps) continue;
            next = RigStage::Stomps;
            break;
        case GearCategory::Amp:
            if (stage != RigStage::Stomps) continue;
            next = RigStage::AfterAmp;
            break;
        case GearCategory::Cabinet:
            if (stage == RigStage::AfterCabinet || stage == RigStage::Rack) continue;
            next = RigStage::AfterCabinet;
            break;
        case GearCategory::Rack:
            next = RigStage::Rack;
            break;
        case GearCategory::Equalizer:
        case GearCategory::Routing:
            // O Rig legado não tinha EQ livre nem caminhos paralelos.
            // Presets novos usam Preset::chainItems e não passam por esta
            // inferência.
            continue;
        }

        if (recipeFitsAt(model.modules, modules, position))
            candidates.push_back({&model, next, recipeDistance(model.modules, modules, position)});
    }

    // Mais parecida primeiro; empate fica na ordem do catálogo.
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });

    for (const Candidate& candidate : candidates)
    {
        const GearModel& model = *candidate.model;

        switch (model.category)
        {
        case GearCategory::Stomp: rig.stomps.push_back(model.id); break;
        case GearCategory::Amp: rig.amp = model.id; break;
        case GearCategory::Cabinet: rig.cabinet = model.id; break;
        case GearCategory::Rack: rig.rack.push_back(model.id); break;
        case GearCategory::Equalizer: break;
        case GearCategory::Routing: break;
        }

        if (parseRig(catalog, modules, position + model.modules.size(), candidate.next, rig))
            return true;

        // Não fechou mais adiante — desfaz e tenta a próxima.
        switch (model.category)
        {
        case GearCategory::Stomp: rig.stomps.pop_back(); break;
        case GearCategory::Amp: rig.amp.clear(); break;
        case GearCategory::Cabinet: rig.cabinet.clear(); break;
        case GearCategory::Rack: rig.rack.pop_back(); break;
        case GearCategory::Equalizer: break;
        case GearCategory::Routing: break;
        }
    }

    return false;
}
}

bool GearLibrary::matchesRig(const Preset& preset, const Rig& rig) const
{
    Preset built;
    try
    {
        built = buildPreset(rig, preset.name);
    }
    catch (const std::exception&)
    {
        return false;
    }

    return built.modules.size() == preset.modules.size()
        && recipeFitsAt(built.modules, preset.modules, 0);
}

bool GearLibrary::inferRig(const Preset& preset, Rig& rig) const
{
    Rig found;
    if (!parseRig(m_models, preset.modules, 0, RigStage::Stomps, found) || found.empty())
        return false;

    rig = found;
    return true;
}

const GearModel& GearLibrary::require(const std::string& id, GearCategory expected) const
{
    const GearModel* model = find(id);
    if (model == nullptr)
        throw std::runtime_error("equipamento desconhecido: " + id);

    if (model->category != expected)
    {
        throw std::runtime_error("equipamento " + id + " e um " + gearCategoryName(model->category)
                                 + ", nao um " + gearCategoryName(expected));
    }

    return *model;
}
