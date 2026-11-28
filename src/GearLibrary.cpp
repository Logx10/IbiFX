#include "GearLibrary.h"

#include "ModuleChain.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <utility>

namespace
{
using ParameterList = std::vector<std::pair<std::string, float>>;

Preset::ModuleState module(const std::string& type, ParameterList parameters = {})
{
    Preset::ModuleState state;
    state.type = type;
    state.parameters = std::move(parameters);
    return state;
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
        "Corta o chiado entre as notas. Vai antes de qualquer ganho.",
        {module("NoiseGate", {{"threshold", 0.005f}, {"release", 0.15f}})}));
    // A faixa total do parâmetro vai até 0.3 para casos extremos, mas esse
    // painel concentra o knob nos níveis baixos usados por uma DI passiva.
    models.back().controls = {control("Threshold", 0, "threshold", 0.0f, 0.05f),
                              control("Release", 0, "release", 0.01f, 1.0f)};

    // No espírito do Dyna Comp: dois knobs só. Sensitivity é ganho ANTES do
    // compressor — quanto mais sinal entra, mais passa do threshold e mais
    // o pedal espreme, como no circuito original. Threshold, ratio, attack
    // e release ficam fixos (compressão forte, soltando devagar). Output é
    // o ganho depois, porque o Compressor não repõe o volume que tira: sem
    // ele, ligar o pedal derrubava a cadeia. 3x devolve o nível de uma
    // palhetada forte (-12 dBFS) com a Sensitivity no padrão.
    models.push_back(gear("stomp.orange-squeeze", "Orange Squeeze", GearCategory::Stomp, "Dynamics",
        "Compressor de pedal: nivela a palhetada e alonga o sustain.",
        {module("Gain", {{"gain", 2.0f}}),
         module("Compressor", {{"threshold", -24.0f}, {"ratio", 8.0f},
                               {"attack", 0.004f}, {"release", 0.3f}}),
         module("Gain", {{"gain", 3.0f}})}));
    models.back().controls = {control("Sensitivity", 0, "gain", 1.0f, 6.0f),
                              control("Output", 2, "gain", 0.0f, 8.0f)};

    // Compressor de metal, para ir antes de um ampli high gain. Difere do
    // Orange Squeeze em três pontos: ataque no mínimo (1 ms), para pegar a
    // palhetada em vez de deixá-la passar; release curto, para soltar entre
    // um chug e outro de um riff rápido em vez de afundar o próximo; e ratio
    // alto, que deixa os palm mutes e as notas abertas no mesmo volume. O
    // Blend (mix do Compressor) devolve parte do sinal seco: sem ele, o
    // ataque rápido apagaria a definição da palhetada. Pouco seco já basta:
    // com 22 dB de redução numa palhetada forte, 10% de seco é quase tanto
    // volume quanto os 90% comprimidos — em 0.8 a palhetada forte já
    // passava 4 dB da entrada e a nivelação caía para 7 dB.
    models.push_back(gear("stomp.iron-clamp", "Iron Clamp", GearCategory::Stomp, "Dynamics",
        "Compressor de metal: ataque rápido e ratio alto para riffs tight, com Blend para manter a palhetada.",
        {module("Gain", {{"gain", 2.0f}}),
         module("Compressor", {{"threshold", -30.0f}, {"ratio", 12.0f},
                               {"attack", 0.001f}, {"release", 0.08f}, {"mix", 0.9f}}),
         module("Gain", {{"gain", 3.0f}})}));
    models.back().controls = {control("Sensitivity", 0, "gain", 1.0f, 6.0f),
                              control("Blend", 1, "mix", 0.0f, 1.0f),
                              control("Output", 2, "gain", 0.0f, 8.0f)};

    models.push_back(gear("stomp.clean-boost", "Clean Boost", GearCategory::Stomp, "Boost",
        "Só volume, sem distorção — empurra o ampli para saturar mais.",
        {module("Gain", {{"gain", 2.0f}})}));

    // Bias zero centraliza a curva. Usar o mesmo módulo mantém o filtro DC
    // e o oversampling iguais nos dois modelos para a comparação.
    const auto addScreamer = [&models](const char* id, const char* name,
                                     const char* description, float bias) {
        models.push_back(gear(id, name, GearCategory::Stomp, "Overdrive", description,
            {module("HighPass", {{"frequency", 400.0f}}),
             module("AsymmetricClipper", {{"drive", 4.0f}, {"bias", bias}}),
             module("LowPass", {{"frequency", 3000.0f}}),
             module("Gain", {{"gain", 1.2f}})}));
        models.back().controls = {control("Drive", 1, "drive", 0.5f, 12.0f),
                                  control("Tone", 2, "frequency", 500.0f, 8000.0f),
                                  control("Low Cut", 0, "frequency", 100.0f, 900.0f),
                                  control("Level", 3, "gain", 0.0f, 3.0f)};
    };
    addScreamer("stomp.green-screamer", "Green Screamer",
        "Overdrive de médio saliente: corta o grave antes de clipar, assimétrico.", 0.15f);
    addScreamer("stomp.green-screamer-symmetric", "Green Screamer Simétrico",
        "Variante de médios salientes com clipagem suave simétrica.", 0.0f);

    models.push_back(gear("stomp.green-screamer-808", "Green Screamer 808 (Tone simples)", GearCategory::Stomp, "Overdrive",
        "Versão com passa-baixa ajustável para comparação e presets anteriores.",
        {module("HighPass", {{"frequency", 20.0f}}),
         module("ScreamerDrive", {{"drive", 0.25f}}),
         module("LowPass", {{"frequency", 3000.0f}}),
         module("Gain", {{"gain", 1.2f}})}));
    models.back().controls = {control("Drive", 1, "drive", 0.0f, 1.0f),
                              control("Tone", 2, "frequency", 500.0f, 8000.0f),
                              control("Level", 3, "gain", 0.0f, 3.0f)};

    models.push_back(gear("stomp.green-screamer-808-circuit", "Green Screamer 808", GearCategory::Stomp, "Overdrive",
        "Overdrive com clipagem suave e Tone baseado na rede ativa do circuito.",
        {module("HighPass", {{"frequency", 20.0f}}),
         module("ScreamerDrive", {{"drive", 0.25f}}),
         module("ScreamerTone", {{"tone", 0.5f}}),
         module("Gain", {{"gain", 1.2f}})}));
    models.back().controls = {control("Drive", 1, "drive", 0.0f, 1.0f),
                              control("Tone", 2, "tone", 0.0f, 1.0f),
                              control("Level", 3, "gain", 0.0f, 3.0f)};

    models.push_back(gear("stomp.yellow-drive", "Yellow Drive", GearCategory::Stomp, "Overdrive",
        "Overdrive transparente e simétrico, de faixa cheia.",
        {module("SoftClipper", {{"drive", 3.0f}}),
         module("Gain", {{"gain", 1.0f}})}));
    models.back().controls = {control("Drive", 0, "drive", 0.5f, 10.0f),
                              control("Level", 1, "gain", 0.0f, 2.5f)};

    // O Filter é o knob homônimo do pedal rato real: passa-baixa depois da
    // clipagem dura — que é a que mais gera harmônico agudo de todas.
    models.push_back(gear("stomp.black-rodent", "Black Rodent", GearCategory::Stomp, "Distortion",
        "Distorção de clipagem dura, áspera e agressiva.",
        {module("HighPass", {{"frequency", 150.0f}}),
         module("Gain", {{"gain", 4.0f}}),
         module("Clipper", {{"threshold", 0.4f}}),
         module("LowPass", {{"frequency", 2200.0f}}),
         module("Gain", {{"gain", 2.0f}})}));
    models.back().controls = {control("Distortion", 1, "gain", 1.0f, 8.0f),
                              control("Filter", 3, "frequency", 400.0f, 8000.0f),
                              control("Low Cut", 0, "frequency", 40.0f, 600.0f),
                              control("Level", 4, "gain", 0.0f, 4.0f)};

    // Na tanh deslocada, drive*bias define o ponto de repouso. Até 1,2
    // mantém inclinação disponível para notas fracas em todo o curso.
    models.push_back(gear("stomp.round-fuzz", "Round Fuzz", GearCategory::Stomp, "Fuzz",
        "Fuzz de transistor: ganho enorme e assimetria forte, quase onda quadrada.",
        {module("Gain", {{"gain", 6.0f}}),
         module("AsymmetricClipper", {{"drive", 8.0f}, {"bias", 0.10f}})}));
    models.back().controls = {control("Fuzz", 0, "gain", 1.0f, 8.0f),
                              control("Bias", 1, "bias", 0.0f, 0.15f)};

    // --- O rig do John Frusciante ---
    // Os pedais que aparecem nos boards dele de Blood Sugar a Stadium
    // Arcadium. Os números de frequência vêm de medições publicadas de cada
    // circuito — ver docs/assets-equipamentos.md. O wah, o phaser e o
    // flanger usam os módulos Wah, Phaser e Flanger, cada um com os números
    // do pedal dele no header.

    // No espírito do DS-2 Turbo Distortion, a distorção que está em todas
    // as fases dele. Clipagem dura (diodos) depois do ganho, como o DS-1.
    // O knob Turbo é o modo II medido: +10 dB estreitos perto de 900 Hz
    // (a banda de 800 do GraphicEQ) — em 0 é o modo I, em 10 o modo II. O
    // corte de ~10 dB em 2,5 kHz que acompanha o modo II e o agudo mais
    // contido que o do DS-1 ficam fixos no mesmo EQ; o Tone mexe no 6,4k.
    models.push_back(gear("stomp.orange-turbo", "Orange Turbo", GearCategory::Stomp, "Distortion",
        "Distorção de solo com modo Turbo: médio saliente em 900 Hz que faz a nota furar a mistura.",
        {module("HighPass", {{"frequency", 100.0f}}),
         module("Gain", {{"gain", 6.0f}}),
         module("Clipper", {{"threshold", 0.25f}}),
         module("GraphicEQ", {{"band800", 10.0f}, {"band3200", -8.0f}, {"band6400", -8.0f}}),
         module("Gain", {{"gain", 0.5f}})}));
    models.back().controls = {control("Dist", 1, "gain", 1.0f, 8.0f),
                              control("Tone", 3, "band6400", -15.0f, 6.0f),
                              control("Level", 4, "gain", 0.0f, 3.0f),
                              control("Turbo", 3, "band800", 0.0f, 10.0f)};

    // No espírito do Big Muff russo ("Green Russian") do board de
    // Californication. Dois estágios de clipagem suave em cascata — o
    // sustain enorme vem daí —, com o agudo aparado entre eles como os
    // capacitores Miller do circuito fazem (~1,2 kHz). Depois, o corte de
    // médios do tone stack em 1 kHz, mais raso que o dos Muffs americanos
    // (~6 dB contra ~13 dB), e o grave cheio característico da versão russa.
    models.push_back(gear("stomp.green-siberian", "Green Siberian", GearCategory::Stomp, "Fuzz",
        "Fuzz de sustain longo e grave gordo, com médio levemente cavado.",
        {module("Gain", {{"gain", 3.0f}}),
         module("SoftClipper", {{"drive", 4.0f}}),
         module("GraphicEQ", {{"band3200", -6.0f}, {"band6400", -12.0f}}),
         module("SoftClipper", {{"drive", 3.0f}}),
         module("GraphicEQ", {{"band400", -3.0f}, {"band800", -6.0f},
                              {"band1600", -4.0f}, {"band3200", -4.0f}, {"band6400", -12.0f}}),
         module("Gain", {{"gain", 0.3f}})}));
    // O Volume dosa a saída do fuzz. Com o EQ aberto, ganho 3 levava
    // a saída do pedal avulso muito acima da escala do dispositivo.
    models.back().controls = {control("Sustain", 0, "gain", 1.0f, 8.0f),
                              control("Tone", 4, "band3200", -15.0f, 8.0f),
                              control("Volume", 5, "gain", 0.0f, 0.50f)};

    // No espírito do Fuzzrite do board de Stadium Arcadium. Dois estágios
    // de transistor com o Depth misturando as saídas — fora de fase, então
    // a mistura cancela parte da fundamental e sobram os harmônicos: o som
    // fino, rasgado, "de mosquito". Aqui: o capacitor pequeno de entrada
    // (HighPass alto), clipagem assimétrica e Depth no ganho dessa curva.
    // O bias é pequeno para que drive*bias fique até 1,2 no Depth máximo.
    models.push_back(gear("stomp.bakersfield-fuzz", "Bakersfield Fuzz", GearCategory::Stomp, "Fuzz",
        "Fuzz dos anos 60, fino e rasgado: mais rosnado que saturado.",
        {module("HighPass", {{"frequency", 300.0f}}),
         module("Gain", {{"gain", 3.0f}}),
         module("AsymmetricClipper", {{"drive", 8.0f}, {"bias", 0.04f}}),
         module("GraphicEQ", {{"band1600", 3.0f}, {"band3200", 2.0f}}),
         module("Gain", {{"gain", 0.24f}})}));
    models.back().controls = {control("Depth", 2, "drive", 1.0f, 30.0f),
                              control("Volume", 4, "gain", 0.0f, 0.65f)};

    // No espírito do Ibanez WH-10, o wah dele desde o fim dos anos 80:
    // 350 Hz a 2,2 kHz, pico largo de filtro com amplificador operacional
    // (Q 3), não o pico espetado do indutor de um Cry Baby. Um módulo só:
    // o painel (Pedal, Resonance) sai das faixas do próprio Wah.
    models.push_back(gear("stomp.chrome-wah", "Chrome Wah", GearCategory::Stomp, "Filter",
        "Wah de pico largo e quente, menos espetado que o clássico de indutor.",
        {module("Wah", {{"position", 0.5f}, {"resonance", 3.0f}})}));

    // No espírito do MXR Phase 90 "script" (sem realimentação), do board
    // de Californication: quatro all-pass, dois vales. Feedback em ~0,4
    // vira o "block logo", mais ressonante.
    models.push_back(gear("stomp.orange-swirl", "Orange Swirl", GearCategory::Stomp, "Modulation",
        "Phaser de quatro estágios, um knob só: o rodamoinho clássico dos anos 70.",
        {module("Phaser", {{"rate", 0.5f}, {"feedback", 0.0f}})}));

    // No espírito do Electric Mistress (Stadium Arcadium, o brilho
    // "líquido" de Snow): flanger de pente curto com realimentação. Rate,
    // Range e Color são os três knobs do original.
    models.push_back(gear("stomp.silver-siren", "Silver Siren", GearCategory::Stomp, "Modulation",
        "Flanger de pente varrendo devagar, metálico e líquido.",
        {module("Flanger", {{"rate", 0.3f}, {"range", 0.7f}, {"color", 0.5f}})}));

    // No espírito do CE-1 Chorus Ensemble (Californication, Stadium
    // Arcadium): chorus lento e largo, metade seco metade molhado — o modo
    // chorus do original sai mono com a mistura fixa em 50%.
    models.push_back(gear("stomp.ensemble-chorus", "Ensemble Chorus", GearCategory::Stomp, "Modulation",
        "Chorus lento e largo dos anos 70, para limpos com brilho.",
        {module("Chorus", {{"rate", 0.5f}, {"depth", 0.65f}, {"mix", 0.5f}})}));

    // No espírito do Holy Grail (By the Way, Stadium Arcadium) no modo hall:
    // cauda longa e escura, por baixo do som.
    models.push_back(gear("stomp.chapel-reverb", "Chapel Reverb", GearCategory::Stomp, "Reverb",
        "Reverb de pedal com cauda longa e escura, no modo hall.",
        {module("Reverb", {{"decay", 0.8f}, {"damping", 0.45f}, {"mix", 0.3f}})}));

    // Um módulo só: os oito knobs (sete bandas + Level) saem automáticos das
    // faixas do próprio GraphicEQ. Tudo em 0 dB é o pedal flat.
    models.push_back(gear("stomp.seven-band", "Seven Band EQ", GearCategory::Stomp, "EQ",
        "EQ gráfico de 7 bandas, 100 Hz a 6,4 kHz: esculpe o médio antes ou depois do ampli.",
        {module("GraphicEQ")}));

    // Um módulo só: o painel (Rate, Depth, Mix) sai automático das faixas
    // do próprio Chorus — ver o construtor de GearLibrary.
    models.push_back(gear("stomp.blue-chorus", "Blue Chorus", GearCategory::Stomp, "Modulation",
        "Chorus clássico dos anos 80: uma cópia levemente desafinada que ondula junto com o som.",
        {module("Chorus", {{"rate", 0.8f}, {"depth", 0.5f}, {"mix", 0.5f}})}));

    models.push_back(gear("stomp.rotovibe", "Rotovibe", GearCategory::Stomp, "Modulation",
        "Vibe de quatro estágios: prancha controla a velocidade; alterna Chorus e Vibrato.",
        {module("Rotovibe", {{"position", 0.35f}, {"intensity", 0.7f}, {"mode", 0.0f}})}));

    models.push_back(gear("stomp.analog-echo", "Analog Echo", GearCategory::Stomp, "Delay",
        "Delay de pedal escuro e curto para base e solos.",
        {module("Delay", {{"time", 0.32f}, {"feedback", 0.38f}, {"mix", 0.28f}})}));

    models.push_back(gear("stomp.spring-room", "Spring Room", GearCategory::Stomp, "Reverb",
        "Ambiência curta inspirada em reverb de mola de amplificador.",
        {module("Reverb", {{"decay", 0.45f}, {"damping", 0.72f}, {"mix", 0.22f}})}));
}

