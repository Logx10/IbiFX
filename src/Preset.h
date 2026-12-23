#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "PedalGroups.h"
#include "Scene.h"

class ModuleChain;
class AudioModule;

// Preset — o estado completo de uma cadeia de módulos: ordem, bypass e
// parâmetros (AI_GUIDELINES §35).
//
// POR QUE É SÓ DADO, SEM LÓGICA PRÓPRIA
// Mesmo desenho do WavFile: a struct guarda o que foi lido ou o que vai ser
// escrito, e quem sabe ir e vir de uma ModuleChain são as funções livres do
// namespace preset, logo abaixo. Texto (Serialization.h) e arquivo
// (PresetManager.h) são outros dois assuntos, em outros dois arquivos.
//
// UM MÓDULO NÃO É ESPECIAL POR SER "O AMPLI" OU "O CABINET"
// A lista é plana: cada entrada é só um tipo, um bypass e os parâmetros que
// tinha. Preamp, ToneStack, PowerAmp e Cabinet entram do mesmo jeito que
// Delay ou Reverb — é o próprio buildChain() em main.cpp que decide o que
// cada um significa musicalmente, não o preset.
//
// ARQUIVOS EXTERNOS
// Cabinet e NamModel carregam, respectivamente, uma IR e um modelo de
// arquivos. Os caminhos ficam fora dos Parameters numéricos.

// A escolha de equipamentos de um rig da GearLibrary, por id. Vazio = sem
// amp / sem cabinet. Mora aqui, e não em GearLibrary.h, porque o Preset
// também guarda um (ver Preset::rig) e GearLibrary.h já inclui este arquivo.
struct Rig
{
    std::vector<std::string> stomps;
    std::string amp;
    std::string cabinet;
    std::vector<std::string> rack;

    bool empty() const
    {
        return stomps.empty() && amp.empty() && cabinet.empty() && rack.empty();
    }
};

struct Preset
{
    // Um módulo salvo: o tipo (o mesmo texto que AudioModule::name()
    // devolve), se estava em bypass, e o valor de cada parâmetro pelo id.
    struct ModuleState
    {
        std::string type;
        bool bypassed = false;
        std::vector<std::pair<std::string, float>> parameters;

        // Só usado por Cabinet. Vazio para qualquer outro módulo.
        std::string irPath;
        // Só usado por NamModel. Vazio deixa o módulo em passthrough até
        // a pessoa escolher um arquivo no desktop.
        std::string modelPath{};
        bool solo = false;
        // Fator de oversampling escolhido (1, 2, 4 ou 8). Zero mantém o
        // padrão do módulo, Oversampler::kDefaultFactor.
        int oversampling = 0;
        // Só Cabinet: IR do segundo microfone. Vazio, um microfone só. No
        // fim da struct para não mudar a inicialização por posição.
        std::string secondIrPath{};
        // Só Cabinet: IR só do microfone, em série com as do gabinete.
        std::string micIrPath{};
    };

    std::string name;

    // Na ordem em que os módulos aparecem na cadeia.
    std::vector<ModuleState> modules;

    // Como a interface agrupa a lista plana em equipamentos visuais. Um
    // item pode representar uma receita composta (um amp com sete módulos)
    // ou um módulo cru (gearId vazio, moduleCount 1). A soma precisa cobrir
    // modules inteira, na mesma ordem.
    //
    // Isto NÃO participa do processamento: preset::apply() continua lendo
    // somente modules. É metadado opcional para qualquer frontend conseguir
    // reconstruir o painel de hardware sem impor Stomp -> Amp -> Cab -> Rack.
    struct ChainItemState
    {
        std::string gearId;
        std::size_t moduleCount = 1;
        // Amp com loop de efeitos: os loopItems itens seguintes tocam entre
        // o pré e a potência dele. Os módulos do amp ficam divididos no ponto
        // do loop da receita, com os dos efeitos no meio. Ver
        // GearLibrary::loopPoint().
        std::size_t loopItems = 0;

        // Em quais grupos (A/B/C) o item está, como máscara de bits — ver
        // PedalGroups.h. 0 = nenhum. Também só metadado: apply() ignora.
        unsigned groups = 0;
    };
    std::vector<ChainItemState> chainItems;

    // A tecla que aciona cada grupo, pelo nome que a interface usa ("1",
    // "F1", "Keypad1"...). Vazio = o preset não definiu, e a interface
    // mantém a tecla que já estava. O núcleo não sabe o que é uma tecla:
    // guarda o texto e devolve igual.
    std::array<std::string, pedal_groups::kCount> groupKeys{};

    // De qual rig da GearLibrary os módulos vieram, se vieram de um. É só
    // um rótulo: preset::apply() ignora, quem aplica continua sendo a
    // lista de módulos acima (com os knobs como a pessoa deixou, não como
    // a receita manda). Serve para a janela desktop reagrupar os módulos
    // em painéis de equipamento ao carregar. Vazio em presets montados por
    // flags ou salvos antes de existir.
    Rig rig;
    float outputDb = 0;

    // Versão do formato lida do arquivo. 1 são os arquivos sem a linha
    // "format", que passam pelas migrações deduzidas da estrutura.
    int sourceFormat = 2;
    SceneBank scenes{};

    // Edições estruturais no controle mantêm cada cena alinhada aos slots.
    void insertModules(std::size_t first, const std::vector<ModuleState>& added);
    void eraseModules(std::size_t first, std::size_t count);
    void moveModules(std::size_t first, std::size_t count, std::size_t destination);
};

namespace preset
{
// Copia o estado configurado de um módulo para um processador independente.
// Usado pelo lado direito do bus estéreo depois de um Merge.
std::unique_ptr<AudioModule> cloneModule(const AudioModule& module);
// Se o tipo roda uma curva sobreamostrada e aceita ModuleState::oversampling.
// Lança para um tipo desconhecido.
bool oversamples(const std::string& type);
// Completa as cenas com os parâmetros que cada módulo tem hoje, pela ordem
// do módulo. Um parâmetro que a cena não guardou (o módulo ganhou um
// controle depois) recebe o valor do próprio preset, ou o padrão. Um que o
// módulo perdeu sai da cena. Tipos desconhecidos ficam como estão.
void completeScenes(Preset& preset);
// Lê o estado atual da cadeia — ordem, bypass e parâmetros de cada módulo —
// num Preset novo.
Preset capture(const std::string& name, const ModuleChain& chain);

// Esvazia a cadeia e a reconstrói a partir do preset.
//
// Chamada do domínio de controle, nunca da thread de áudio: clear() e add()
// realocam, como já documentado em ModuleChain. Trocar de preset com o áudio
// rodando exige montar a cadeia nova fora e trocá-la por ponteiro atômico —
// o mesmo limite que já existia antes deste arquivo, não algo que ele
// introduz.
//
// Lança std::runtime_error se algum tipo de módulo salvo não for
// reconhecido.
//
// Com missing, uma IR ou um modelo NAM que não existe não impede a carga: o
// módulo passa o sinal direto, guarda o caminho para salvar de novo e o
// caminho entra em missing. Sem missing, o arquivo ausente é erro.
void apply(const Preset& preset, ModuleChain& chain, std::vector<std::string>* missing = nullptr);
}
