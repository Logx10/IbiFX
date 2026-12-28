#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Preset.h"

// GearLibrary — o catálogo de equipamentos do IbiFX: pedais, amplificadores,
// gabinetes (cada um com seus microfones) e efeitos de rack, no espírito do
// navegador de "gear" do AmpliTube.
//
// UM EQUIPAMENTO NÃO É UM MÓDULO NOVO DE DSP
// "Brit 800" não tem algoritmo próprio: é o Preamp, o ToneStack e o PowerAmp
// que já existem, numa receita específica de valores (mais ganho, mais médio,
// menos sag). Por isso um GearModel é só DADO — uma lista de
// Preset::ModuleState, o mesmo formato que o preset já sabe aplicar numa
// ModuleChain. A biblioteca não cria módulos; ela monta um Preset, e quem o
// aplica é o preset::apply() de sempre. Um equipamento novo é uma entrada
// nova no catálogo, não uma classe nova.
// O Ironheart usa módulos próprios porque a seleção de canais precisa
// compartilhar EQ e retirar controles do caminho conforme o modo escolhido.
//
// AS QUATRO CATEGORIAS E A ORDEM DA CADEIA
// Seguem a ordem física de um rig de guitarra:
//
//     Stomp (pedais no chão) -> Amp -> Cabinet (+ microfone) -> Rack (estúdio)
//
// Rack é onde moram delay e reverb de estúdio: depois do microfone, como num
// estúdio de verdade, molhando o som já gravado do gabinete.
//
// CABINETS VÊM DO DISCO, NÃO DO CÓDIGO
// Pedais e amplis são receitas de parâmetros e cabem no código. Um gabinete
// com microfone é uma impulse response gravada — um arquivo .wav que o
// código não tem como inventar. scanImpulseResponses() lê uma pasta assim:
//
//     irs/
//       4x12 Brit/
//         SM57 On-Axis.wav       -> cabinet "4x12 Brit", microfone "SM57 On-Axis"
//         Ribbon Room.wav
//       1x12 Open Back/
//         Condenser.wav
//
// Uma pasta = um gabinete; um .wav dentro dela = um microfone (ou posição)
// gravado naquele gabinete.
//
// NOMES INSPIRADOS, NÃO DE MARCA
// Os nomes lembram os equipamentos clássicos (como o próprio AmpliTube faz
// com os modelos não licenciados), mas não usam marcas registradas.
enum class GearCategory
{
    Stomp,
    Amp,
    Cabinet,
    Rack,
    Equalizer,
    // Os marcadores de caminhos paralelos (ParallelMarker.h): Split, mais um
    // caminho e Merge. Não são equipamentos de som — dizem por onde o sinal
    // vai.
    Routing
};

// Texto para exibição: "Stomp", "Amp", "Cabinet", "Rack".
const char* gearCategoryName(GearCategory category);

// Um knob do painel de um equipamento: qual parâmetro de qual módulo da
// receita ele gira, e em que faixa. A faixa é a do KNOB, não a do
// Parameter: o "Master" de um ampli gira o ganho de 0 a um teto pequeno,
// nunca até -8 (que inverteria a fase), mesmo que o Gain aceite isso.
struct GearControl
{
    std::string label;

    // Posição do módulo dentro de GearModel::modules.
    std::size_t moduleOffset = 0;

    std::string parameterId;
    float minValue = 0.0f;
    float maxValue = 1.0f;
    // Vazio = knob contínuo; preenchido = chave com posições nomeadas.
    std::vector<std::string> choices;
};

struct GearModel
{
    // Identificador estável ("amp.brit-800"). É o que um rig guarda.
    std::string id;

    std::string name;
    GearCategory category = GearCategory::Stomp;

    // Subtipo para filtrar no navegador: "Overdrive", "Clean", "High Gain"...
    std::string character;

    std::string description;

    // Só cabinets: o microfone/posição. Vazio nas outras categorias.
    std::string microphone;

    // O que este equipamento vira dentro da cadeia, em ordem.
    std::vector<Preset::ModuleState> modules;

    // Os knobs do painel. Quem tem um módulo só (um Delay, um Noise Gate)
    // ganha um knob por parâmetro automaticamente, na faixa do próprio
    // Parameter — ver o construtor de GearLibrary.
    std::vector<GearControl> controls;

    // Fora do navegador (modelsIn): só nomes antigos que receitas e presets
    // ainda citam. find() continua achando.
    bool hidden = false;
};

// Rig (a escolha de equipamentos por id) é declarado em Preset.h.

class GearLibrary
{
public:
    struct AmpToneRevision
    {
        int circuit;
        float previousPowerMaster, powerMaster;
        float previousOutput, output;
    };

    static const AmpToneRevision* ampToneRevision(std::string_view id);

    // Ganho por estágio e fonte de cada amp com PowerAmp. A receita usa os
    // valores atuais; a leitura de presets até o formato 4 usa os "previous"
    // para converter o que foi salvo. drive 0: o pré é outro módulo.
    struct AmpFeel
    {
        // stage2 já conta com o potenciômetro de Gain no meio do curso.
        float drive, stage2, stage3;
        float previousSag, sag;
        float sagLoad, sagTimeMs;
        // Repõe no Output o volume que o sag antigo somava e o novo tira.
        float level;
    };

