#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

#include "AudioModule.h"
#include "Bypass.h"
#include "CommandQueue.h"
#include "FixedDelay.h"
#include "SmoothedValue.h"

struct Scene;
class ParallelMarker;

// ModuleChain — uma cadeia linear de módulos, montada em tempo de execução.
//
// O QUE MUDA EM RELAÇÃO AO QUE HAVIA ANTES
// O demo já processava cadeias, mas elas eram escritas no código e fixas na
// compilação. Aqui a cadeia vira dado: pode-se adicionar, remover, reordenar
// e desligar módulos enquanto o programa roda. É o que transforma três
// efeitos soltos numa pedaleira.
//
// POSSE DOS MÓDULOS
// A cadeia é DONA dos módulos que recebe. Guardá-los como std::unique_ptr
// deixa isso explícito no tipo: um unique_ptr não pode ser copiado, só
// movido, então é impossível dois lugares acharem que possuem o mesmo
// módulo. Quando a cadeia morre, os módulos morrem junto — sem delete
// escrito à mão, sem chance de esquecer.
//
// É por isso que add() recebe por valor e exige std::move() do chamador: o
// std::move não move nada sozinho, ele apenas marca "pode roubar o conteúdo
// deste objeto". A transferência de posse fica visível na linha da chamada,
// em vez de escondida na assinatura.
//
// BYPASS FICA NA CADEIA, NÃO NO MÓDULO
// Cada posição guarda um sinalizador de bypass ao lado do módulo. Bypass é
// uma decisão de roteamento — "pule este ponto da cadeia" —, não um cálculo
// de DSP, então não pertence ao AudioModule. Isso também mantém o contrato
// mínimo e evita obrigar todo módulo futuro a reimplementar a mesma lógica.
//
// DOIS DOMÍNIOS, DUAS REGRAS
// process() é a única função pensada para a thread de áudio: percorre um
// vetor e chama process() de cada módulo, sem alocar nada.
// add(), remove(), move() e clear() pertencem ao domínio de controle —
// alocam, realocam e lançam exceção em índice inválido.
//
// COMO FALAR COM A CADEIA DE OUTRA THREAD
// add(), remove() e move() continuam sendo chamadas do domínio de controle e
// NÃO podem ser usadas enquanto a thread de áudio processa: elas realocam o
// vetor, e percorrer memória liberada é falha grave, não valor errado.
//
// Para mudanças durante o som existe a fila de comandos. O controle deposita
// com pushCommand(); o process() retira e aplica tudo no começo do bloco,
// antes de tocar em qualquer amostra. Ninguém espera por ninguém, e a
// estrutura só muda em um ponto conhecido do ciclo.
//
// Isso cobre ajustar parâmetro, ligar bypass e resetar. O LiveEngine usa
// RigTransition para preparar outra montagem e misturar as duas em uma
// transição, sem mover a cadeia que está em uso.
//
// CAMINHOS PARALELOS
// A fila aceita marcadores (ParallelMarker.h) que abrem um trecho de
// caminhos paralelos — vários amps, cada um com a sua caixa:
//
//     ... Split  [caminho A]  Branch  [caminho B]  Merge ...
//
// No Split, o process() guarda uma cópia do sinal; cada caminho processa
// essa cópia; em cada Branch e no Merge, o caminho que terminou é somado
// num acumulador, com o volume e a fase do marcador que o abriu. Depois do
// Merge a fila segue com a soma. A lista continua plana: índices, presets e
// MIDI não sabem que existem caminhos.
// processStereo() mantém as somas L/R separadas depois do Merge, ou depois de
// um efeito estéreo (AudioModule::isStereo) fora de um trecho paralelo. Os
// módulos posteriores usam estado independente por canal. Um novo Split
// reduz L/R a mono antes de abrir outros caminhos; dentro dele, um efeito
// estéreo usa a sua saída mono.
//
// Estrutura malformada não quebra o áudio: Branch ou Merge sem um Split
// aberto são ignorados, um Split dentro de outro trecho é tratado como
// Branch (não há aninhamento), e um trecho sem Merge fecha no fim da fila.
//
// LATÊNCIA DECLARADA
// Cada caminho de um trecho paralelo é atrasado até igualar o caminho mais
// longo do trecho, antes da soma: um amp sobreamostrado e um caminho limpo
// chegam juntos ao Merge. Um módulo com latência em bypass passa o sinal
// seco atrasado pelo mesmo valor, inclusive durante a rampa do bypass. Assim
// a latência da cadeia não muda com bypass, mudo ou solo, e o alinhamento
// é calculado uma vez, no domínio de controle. Só entra o que cada módulo
// declara em latencySamples(): o tempo de voo de uma IR, ecos e outros
// atrasos acústicos ficam como estão. Ver docs/latency-compensation.md.
class ModuleChain
{
public:
    // Inspeção opcional para processamento offline. A posição zero é a
    // entrada, 1..size() são as saídas dos slots, e size()+1 é a saída final.
    class Observer
    {
    public:
        virtual ~Observer() = default;
        virtual void observe(std::size_t position, std::span<const float> samples) = 0;
    };

