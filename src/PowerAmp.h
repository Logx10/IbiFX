#pragma once

#include <array>
#include <vector>

#include "AudioModule.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"
#include "VoiceFilter.h"

// PowerAmp — o estágio final, que "respira" com a intensidade de quem toca.
//
// A DIFERENÇA PARA O Preamp
// O Preamp reage amostra a amostra: cada uma passa pela cascata e sai
// saturada de acordo com o valor DELA mesma, sem memória de nada antes.
// Um amplificador de válvula de verdade tem outro comportamento no estágio
// de saída: a fonte de alimentação tem capacitores que armazenam energia, e
// sob demanda sustentada de corrente — tocar palhetadas fortes e contínuas —
// a tensão disponível CAI um pouco, momento a momento. É o fenômeno chamado
// "sag" (afundamento). Com menos tensão disponível, o estágio de saída
// satura mais fácil, comprimindo o som. E como a tensão leva um tempo pra
// se recuperar depois que a demanda cai, o efeito tem memória: uma seção
// tocada forte deixa a amplitude seguinte um pouco mais comprimida, mesmo
// que ela mesma seja mais fraca. É a origem do "peso"/"borracha" que se
// descreve em amplificadores valvulados sob carga pesada — power amp
// comprime a MÚSICA, não a amostra.
//
// COMO MODELAMOS ISSO
// "supply" é a tensão da fonte, 1 em repouso. A corrente que a potência
// entrega a puxa para baixo, e ela age em duas frentes:
//
//        teto   = supply                  (menos tensão, menos excursão)
//        ganho  = drive * sqrt(supply)    (a válvula também amplifica menos)
//        saída  = supply * tanh(drive * entrada / sqrt(supply))
//
// A raiz vem da lei de 3/2 da válvula: a transcondutância cai mais devagar
// que a tensão. O resultado é o que se ouve num amp de verdade: a palhetada
// sai inteira, a sustentação afunda, e uma nota fraca logo depois de um
// acorde forte sai mais baixa e volta aos poucos. Sag NÃO aumenta volume.
// (A versão anterior aumentava o drive com o envelope da entrada, o que
// vencia a queda do teto e deixava o som mais alto.)
//
// DOIS CAPACITORES
// A fonte tem um reservatório que esvazia e enche em algumas dezenas de ms
// (parâmetro "sagTime": ~25 ms num Plexi, 72 ms medidos num Bassman) e um
// nó filtrado mais lento (telas e pré, 120 ms). A tensão usada é a média
// dos dois: o rápido dá o aperto depois da palhetada, o lento dá a
// respiração entre um acorde e outro.
//
// QUANTO CAI
//
//        queda = 75% * sag^1,5 * demanda
//
// Os amps que lembramos cedem de 5% a 20%, o que cabe na metade de baixo do
// knob; a potência 1,5 dá resolução ali. Cada receita usa a posição que dá a
// queda do circuito dela. Dali para cima é exagero de propósito, para quem
// quer ouvir o amp ofegar.
//
// SAG LOAD (parâmetro "sagLoad", fora do painel)
// Cada receita trabalha a potência num nível diferente. sagLoad diz quanta
// corrente aquela saída representa, para um acorde forte exigir a fonte por
// inteiro em qualquer amp.
//
// sag = 0 desliga o efeito inteiramente (supply = 1): vira um único estágio
// de saturação comum, sem memória nenhuma.
//
// LIMITES DA CURVA
// A saída da curva é supply * tanh(...), sempre dentro de [-1, +1]. O FIR
// de oversampling, o acoplamento e a carga do falante depois dela podem passar disso
// em transientes; o limiter final continua responsável pelo teto da cadeia.
//
// CONTROLES E ACOPLAMENTO FINAL
// Drive, Sag e Presence caminham em rampas de 20 ms após prepare(), para
// girar controles sem saltos. O parâmetro coupling, em Hz, representa o
// bloqueio de DC na saída. Zero preserva presets legados; as novas receitas
// usam 5 Hz, exceto o Silver preservado como referência de timbre.
//
// PRESENCE (parâmetro "presence", 0 a 1)
// O knob que dá a "mordida" de um Marshall. No circuito real ele não é um
// EQ comum: ele alivia a realimentação negativa do estágio de potência nos
// agudos. Com menos realimentação, os agudos ganham mais ganho DENTRO do
// power amp — saem mais altos e saturam mais. Por isso aqui o realce de
// agudos (a partir de ~2,5 kHz, até ~+9,5 dB) acontece ANTES da tanh, e
// não depois: um presence aplicado depois da saturação seria só um treble
// a mais; antes, ele muda o caráter da distorção. Em 0 (o padrão) não faz
// nada, e o PowerAmp soa como sempre soou.
//
// CARGA DO FALANTE (parâmetro "load", fora do painel)
// A impedância do falante não é plana: tem um pico na ressonância do grave e
// sobe nos agudos. Numa potência de pentodos sem realimentação negativa, como
// a do AC30, a tensão de saída acompanha essa curva; com realimentação, só um
// pouco (0,2 no Tweed, no 45 e no American Clean). Isso acontece DEPOIS da
// distorção: o grave cresce sem embolar e os harmônicos saem mais abertos. Um
// EQ antes da curva não dá o mesmo som. 0 (o padrão) é a saída plana; 1 é a
// curva medida na referência, de +9 dB em 107 Hz. A demanda da fonte é lida
// antes da carga.
class PowerAmp : public OversampledModule
{
public:
    PowerAmp();

    // Saturação de base, sem nenhum sag — o que sobra com sag = 0.
    void setDrive(float newDrive);
    float drive() const;

    // Quanto a fonte cede sob demanda. 0 = fonte ideal, sem sag.
    void setSag(float amount);
    float sag() const;

    // Realce de agudos no estágio de potência — ver o comentário da classe.
    void setPresence(float amount);
    float presence() const;

    const char* name() const override;

    void prepare(double sampleRate, int blockSize) override;
    void reset() override;

    void process(std::vector<float>& buffer) override;

private:
    double m_sampleRate = 44100.0;

    // Demanda recente de corrente nos dois capacitores da fonte, de 0
    // (repouso) a 1 (potência a pleno). Só o process() lê e escreve.
    float m_reservoirDemand = 0.0f;
    float m_screenDemand = 0.0f;

    // O grave do sinal (passa-baixa de um polo); sinal - isto = o agudo que
    // o presence realça.
    float m_presenceLow = 0.0f;

    SmoothedValue m_driveRamp;
    SmoothedValue m_sagRamp;
    SmoothedValue m_presenceRamp;
    float m_dcX = 0.0f;
    float m_dcY = 0.0f;

    void prepareLoad();
    std::array<VoiceFilter, 3> m_loadFilters;
    float m_load = 0.0f;
};
