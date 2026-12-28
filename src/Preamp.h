#pragma once

#include <array>
#include <vector>

#include "AudioModule.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"

// Preamp — vários estágios de saturação em cascata, não um só.
//
// O PROBLEMA COM "UM SoftClipper SÓ, COM DRIVE BEM ALTO"
// Um único estágio tanh(drive * x), não importa quão alto o drive, é uma
// curva em S só: quanto mais alto o drive, mais ela colapsa pra um degrau
// (isso já é o que test_soft_clipper.cpp prova, em
// testExtremeDriveApproachesHardClipping). Um preamp de válvula de verdade
// não soa assim — ele usa 2 a 5 estágios (triodos) em CASCATA, cada um
// levemente saturado, e é a SOMA de várias curvas levemente não-lineares em
// série — não uma curva única muito não-linear — que produz a densidade
// harmônica e o sustain característicos de um amplificador high-gain.
//
// A ESTRUTURA
//
//     entrada -> [tanh(drive*x) -> ganho de reexpansão] x2 -> tanh(drive*x) -> saída
//                └──────────── estágio 1 e 2 ────────────┘      estágio 3
//
// Cada estágio aplica a MESMA curva do SoftClipper. A diferença é o que
// acontece ENTRE os estágios: o sinal, já comprimido pela tanh anterior,
// é reexpandido por kInterStageBoost antes de entrar no próximo estágio.
// Sem essa reexpansão, o segundo estágio receberia um sinal já perto de
// ±1 — a parte quase reta (achatada) da tanh — e mal faria diferença: a
// cascata colapsaria em "quase a mesma coisa que um estágio só". É a
// reexpansão entre estágios que dá a cada um trabalho de verdade pra fazer,
// e é exatamente o papel que o ganho de cada estágio de válvula cumpre num
// amplificador real.
//
// POR QUE A SAÍDA CONTINUA GARANTIDAMENTE EM [-1, +1]
// Só o ÚLTIMO estágio não tem reexpansão depois dele — a saída final é
// sempre um tanh(...) puro, sem multiplicação depois. Os estágios do meio
// podem ultrapassar ±1 internamente (não tem problema, é sinal
// intermediário, ninguém ouve ele diretamente), mas o que sai do módulo é
// sempre o resultado de uma tanh — nunca escapa da faixa, pela mesma razão
// matemática do SoftClipper. O filtro do estágio (ver abaixo) não muda
// isso: um passa-baixa de um polo é uma média ponderada do que já passou,
// e uma média de valores em [-1, +1] fica em [-1, +1]. A exceção é o
// oversampling: o filtro de volta para 48 kHz pode passar um pouco de ±1
// numa transição brusca (o "ringing" de todo filtro passa-baixa íngreme) —
// o Limiter no fim da cadeia existe para isso.
//
// O QUE ISSO FAZ COM A DINÂMICA DO TOQUE
// Um sinal fraco (tocando leve) ainda ganha volume real através da
// cascata — cada estágio tem ganho, não é neutro — mas fica relativamente
// menos comprimido que um sinal forte, porque entra na parte mais reta da
// primeira tanh. Um sinal forte já satura no primeiro estágio e chega
// espremido nos seguintes. É essa diferença de COMPRESSÃO RELATIVA entre
// tocar fraco e forte — não a ausência de compressão no sinal fraco — que
// caracteriza a resposta ao toque de um amplificador com múltiplos estágios
// de ganho.
//
// TRÊS ESTÁGIOS, FIXO POR ENQUANTO
// Não é um parâmetro ainda — 3 é um número típico de estágios de
// preamplificação num amplificador de guitarra real, e abrir isso como
// parâmetro é fácil de fazer depois, quando houver um motivo concreto pra
// precisar de mais ou menos.
//
// O FILTRO ENTRE ESTÁGIOS (parâmetro "interstage", em Hz)
// Num ampli de verdade, o sinal não passa de uma válvula para a outra com
// a banda inteira: a capacitância entre os terminais da válvula, multiplicada
// pelo ganho dela (efeito Miller), forma com a resistência de placa um
// passa-baixa — tipicamente entre 5 e 10 kHz. Cada estágio, então, satura
// um sinal que já chegou com os agudos extremos arredondados pelo anterior.
// Sem isso, a cascata de tanh empilha harmônico agudo em cima de harmônico
// agudo, e o resultado é o "abelhudo" de simulador: um chiado áspero por
// cima das notas que não existe num ampli valvulado.
//
// Aqui é um passa-baixa de um polo na saída de cada estágio — o último
// também. Filtrar só ENTRE eles não basta: com ganho alto, o estágio
// seguinte satura de novo e recria os agudos na hora; foi medido (ver
// test_preamp.cpp). Roda dentro do oversampling, junto da cascata. O corte é por ampli (ver GearLibrary):
// um Brit mais aberto, um Tweed mais escuro.
//
// O BIAS: POR QUE tanh SOZINHA NÃO SOA "VÁLVULA" (parâmetro "bias")
// tanh é uma curva SIMÉTRICA: trata o semiciclo positivo e o negativo
// exatamente igual, e uma não-linearidade simétrica só produz harmônicos
// ÍMPARES (3º, 5º...). Um triodo real não é simétrico: o ponto de operação
// fica deslocado entre a saturação de corrente e o corte, então um
// semiciclo achata antes do outro. Essa assimetria gera os harmônicos
// PARES — o 2º principalmente, uma oitava acima da nota — que são a parte
// "quente/redonda" do som valvulado que falta num clipper simétrico.
//
// A modelagem é a clássica: desloca-se o ponto de operação da curva,
//
//     y = (tanh(drive*x + bias) - tanh(bias)) / (1 + tanh(bias))
//
// O "- tanh(bias)" remove o degrau DC que o deslocamento criaria em
// silêncio (entrada 0 precisa continuar saindo 0). A divisão por
// (1 + tanh(bias)) renormaliza a faixa: o semiciclo negativo, que agora
// alcança -1 - tanh(bias) antes da divisão, volta a ter piso exatamente
// em -1 — e o positivo fica com teto um pouco ABAIXO de +1, que é
// exatamente o retrato de um estágio que satura um lado antes do outro.
// A garantia de faixa [-1, +1] da classe continua valendo, sem depender
// do Limiter. Com bias = 0 (o padrão), a fórmula colapsa em tanh(drive*x)
// — o módulo soa idêntico ao que era antes de o parâmetro existir, mesmo
// precedente do presence no PowerAmp.
//
// O CAPACITOR DE ACOPLAMENTO ENTRE ESTÁGIOS
// Saturação assimétrica tem um subproduto: o valor MÉDIO do sinal deixa de
// ser zero (um lado achatado pesa menos que o outro) — nasce um nível DC
// que depende do quanto se está tocando. Deixado passar, esse DC desloca o
// ponto de operação do próximo estágio de forma descontrolada, e o boost
// de 2x entre estágios ainda o dobra a cada passo. Um amplificador real
// resolve isso com o capacitor de acoplamento entre as válvulas, que
// bloqueia DC e deixa o áudio passar. Aqui ele é um passa-alta de um polo
// em ~10 Hz (kCouplingHz no .cpp) na saída dos estágios 1 e 2 — do último
// não precisa: a renormalização já garante a faixa, e o resíduo DC de
// saída é pequeno e morre no primeiro passa-alta adiante na cadeia. Os
// capacitores só entram em cena com bias > 0; com bias 0 não há DC para
// bloquear e eles ficam fora do caminho.
//
// O POTENCIÔMETRO DE GAIN (parâmetro "gain", 0 a 1)
// Num ampli, o knob de Gain é um potenciômetro num lugar só: entre o
// primeiro e o segundo estágio. As válvulas têm ganho fixo; o knob escolhe
// quanto do sinal do primeiro chega ao segundo. Girar "drive" muda os três
// estágios de uma vez, e o ganho total cresce com o cubo: quase todo o
// curso útil ficava espremido no começo.
//
// A curva é a de um potenciômetro "audio": 10% no meio do curso, então a
// metade de cima do knob vale 20 dB de ganho, distribuídos por igual.
// Em 1 (o padrão) não atenua nada. Em 0 o pré fica mudo, como no ampli.
class Preamp : public OversampledModule
{
public:
    Preamp();

