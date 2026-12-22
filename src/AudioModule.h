#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Parameter.h"

// AudioModule — o contrato comum a todo módulo processador do IbiFX.
//
// O PROBLEMA QUE ELE RESOLVE
// GainProcessor, Clipper e SoftClipper fazem a mesma coisa em essência:
// recebem um buffer e o modificam. Sem um contrato comum, quem quisesse
// encadeá-los precisaria conhecer os três tipos e chamar cada um pelo nome —
// o que torna impossível uma cadeia montada em tempo de execução.
//
// COMO ELE RESOLVE
// Uma classe base declara process() sem implementar. Cada módulo herda e
// fornece a sua versão. A partir daí é possível guardar módulos diferentes
// numa mesma lista e processá-los num laço só, sem o laço saber quem é quem.
// Isso se chama polimorfismo.
//
// = 0 (função virtual pura) significa "não tenho implementação; quem herdar é
// obrigado a fornecer". Uma classe com pelo menos uma dessas é ABSTRATA: não
// pode ser instanciada, só serve como contrato. `AudioModule m;` não compila.
//
// virtual faz a chamada ser resolvida em tempo de execução, pelo objeto real
// e não pelo tipo do ponteiro. Sem ele, chamar process() por um AudioModule*
// executaria a versão da base — que aqui nem existe.
//
// O destrutor virtual é obrigatório: sem ele, destruir um objeto derivado
// através de um ponteiro para a base é comportamento indefinido, e o que for
// exclusivo do derivado vaza.
//
// PARÂMETROS FICAM AQUI, E NÃO SÃO VIRTUAIS
// A base guarda a lista de parâmetros e oferece o acesso a ela. Cada módulo
// só precisa preencher m_parameters no seu construtor.
//
// A alternativa seria declarar parameterCount() e parameterAt() como virtuais
// puros e obrigar cada módulo a implementá-los. Daria exatamente o mesmo
// resultado, com três cópias do mesmo código e uma cópia nova a cada módulo
// futuro. Virtual serve para quando o COMPORTAMENTO varia entre os
// derivados; aqui só varia o CONTEÚDO da lista, e conteúdo se resolve com
// dado, não com herança.
//
// É o que permite a um preset, a um controlador MIDI ou a um knob de tela
// ajustarem qualquer módulo sem conhecer o tipo concreto dele.
//
// prepare() E reset() TÊM CORPO VAZIO, E NÃO SÃO PUROS
// O Delay finalmente justificou os dois: ele precisa saber o sample rate para
// converter segundos em amostras, precisa alocar seu buffer circular longe da
// thread de áudio, e precisa de uma forma de esquecer o eco antigo.
//
// Mas Gain, Clipper e SoftClipper genuinamente não têm o que preparar nem o
// que esquecer — são todos stateless. Torná-los virtuais puros obrigaria três
// corpos vazios escritos à mão, e um corpo vazio novo a cada módulo simples
// futuro. Com implementação padrão, só sobrescreve quem tem o que dizer.
//
// process() NÃO é const, de propósito: o contrato vale para todos os
// implementadores futuros, e o Delay precisa modificar o próprio estado a
// cada bloco.
//
// A REGRA QUE SEPARA prepare() DE process()
// prepare() pertence ao domínio de controle: pode alocar, redimensionar e
// demorar. process() roda na thread de áudio e não pode fazer nada disso.
// Sempre que um módulo precisar de memória, ela nasce no prepare().
//
// CUSTO EM TEMPO REAL
// Chamada virtual custa uma indireção e impede o compilador de embutir a
// função. É irrelevante uma vez por bloco de amostras, como aqui. Seria caro
// uma vez por amostra — e é por isso que process() recebe o buffer inteiro.
class AudioModule
{
public:
    virtual ~AudioModule() = default;

    // Nome curto do módulo, para exibição e depuração.
    virtual const char* name() const = 0;

    // Atraso fixo declarado na taxa do motor. Exclui ecos e a resposta da IR.
    virtual std::size_t latencySamples() const { return 0; }

    // Janela mínima de silêncio para encerrar a cauda. Zero indica que
    // o módulo usa bypass comum, sem realimentação audível a preservar.
    virtual double tailSilenceSeconds() const { return 0; }

    // Avisa o módulo do sample rate e do tamanho de bloco que virão, dando a
    // ele a chance de alocar o que precisar. Chamada do domínio de controle,
    // nunca da thread de áudio. Pode ser chamada mais de uma vez.
    virtual void prepare(double sampleRate, int blockSize);

    // Descarta o estado acumulado, sem mexer nos parâmetros. Usada ao trocar
    // de preset ou dar stop, para que o som anterior não continue ressoando.
    virtual void reset();

    // Após receber todos os alvos da cena, módulos com rampas ajustáveis
    // podem adotar a duração escolhida. Os demais mantêm o tempo próprio.
    virtual void startSceneRamp(int /*samples*/) {}

    // Fator de oversampling (ver Oversampler.h): 1 desligado, 2, 4 ou 8. Zero
    // indica um módulo sem curva sobreamostrada.
    virtual int oversampling() const { return 0; }

    // Escolhe o fator. Domínio de controle: os filtros internos só mudam de
    // taxa no próximo prepare(), e quem troca o modo prepara o módulo antes
    // de processar. Devolve false se o módulo não sobreamostra ou se o fator
    // não existe.
    virtual bool setOversampling(int /*factor*/) { return false; }

    // Processa o buffer no lugar.
    virtual void process(std::vector<float>& buffer) = 0;

    // EFEITOS ESTÉREO (Marco 15)
    // Um módulo estéreo recebe L e R juntos e pode deixá-los diferentes
    // (chorus com LFOs opostos, delay pingue-pongue, reverb largo). Fora de
    // um trecho paralelo, ele abre o estéreo da cadeia: os módulos seguintes
    // rodam com estado próprio por canal, como depois de um Merge.
    //
    // process() continua existindo para a saída mono e para os caminhos
    // paralelos (que são mono até o Merge): ali o módulo entrega a versão
    // mono do mesmo efeito, o que um ouvinte numa caixa só escutaria. Por
    // isso nenhum efeito estéreo pode cancelar na soma: é o critério de
    // aceite do marco.
    virtual bool isStereo() const { return false; }
    virtual void processStereo(std::vector<float>& left, std::vector<float>& right);

    // Quantidade de parâmetros expostos pelo módulo.
    std::size_t parameterCount() const;

    // Acesso a um parâmetro pela posição. Lança se o índice não existir.
    Parameter& parameterAt(std::size_t index);
    const Parameter& parameterAt(std::size_t index) const;

    // Busca um parâmetro pelo id. Devolve nullptr se não houver.
    Parameter* findParameter(const std::string& id);
    const Parameter* findParameter(const std::string& id) const;

    // Devolve todos os parâmetros aos valores padrão.
    void resetParameters();

protected:
    // Preenchida pelo construtor de cada módulo concreto.
    std::vector<Parameter> m_parameters;
};