    ModuleChain() { m_output.snapTo(1.0f); }

    // NEM COPIÁVEL NEM MOVÍVEL, DE PROPÓSITO
    // A fila de comandos contém índices atômicos que a thread de áudio pode
    // estar lendo neste instante. Mover a cadeia mudaria o endereço deles no
    // meio da leitura — falha silenciosa e difícil de rastrear.
    //
    // O compilador já removeria a cópia por causa do unique_ptr; declarar as
    // quatro operações torna a intenção explícita e faz o erro aparecer com
    // uma mensagem clara em vez de "construtor implicitamente removido".
    //
    // Consequência prática: uma função não pode DEVOLVER uma cadeia por
    // valor. Ela recebe uma por referência e a preenche.
    ModuleChain(const ModuleChain&) = delete;
    ModuleChain& operator=(const ModuleChain&) = delete;
    ModuleChain(ModuleChain&&) = delete;
    ModuleChain& operator=(ModuleChain&&) = delete;

    // O dono chama no domínio de controle ao iniciar e depois de parar
    // o dispositivo. Impede edições que invalidariam referências em uso.
    void setRealtimeActive(bool active);

    // Acrescenta um módulo ao fim da cadeia e assume a posse dele.
    void add(std::unique_ptr<AudioModule> module);

    // Remove o módulo da posição indicada, destruindo-o.
    void remove(std::size_t index);

    // Move um módulo de uma posição para outra, deslocando os demais.
    void move(std::size_t from, std::size_t to);

    // Esvazia a cadeia, destruindo todos os módulos.
    void clear();

    // Troca a posse de duas montagens paradas. Antes de tocar de novo,
    // prepare() deve dimensionar os buffers para o dispositivo de destino.
    void swapModules(ModuleChain& other);

    // Quantidade de módulos na cadeia.
    std::size_t size() const;
    // Atraso declarado da entrada à saída. Soma a série e usa o caminho
    // mais longo de cada trecho, contando módulos em bypass e caminhos
    // mudos. Muda só com a estrutura ou com prepare().
    std::size_t latencySamples() const;

    // Verdadeiro quando a cadeia não tem módulo nenhum.
    bool empty() const;
    bool hasParallelRouting() const;

    // Acesso ao módulo de uma posição, para consultar name() e ajustar
    // parâmetros. A versão const serve a quem só precisa ler.
    AudioModule& moduleAt(std::size_t index);
    const AudioModule& moduleAt(std::size_t index) const;

    // Ajuste direto só com acesso exclusivo. Ao vivo, use a fila.
    void setBypassed(std::size_t index, bool bypassed);

    // Estado efetivo publicado pelo áudio, sem antecipar comandos na fila.
    bool isBypassed(std::size_t index) const;

    // Política de sessão. A thread de áudio lê uma cópia por bloco.
    void setBypassSettings(BypassSettings settings);
    BypassSettings bypassSettings() const { return m_settings.load(std::memory_order_relaxed); }

    // Uso exclusivo do áudio na transição entre presets. A rampa atenua
    // a entrada do primeiro efeito com cauda. Depois só roda o trecho final.
    struct TailRoute
    {
        std::size_t first = 0;
        bool stereo = false;
        double silenceSeconds = 0;
    };
    TailRoute tailRoute();
    void processTail(std::vector<float>& left, std::vector<float>* right,
                     const TailRoute& route, std::span<const float> gains = {});

    // Repassa o sample rate e o tamanho de bloco a todos os módulos, dando a
    // cada um a chance de alocar o que precisar. Deve ser chamada antes do
    // primeiro process(), e de novo sempre que o dispositivo de áudio mudar.
    // maxFrames reserva a folga do driver também nos caminhos paralelos.
    void prepare(double sampleRate, int blockSize, std::size_t maxFrames = 0);

    // Descarta o estado acumulado de todos os módulos, inclusive os que estão
    // em bypass — um eco parado não deve ressurgir ao religar o módulo.
    void reset();

    // Controle. Valida e publica todos os alvos ou recusa a cena inteira.
    bool pushScene(const Scene& snapshot);
    bool isSolo(std::size_t index) const;
    float outputDb() const { return m_outputDb.load(std::memory_order_relaxed); }
    void setInitialOutput(float db);

    // Deposita um comando para ser aplicado no próximo bloco.
    //
    // Chamada do domínio de controle (UI). Devolve false se a fila estiver
    // cheia ou o valor não for finito. Cabe ao produtor tratar a recusa.
    bool pushCommand(const Command& command);

    // Restaura uma receita completa na mesma fronteira de bloco.
    bool pushParameterBatch(std::span<const Command> commands);

    // Parâmetros e bypass na mesma fronteira de bloco. Serve a um
    // equipamento cujos módulos não são contíguos, como um amp com loop.
    bool pushCommandBatch(std::span<const Command> commands);

    // Comandos pendentes da UI, ainda não aplicados.
    std::size_t pendingCommandCount() const;

