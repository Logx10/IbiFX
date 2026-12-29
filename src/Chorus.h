#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Chorus — o primeiro efeito de modulação do IbiFX: soma ao sinal uma cópia
// dele mesmo atrasada por um tempo que OSCILA.
//
// DE ONDE VEM O "CORO"
// Duas guitarras tocando a mesma parte nunca estão perfeitamente juntas:
// uma adianta e atrasa alguns milissegundos em relação à outra, e a
// afinação das duas difere um pouco. O pedal imita isso com uma só: uma
// cópia atrasada de poucos milissegundos (curto demais para ouvir como eco) cujo atraso
// sobe e desce devagar. Atraso crescendo = a cópia "anda mais devagar" =
// soa um pouco mais grave; atraso diminuindo = um pouco mais aguda. Somada
// à original, essa cópia levemente desafinada que vai e volta é a ondulação
// característica do chorus.
//
// O QUE O OSCILADOR (LFO) CONTROLA: O CLOCK DO BBD
// Nos Boss CE-1 (modo chorus) e CE-2, um triângulo lento move o clock do
// BBD, e o atraso é o número de estágios dividido pelo dobro do clock:
//
//     clock  = 110 kHz × (1 + 0,251 × depth × triângulo)
//     atraso = 1024 / (2 × clock)
//
// depth 0 deixa o atraso fixo em 4,65 ms. depth 1 varre de 3,7 a 6,2 ms,
// como as medições de clock do CE-2. Rate vai de 0,1 a 5 Hz; o CE-2 cobre
// de 0,3 a 3,5 Hz.
//
// ATRASO FRACIONÁRIO: INTERPOLAÇÃO DE HERMITE
// O atraso do chorus quase nunca cai numa amostra inteira — ele desliza
// continuamente. Ler só amostras inteiras faria o atraso andar em degraus,
// e cada degrau soaria como um estalo. Interpolar entre as vizinhas resolve;
// a interpolação linear (média ponderada de duas) seria a mais simples, mas
// abafa os agudos de um jeito que varia junto com a fração — o próprio
// chorus ficaria "piscando" de brilho. Hermite usa quatro vizinhas e
// preserva bem mais do agudo, a um custo pequeno.
//
// VOZ 1: O CE-1
// O parâmetro interno voice escolhe o chip. Zero, o padrão, é o CE-2 descrito
// acima. Um é o CE-1, com metade dos estágios: a cópia fica entre 1,27 e
// 2,80 ms, em linha reta, e para um instante no atraso mais curto. Com esse
// atraso, a soma cancela os médios, não as cordas graves. A cópia perde um
// pouco de agudo, e a saída sobe 3,5 dB no meio do Mix para não cair de
// volume ao ligar.
//
// VOZ 2: RACK DIGITAL
// Usada por dentro do StereoChorus. A cópia fica em 12 ms e anda até 4 ms para
// cada lado, em linha reta e sem filtro. Com o atraso longo, os cancelamentos
// ficam estreitos e se espalham: o equilíbrio entre grave e agudo não muda.
//
// VOZ 3: O CE-2 COM OS FILTROS
// O mesmo atraso da voz 0, mais o que o circuito põe no caminho da cópia: um
// passa-baixa de terceira ordem antes do BBD e outro igual depois, que deixam
// a cópia 5 dB mais baixa em 6,6 kHz, e dois passa-altas, em 48 e 14,6 Hz. A
// ênfase de agudos do pedal se cancela na saída e fica de fora, como a
// saturação do BBD. O volume segue a regra da voz 1.
//
// MONO, COMO TODO O RESTO
// Um chorus de pedal estéreo manda a cópia para um lado e a original para
// o outro; aqui a cadeia é mono (ver LiveEngine.h), então as duas são
// somadas no mesmo canal — que é exatamente o que um chorus mono de pedal
// clássico faz.
//
// SEM REALIMENTAÇÃO
// A cópia atrasada não volta para o buffer (isso seria um flanger). Com
// mix até 1 e entrada em [-1, +1], a saída fica perto de [-1, +1] — só a
// interpolação de Hermite pode passar um pouco disso numa transição
// brusca, e o Limiter no fim da cadeia existe para isso.
class Chorus : public AudioModule
{
public:
    Chorus();

    const char* name() const override;

    // Aloca o buffer para o maior atraso possível. Domínio de controle.
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;

    void process(std::vector<float>& buffer) override;

    // Velocidade da ondulação, em Hz.
    void setRate(float hertz);
    float rate() const;

    // Quanto do atraso o LFO varre, de 0 (fixo) a 1 (de 5 a 12 ms).
    void setDepth(float amount);
    float depth() const;

    // 0 = só o sinal original, 1 = só a cópia modulada. 0,5 é o chorus
    // clássico: as duas no mesmo volume.
    void setMix(float amount);
    float mix() const;

    std::size_t bufferSize() const;

    // 0 = CE-2 sem filtros, 1 = CE-1, 2 = rack digital, 3 = CE-2.
    void setVoice(int voice);

    // Fase do LFO depois de prepare() e reset(), em ciclos. O StereoChorus
    // usa 0,5 no canal direito: quando um atraso cresce, o outro diminui.
    void setStartPhase(double cycles);

private:
    // Passa-baixa Sallen-Key de terceira ordem do CE-2, pela bilinear.
    struct BbdLowPass
    {
        double b0 = 1.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;
        std::array<double, 3> state{};

        void prepare(double sampleRate);
        double process(double input);
    };

    void clearFilters();

    BbdLowPass m_antiAlias, m_reconstruction;
    std::array<double, 2> m_bassState{};
    std::array<double, 2> m_bassCoefficient{};
    double m_startPhase = 0.0;
    double m_sampleRate = 44100.0;

    std::vector<float> m_circular;
    std::size_t m_writePosition = 0;
    // Trecho do buffer usado pelas vozes 0 e 1. A voz 2 usa ele inteiro.
    std::size_t m_shortSize = 0;

    // Fase do LFO, em ciclos (0 a 1). double: somar um incremento minúsculo
    // em float, milhões de vezes, acumularia erro e o rate derivaria.
    double m_phase = 0.0;

    // Passa-baixa da cópia, só na voz 1.
    float m_wetState = 0.0f;
    float m_wetCoefficient = 1.0f;

    SmoothedValue m_smoothedDepth;
    SmoothedValue m_smoothedMix;
};