    static const AmpFeel* ampFeel(std::string_view id);

    // Amps que trocaram o Preamp genérico pelo BritPreamp. Os "previous" são
    // os valores de fábrica com o pré antigo; a leitura de presets usa os dois
    // para manter a posição relativa do que foi salvo.
    struct BritVoicing
    {
        float circuit;  // no Modern, o canal
        float previousHighPass, previousInput, previousPowerMaster, previousPowerDrive, previousOutput;
        float input, powerMaster, powerDrive, output;
        // Posição do Gain novo que distorce como o antigo no meio do curso.
        float gainAtHalf;
        // Volume do pré antigo menos o do novo, em dB e com a mesma guitarra,
        // nas posições 0,1, 0,25, 0,5, 0,75 e 1 do Gain antigo. No Plexi e no
        // 800 há mais 1,5 dB: presets salvos costumam ter o Power Master alto,
        // onde o novo satura antes.
        std::array<float, 5> makeupDb;
    };
    static constexpr float kBritHighPass = 30.0f;  // o corte de grave agora é do circuito

    static const BritVoicing* britVoicing(std::string_view id);

    // Loop de efeitos (Send/Return): índice do primeiro módulo da potência
    // na receita de um amp. Nas receitas com PowerAmp, o Gain logo antes é o
    // master que alimenta a potência e fica depois do loop. No Ironheart é o
    // IronheartMaster. NAM e pré sem potência não têm loop.
    static std::optional<std::size_t> loopPoint(const GearModel& model);

    // Painel de um cabinet: Mix e os três controles do segundo microfone
    // (Mic B, Atraso B e Fase B). Sem mic B carregado, as interfaces mostram
    // só o Mix: os outros não fazem nada.
    static std::vector<GearControl> cabinetControls();
    static bool isSecondMicControl(const std::string& parameterId);
    // Só efeitos entram no loop: nada de amp, potência, caixa ou captura.
    static bool loopable(const GearModel& model);

    // Já nasce com os pedais, amplis e racks embutidos. Cabinets só depois
    // de scanImpulseResponses().
    GearLibrary();

    // Procura cabinets em directory (ver o formato acima) e os acrescenta ao
    // catálogo. Pode ser chamada de novo: troca os cabinets anteriores pelos
    // novos. Pasta inexistente não é erro — só não acrescenta nada.
    // Devolve quantos cabinets foram encontrados.
    std::size_t scanImpulseResponses(const std::string& directory);

    // Acrescenta arquivos .nam diretamente em directory como amplificadores
    // da categoria Neural. Pode ser chamada de novo após copiar modelos.
    std::size_t scanNamModels(const std::string& directory);

    const std::vector<GearModel>& models() const;

    // Os modelos visíveis de uma categoria, na ordem do catálogo.
    std::vector<const GearModel*> modelsIn(GearCategory category) const;

    // nullptr se o id não existir.
    const GearModel* find(const std::string& id) const;

    // Os equipamentos do rig na ordem em que entram na cadeia: stomps, amp,
    // cabinet e rack. Lança std::runtime_error se um id não existir ou
    // estiver na categoria errada (um amp na lista de stomps, por exemplo).
    std::vector<const GearModel*> rigModels(const Rig& rig) const;

    // Monta o preset do rig inteiro, na ordem de rigModels(), sempre
    // terminando no Limiter (mesma garantia de buildChain()). Lança nos
    // mesmos casos de rigModels().
    Preset buildPreset(const Rig& rig, const std::string& name) const;

    // Monta uma cadeia linear exatamente na ordem recebida. Aceita qualquer
    // categoria em qualquer posição, duplicatas e lista vazia. Diferente do
    // buildPreset(Rig), não acrescenta Limiter implicitamente e registra em
    // Preset::chainItems como cada receita ocupa a lista plana de módulos.
    Preset buildSignalChain(const std::vector<std::string>& equipmentIds,
                            const std::string& name) const;

    // Verdadeiro se a cadeia do preset tem exatamente a ESTRUTURA do rig —
    // os mesmos tipos de módulo, na mesma ordem, terminando no Limiter.
    // Os valores podem ser outros (knobs mexidos); a estrutura não. Falso
    // também se algum id do rig não existir no catálogo.
    bool matchesRig(const Preset& preset, const Rig& rig) const;

    // Tenta descobrir de qual rig os módulos de um preset vieram, para
    // presets salvos sem a linha "rig" (os de antes dela existir). Quebra a
    // lista em stomps -> amp -> cabinet -> rack -> Limiter comparando a
    // sequência de tipos com as receitas do catálogo; cabinets são
    // reconhecidos pelo caminho da IR. Quando duas receitas têm a mesma
    // estrutura (dois reverbs, por exemplo), escolhe a de valores mais
    // próximos dos salvos — um palpite: knobs girados para muito longe da
    // receita podem cair mais perto de outra de mesma estrutura. Devolve false se a cadeia não se encaixar.
    bool inferRig(const Preset& preset, Rig& rig) const;

private:
    const GearModel& require(const std::string& id, GearCategory expected) const;

    std::vector<GearModel> m_models;
};
