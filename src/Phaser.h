#pragma once

#include <array>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Phaser — quatro filtros all-pass em série, varridos por um LFO e
// misturados meio a meio com o sinal seco.
//
// COMO UM FILTRO QUE "DEIXA TUDO PASSAR" CRIA UM EFEITO
// Um all-pass não muda o volume de nenhuma frequência — só o ATRASO de
// fase de cada uma. Sozinho, é inaudível. Somado com o sinal seco, as
// frequências em que o atraso deu exatamente meia volta (180°) chegam
// invertidas e se cancelam: viram vales (notches) no espectro. Quando o
// LFO move os filtros, os vales andam — é o "uóóóm" do phaser.
//
// POR QUE QUATRO ESTÁGIOS = DOIS VALES (MXR PHASE 90)
// Um all-pass de 1ª ordem com frequência de corte fc atrasa a fase em
// φ(f) = 2·atan(f/fc): 90° em fc, chegando a 180° só no infinito. Com
// quatro iguais em série, o total vai de 0 a 720°, passando por 180° e por
// 540° — dois cancelamentos, dois vales:
//
//     180° -> cada estágio 45°  -> f = fc · tan(22,5°) = 0,414 · fc
//     540° -> cada estágio 135° -> f = fc · tan(67,5°) = 2,414 · fc
//
// A análise da ElectroSmash mede os vales do Phase 90 em 58 Hz e 340 Hz no
// extremo grave da varredura: as duas contas acima dão fc ≈ 141 Hz, que é
// exatamente o limite que os resistores de 24k em paralelo com os JFETs
// impõem. É o ponto de partida aqui; o LFO sobe fc até kHighestHz.
//
// REALIMENTAÇÃO: O R28 DO BLOCK LOGO
// O Phase 90 "script" (o original) não tem. O "block logo" leva a saída do
// quarto estágio, por R28 = 24 kΩ, ao nó inversor do segundo, cujo resistor
// de realimentação é de 10 kΩ: a saída do segundo estágio recebe
// -10/24 = -0,417 da saída final. feedback = 0 é o script, 0,417 é o block
// logo. O laço passa pelos estágios 3 e 4 sem atraso; a amostra atual é
// resolvida em forma fechada, porque cada all-pass tem saída a·x + estado.
//
// O LFO E O JFET
// O oscilador de relaxação do pedal gera uma onda triangular na tensão de
// gate dos JFETs. Na região linear, a condutância do JFET varia em linha
// reta com essa tensão, e o corte do estágio é proporcional a 1/24 kΩ mais
// essa condutância. Por isso o corte anda linear em Hz entre 141 Hz (JFET
// cortado) e kHighestHz: o vale passa depressa pelo grave e demora mais no
// agudo. A curvatura de carga RC do oscilador não foi modelada.
//
// A VOZ 1, MEDIDA
// O parâmetro interno voice escolhe o modelo. Zero, o padrão, é o descrito
// acima. Um segue uma referência medida: seco e cópia se somam sem perder
// volume, a saída volta para a ENTRADA do segundo estágio (o laço passa por
// três estágios, não dois) e o corte varre só de 696 a 2.077 Hz, com a curva
// de carga do oscilador. Com três estágios no laço, a cópia sai mais forte no
// grave, 1/(1 - f), que no agudo, 1/(1 + f): o som ganha corpo e os vales não
// chegam a zerar.
class Phaser : public AudioModule
{
public:
    Phaser();

    // Velocidade do LFO, em Hz (o único knob do Phase 90).
    void setRate(float hertz);
    float rate() const;

    // Fração da saída devolvida ao segundo estágio (0 a 0,7; 0,417 é o R28).
    void setFeedback(float amount);
    float feedback() const;

    const char* name() const override;

    void prepare(double sampleRate, int blockSize) override;
    void reset() override;

    void process(std::vector<float>& buffer) override;

private:
    double m_sampleRate = 44100.0;
    double m_phase = 0.0;

    // Estado de cada all-pass: a entrada e a saída da amostra anterior.
    struct Stage
    {
        float previousInput = 0.0f;
        float previousOutput = 0.0f;
    };
    std::array<Stage, 4> m_stages{};

    void processMeasured(std::vector<float>& buffer);

    SmoothedValue m_smoothedFeedback;
};