    // Posição do knob (0 a 1) -> fração do sinal que passa, e a volta.
    static float gainTaper(float position);
    static float gainPosition(float attenuation);

    // Quanto cada estágio empurra o sinal pra dentro da curva. Aplicado
    // igualmente aos 3 estágios nos presets legados. stage2/stage3 permitem
    // escalar o ganho dos dois estágios seguintes sem mudar o primeiro.
    void setDrive(float newDrive);
    float drive() const;

    // Corte do passa-baixa entre estágios, em Hz (ver o comentário da
    // classe).
    void setInterstageCutoff(float hertz);
    float interstageCutoff() const;

    // Deslocamento do ponto de operação de cada estágio — a fonte dos
    // harmônicos pares (ver "O BIAS" no comentário da classe). 0 = curva
    // simétrica, idêntica ao módulo antes do parâmetro existir.
    void setBias(float amount);
    float bias() const;

    // Liga/desliga o filtro entre estágios — ligado por padrão. Desligar
    // serve aos testes que conferem a curva da cascata com uma amostra só
    // (um passa-baixa, por definição, não deixa a primeira amostra passar
    // inteira).
    void setInterstageFilter(bool enabled);

    const char* name() const override;

    void prepare(double sampleRate, int blockSize) override;
    void reset() override;

    void process(std::vector<float>& buffer) override;

private:
    SmoothedValue m_smoothedDrive;
    SmoothedValue m_smoothedGain;


    double m_sampleRate = 44100.0;
    bool m_interstageFilter = true;

    // Estado do passa-baixa na saída de cada estágio. Só a thread de áudio
    // mexe, dentro do process().
    std::array<float, 3> m_interstageState{};

    // Estado dos capacitores de acoplamento (passa-alta de um polo) entre
    // os estágios 1->2 e 2->3 — entrada e saída anteriores de cada um. Só
    // a thread de áudio mexe, dentro do process().
    std::array<float, 2> m_couplingX{};
    std::array<float, 2> m_couplingY{};
};