// Os amplis: a MESMA estrutura (filtro de entrada -> ganho -> Preamp ->
// ToneStack -> volume -> PowerAmp), com valores diferentes. O que separa um
// "limpo americano" de um "high gain moderno" é quanto ganho entra no
// Preamp, onde o ToneStack está girado e quanto o PowerAmp respira (sag).
//
// O bias do Preamp (ver "O BIAS" em Preamp.h) segue o caráter de cada um:
// um limpo quase simétrico, um Tweed rico em 2º harmônico (é o "quente"
// dele), os Brit no meio, e o hi-gain moderno mais simétrico de novo —
// ganho alto com muito harmônico par embola, o aperto dele vem dos ímpares.
void addAmps(std::vector<GearModel>& models)
{
    models.push_back(gear("amp.american-clean", "American Clean", GearCategory::Amp, "Clean",
        "Limpo cristalino com agudo brilhante e muito headroom.",
        {module("HighPass", {{"frequency", 70.0f}}),
         module("Gain", {{"gain", 2.0f}}),
         module("Preamp", {{"drive", 0.8f}, {"interstage", 11000.0f}, {"bias", 0.04f}}),
         module("ToneStack", {{"bass", 0.6f}, {"mid", 0.35f}, {"treble", 0.7f}, {"circuit", 2.0f}}),
         module("Gain", {{"gain", 3.0f}}),
         module("PowerAmp", {{"drive", 0.8f}, {"sag", 0.1f}}),
         module("Gain", {{"gain", 1.0f}})}));

    // O ToneStack do IbiFX É o do '59 Bassman (ver ToneStack.h) — este é o
    // modelo mais fiel ao circuito que a gente simula.
    models.push_back(gear("amp.tweed-59", "Tweed '59", GearCategory::Amp, "Crunch",
        "Crunch quente e comprimido que 'respira' com a palhetada (muito sag).",
        {module("HighPass", {{"frequency", 80.0f}}),
         module("Gain", {{"gain", 1.5f}}),
         module("Preamp", {{"drive", 1.2f}, {"interstage", 6000.0f}, {"bias", 0.12f}}),
         module("ToneStack", {{"bass", 0.5f}, {"mid", 0.6f}, {"treble", 0.55f}, {"circuit", 0.0f}}),
         module("Gain", {{"gain", 2.5f}}),
         module("PowerAmp", {{"drive", 2.0f}, {"sag", 0.7f}}),
         module("Gain", {{"gain", 0.27f}})}));

    models.push_back(gear("amp.brit-plexi", "Brit Plexi", GearCategory::Amp, "Crunch",
        "Crunch clássico de rock dos anos 60/70, aberto e com o power amp trabalhando.",
        {module("HighPass", {{"frequency", 100.0f}}),
         module("Gain", {{"gain", 1.5f}}),
         module("Preamp", {{"drive", 1.3f}, {"interstage", 9000.0f}, {"bias", 0.08f}, {"stage2", 0.8f}, {"stage3", 0.65f}}),
         module("ToneStack", {{"bass", 0.45f}, {"mid", 0.7f}, {"treble", 0.6f}, {"circuit", 1.0f}}),
         module("Gain", {{"gain", 3.5f}}),
         module("PowerAmp", {{"drive", 2.2f}, {"sag", 0.5f}, {"presence", 0.5f}}),
         module("Gain", {{"gain", 0.28f}})}));

    models.push_back(gear("amp.brit-800", "Brit 800", GearCategory::Amp, "High Gain",
        "Hard rock dos anos 80: médio para frente, grave apertado.",
        {module("HighPass", {{"frequency", 120.0f}}),
         module("Gain", {{"gain", 2.0f}}),
         module("Preamp", {{"drive", 1.9f}, {"interstage", 7500.0f}, {"bias", 0.07f}, {"stage2", 0.9f}, {"stage3", 0.85f}}),
         module("ToneStack", {{"bass", 0.45f}, {"mid", 0.75f}, {"treble", 0.6f}, {"circuit", 1.0f}}),
         module("Gain", {{"gain", 2.5f}}),
         module("PowerAmp", {{"drive", 1.5f}, {"sag", 0.3f}, {"presence", 0.5f}}),
         module("Gain", {{"gain", 0.22f}})}));

    models.push_back(gear("amp.modern-hi-gain", "Modern Hi-Gain", GearCategory::Amp, "High Gain",
        "Metal moderno: saturação densa, médio cavado, grave firme.",
        {module("HighPass", {{"frequency", 140.0f}}),
         module("Gain", {{"gain", 1.2f}}),
         module("Preamp", {{"drive", 2.4f}, {"interstage", 6500.0f}, {"bias", 0.05f}, {"stage2", 0.95f}, {"stage3", 0.9f}}),
         module("ToneStack", {{"bass", 0.65f}, {"mid", 0.3f}, {"treble", 0.65f}, {"circuit", 1.0f}}),
         module("Gain", {{"gain", 2.5f}}),
         module("PowerAmp", {{"drive", 1.2f}, {"sag", 0.2f}}),
         module("Gain", {{"gain", 0.22f}})}));

    // --- Os dois Marshall do John Frusciante ---
    // De Californication a Stadium Arcadium ele dividia a guitarra entre
    // os dois, cada um no seu par de 4x12: o Major para o corpo limpo e
    // largo, o Silver Jubilee para a sujeira.

    // No espírito do Major 200 W: o circuito de um Plexi com muito mais
    // headroom (válvulas KT88 e um transformador enorme). Pouco ganho de
    // preamp, power amp folgado e quase sem sag — limpo alto e firme, que
    // só abre quando a guitarra (ou um DS-2) empurra. Master calibrado para
    // a palhetada média sair no nível do American Clean (~-11 dBFS).
    models.push_back(gear("amp.brit-200", "Brit 200", GearCategory::Amp, "Clean",
        "Plexi de 200 W: limpo grande e firme, quebra só quando empurrado.",
        {module("HighPass", {{"frequency", 90.0f}}),
         module("Gain", {{"gain", 1.5f}}),
         module("Preamp", {{"drive", 1.0f}, {"interstage", 10000.0f}}),
         module("ToneStack", {{"bass", 0.4f}, {"mid", 0.6f}, {"treble", 0.65f}}),
         module("Gain", {{"gain", 2.0f}}),
         module("PowerAmp", {{"drive", 0.8f}, {"sag", 0.15f}, {"presence", 0.4f}}),
         module("Gain", {{"gain", 1.1f}})}));

    // No espírito do Silver Jubilee: três estágios de pré, mais uma curva
    // assimétrica antes do EQ. É uma aproximação de caráter, não a solução
    // elétrica da rede de diodos. A receita atual usa o ToneStack padrão
    // (Bassman), sem modelar os modos Clean/Rhythm Clip/Lead do hardware.
    // Preservamos esse voicing como referência de escuta aprovada pelo usuário.
    models.push_back(gear("amp.brit-silver", "Brit Silver", GearCategory::Amp, "Crunch",
        "Crunch denso de clipagem por LED: médio comprimido e agressivo, mais escuro que o 800.",
        {module("HighPass", {{"frequency", 100.0f}}),
         module("Gain", {{"gain", 2.0f}}),
         module("Preamp", {{"drive", 1.6f}, {"interstage", 8000.0f}}),
         module("AsymmetricClipper", {{"drive", 3.0f}, {"bias", 0.25f}}),
         module("ToneStack", {{"bass", 0.5f}, {"mid", 0.65f}, {"treble", 0.55f}}),
         module("Gain", {{"gain", 2.0f}}),
         module("PowerAmp", {{"drive", 1.5f}, {"sag", 0.3f}, {"presence", 0.5f}}),
         module("Gain", {{"gain", 0.26f}})}));

    // Todos os amplis têm o mesmo painel — como o de um ampli real: Gain,
    // Bass, Middle, Treble, Sag, Power Master e Output. Os knobs acham o módulo pelo TIPO
    // (o Preamp, o ToneStack, o PowerAmp, o último Gain como master), não
    // pela posição: o Silver Jubilee tem um estágio de clipagem a mais no
    // meio, e o painel dele tem que continuar funcionando. O teto do Output
    // é 2,5x o volume calibrado da receita, para o padrão cair perto do
    // "4" na escala de 0 a 10.
    //
    // Presence aparece entre Treble e Sag, onde ele fica num painel
    // Marshall de verdade, nos amplis cuja receita define presence. Os
    // outros deixam o presence em 0 (neutro), e o knob não existe nos
    // amplis que eles lembram.
    for (GearModel& model : models)
    {
        if (model.category != GearCategory::Amp)
            continue;

        const std::size_t preamp = moduleIndex(model, "Preamp");
        const std::size_t toneStack = moduleIndex(model, "ToneStack");
        const std::size_t powerAmp = moduleIndex(model, "PowerAmp");
        const std::size_t masterGain = model.modules.size() - 1;
        const std::size_t powerMaster = powerAmp - 1;
        const float powerLevel = model.modules[powerMaster].parameters[0].second;
        if (model.id != "amp.brit-silver")
            model.modules[powerAmp].parameters.emplace_back("coupling", 5.0f);

        const float master = model.modules[masterGain].parameters[0].second;
        model.controls = {control("Gain", preamp, "drive", 0.1f, 5.0f),
                          control("Bass", toneStack, "bass", 0.0f, 1.0f),
                          control("Middle", toneStack, "mid", 0.0f, 1.0f),
                          control("Treble", toneStack, "treble", 0.0f, 1.0f)};

        if (recipeSets(model.modules[powerAmp], "presence"))
            model.controls.push_back(control("Presence", powerAmp, "presence", 0.0f, 1.0f));

        model.controls.push_back(control("Sag", powerAmp, "sag", 0.0f, 1.0f));
        model.controls.push_back(control("Power Master", powerMaster, "gain", 0.0f, powerLevel * 2.0f));
        model.controls.push_back(control("Output", masterGain, "gain", 0.0f, master * 2.5f));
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
        "Uma repetição curta, estilo rockabilly.",
        {module("Delay", {{"time", 0.09f}, {"feedback", 0.1f}, {"mix", 0.35f}})}));

    models.push_back(gear("rack.digital-delay", "Digital Delay", GearCategory::Rack, "Delay",
        "Repetições limpas e definidas.",
        {module("Delay", {{"time", 0.25f}, {"feedback", 0.3f}, {"mix", 0.25f}})}));

    models.push_back(gear("rack.long-echo", "Long Echo", GearCategory::Rack, "Delay",
        "Eco longo para solos, com muitas repetições.",
        {module("Delay", {{"time", 0.45f}, {"feedback", 0.5f}, {"mix", 0.3f}})}));

    models.push_back(gear("rack.room", "Room Reverb", GearCategory::Rack, "Reverb",
        "Sala pequena: dá ar sem afastar a guitarra.",
        {module("Reverb", {{"decay", 0.4f}, {"damping", 0.6f}, {"mix", 0.2f}})}));

    models.push_back(gear("rack.hall", "Hall Reverb", GearCategory::Rack, "Reverb",
        "Salão grande, cauda longa e brilhante.",
        {module("Reverb", {{"decay", 0.85f}, {"damping", 0.3f}, {"mix", 0.35f}})}));

    models.push_back(gear("rack.tape-finish", "Tape Finish", GearCategory::Rack, "Saturation",
        "Acabamento de fita: suaviza os picos, escurece o agudo e realça levemente o grave.",
        {module("TapeFinish", {{"drive", 0.35f}, {"color", 0.30f}, {"level", 1.0f}})}));

    models.push_back(gear("rack.output-limiter", "Output Limiter", GearCategory::Rack, "Dynamics",
        "Proteção de saída que segura picos acima de 0 dBFS.",
        {module("Limiter")}));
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
            model.controls = {control("Mix", 0, "mix", 0.0f, 1.0f)};

            m_models.push_back(std::move(model));
            ++found;
        }
    }

    return found;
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
        if (model.category == category)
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