    // Deposita um comando vindo do MIDI (Fase 13), numa fila PRÓPRIA,
    // independente de pushCommand().
    //
    // POR QUE DUAS FILAS, E NÃO UMA SÓ
    // CommandQueue é de mão única por desenho — ver o comentário lá: um
    // produtor, um consumidor, e é essa restrição que permite o código
    // dela ser tão simples (cada índice atômico tem um único escritor).
    // A UI e o MIDI são DUAS threads de controle diferentes escrevendo ao
    // mesmo tempo; se dividissem a mesma fila, os dois índices de escrita
    // disputariam entre si — exatamente a corrida que CommandQueue foi
    // desenhada para não ter.
    //
    // A solução não é reescrever CommandQueue para vários produtores: é
    // dar a cada produtor a sua própria fila de um só escritor, e deixar o
    // consumidor (process(), na thread de áudio) esvaziar todas no começo
    // do bloco. Esta solução já estava prevista no ADR 0001, na tabela de
    // bloqueios da Fase 12 ("GUI e MIDI, cada um na sua thread, seriam
    // dois produtores").
    bool pushMidiCommand(const Command& command);

    // Comandos de MIDI pendentes, ainda não aplicados.
    std::size_t pendingMidiCommandCount() const;

    // Aplica os comandos pendentes (UI e MIDI) e passa o buffer pelos
    // módulos ativos.
    void process(std::vector<float>& buffer, Observer* observer = nullptr);

    // Entrada mono, saída em dois canais. Split/Branch distribuem cada
    // caminho entre L/R; módulos depois do Merge rodam em cópias de estado
    // independentes para não vazar caudas entre canais.
    void processStereo(std::vector<float>& left, std::vector<float>& right,
                       Observer* observer = nullptr);

private:
    // Um módulo mais o estado que a cadeia mantém sobre ele.
    struct Slot
    {
        std::unique_ptr<AudioModule> module;
        // O vetor só move slots com o áudio parado. Durante a reprodução
        // todos os acessos a este campo passam pela mesma atomic_ref.
        alignas(std::atomic_ref<bool>::required_alignment) mutable bool bypassed = false;

        bool isBypassed() const
        {
            return std::atomic_ref<bool>(bypassed).load(std::memory_order_relaxed);
        }

        void setBypassed(bool value)
        {
            std::atomic_ref<bool>(bypassed).store(value, std::memory_order_relaxed);
        }

        // Não-nulo se o módulo é um marcador de caminhos paralelos.
        // Descoberto uma vez, no add(), para o process() não precisar de
        // dynamic_cast a cada bloco.
        ParallelMarker* marker = nullptr;
        std::unique_ptr<AudioModule> rightModule;
        BypassState bypass;
        // Num marcador que abre caminho: o atraso que falta até o caminho
        // mais longo do trecho.
        FixedDelay laneDelay{};
        // Num módulo com latência: o sinal seco do bypass, por canal.
        FixedDelay dryLeft{}, dryRight{};
    };

    // Recalcula atrasos e latência depois de mudar estrutura ou taxa.
    void updateAlignment();
    std::atomic<std::size_t> m_latency{0};

    // Fecha o caminho em andamento: soma buffer em m_laneSum com o volume
    // do marcador que o abriu (ou nada, se ele estiver em bypass).
    void finishLane(std::vector<float>& buffer, bool stereo);
    void processImpl(std::vector<float>& buffer, std::vector<float>* right, Observer* observer,
                     const TailRoute* route = nullptr, std::span<const float> gains = {});
    void renderSlot(Slot& slot, std::vector<float>& left, std::vector<float>* right, BypassSettings settings);
    void renderBypass(Slot& slot, std::vector<float>& left, std::vector<float>* right);
    bool sectionHasSolo(std::size_t first) const;
    std::atomic<float> m_outputDb{0};
    SmoothedValue m_output;
    void consumeCommands();

    double m_sampleRate = 0;
    std::atomic<BypassSettings> m_settings{BypassSettings{}};
    std::vector<float> m_effectLeft, m_effectRight;

    // Aplica um comando à cadeia. Chamada só de dentro do process().
    void applyCommand(const Command& command);

    void requireStopped() const;
    void discardPendingCommands();
    bool m_realtimeActive = false; // acessado apenas pelo controle

    std::vector<Slot> m_slots;

    // Os dois buffers dos caminhos paralelos: a cópia do sinal no Split, e
    // a soma dos caminhos. Reservados no prepare(), para o process() não
    // alocar.
    std::vector<float> m_laneInput;
    std::vector<float> m_laneSum;
    std::vector<float> m_laneLeft;
    std::vector<float> m_laneRight;

    // O caminho em andamento dentro de um process(): o marcador que o
    // abriu, e se ele está mudo (marcador em bypass).
    ParallelMarker* m_openLane = nullptr;
    Slot* m_openLaneSlot = nullptr;
    bool m_openLaneMuted = false;

    // Rascunho exclusivo do produtor de controle, reservado antes do áudio.
    std::vector<Command> m_sceneBatch;
    CommandQueue m_commands;
    CommandQueue m_midiCommands;
};
