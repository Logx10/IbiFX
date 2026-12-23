#pragma once

#include <optional>
#include <string>
#include <vector>

#include "AudioModule.h"
#include "ConvolutionEngine.h"
#include "FractionalDelay.h"
#include "MicBlend.h"
#include "SmoothedValue.h"

// Cabinet — simula o alto-falante, o gabinete e o microfone, via convolução
// com uma impulse response gravada de verdade.
//
// POR QUE ISTO É DIFERENTE DE UM EQ
// Um EQ tenta imitar o TIMBRE de um gabinete ajustando bandas de frequência
// à mão. Uma impulse response CAPTURA o comportamento real de um gabinete
// específico, com um microfone específico, numa posição específica —
// convolver com ela reproduz matematicamente o que aquele sistema faria com
// o sinal, não uma aproximação por tentativa e erro.
//
// ONDE ISTO FICA NA CADEIA CONCEITUAL
// `Preamp -> Tone Stack -> Power Amp` (Fase 9) termina no sinal elétrico
// que sairia dos alto-falantes de um amplificador. O Cabinet é o próximo
// elo: o que acontece DEPOIS disso, entre o alto-falante de verdade, o ar
// da sala e o microfone que captou tudo — a etapa final antes do sinal
// virar uma gravação.
//
// A MATEMÁTICA VIVE EM ConvolutionEngine — ver o comentário lá: conta
// direta nos primeiros taps e FFT no resto, para IRs longas não pesarem na
// thread de áudio.
//
// mix PADRÃO EM 1.0, DIFERENTE DE Delay/Reverb
// Delay e Reverb normalmente se misturam com o sinal seco. Um cabinet sim
// substitui o timbre inteiro — sem ele, o sinal "cru" da distorção soa
// nasal e sem corpo, porque nunca passou pelo filtro natural de um
// alto-falante real. Por isso o padrão aqui é 100% molhado; mix existe
// para quem quiser misturar por gosto, não porque seja o uso comum.
//
// DOIS MICROFONES
// Um estúdio costuma gravar o mesmo alto-falante com dois microfones, por
// exemplo um dinâmico colado e um de fita mais longe. O Cabinet aceita uma
// segunda IR (mic B) e soma as duas:
//
//     molhado = (1 − blend)·A + blend·(±B)
//
// - blend: 0 é só o mic A, 1 é só o mic B.
// - offset: atraso de B em ms, de −1 a 1. Negativo atrasa A. Corrige ou
//   imita a distância entre os dois microfones, ~34 cm por ms.
// - invert: inverte a polaridade de B.
// Cada IR é normalizada sozinha, então os dois chegam no mesmo volume. O
// risco é o cancelamento de fase: micBlendReport() mede a mistura e sugere
// o alinhamento (ver MicBlend.h). Sem mic B, os três controles não fazem
// nada e o custo é o de um microfone.
//
// TIMBRE DO MICROFONE (IR DE MICROFONE EM SÉRIE)
// Há IRs que medem só um microfone, sem alto-falante (bibliotecas como a
// MicIRP). Elas não servem como IR de gabinete nem como mic B: somadas em
// paralelo, deixariam passar o sinal sem o filtro do alto-falante. O lugar
// delas é em SÉRIE, depois da caixa: caixa -> microfone. Como as duas são
// lineares, a IR do microfone é convolvida uma vez com a do gabinete (e com
// a do mic B) ao carregar; o áudio continua fazendo uma convolução por
// microfone. A IR do microfone é aparada no que tem energia (até 50 ms),
// então quase não alonga a do gabinete. O volume é normalizado de novo
// depois da soma, como em qualquer IR.
class Cabinet : public AudioModule
{
public:
    Cabinet();

    // Carrega uma impulse response de um arquivo .wav. Lança
    // std::runtime_error se o arquivo não puder ser lido — ver
    // loadImpulseResponse() em IRLoader.h. Chame isto do domínio de
    // controle (ao montar a cadeia, ao trocar de preset), nunca durante o
    // process().
    //
    // A IR pode estar em qualquer taxa de amostragem: se o Cabinet já foi
    // preparado, ela é convertida aqui mesmo para a taxa do motor; se não,
    // a conversão acontece no prepare(). Ver prepare().
    void loadImpulseResponseFile(const std::string& path);

    // Caminho da última IR carregada, ou vazio se nenhuma foi. Existe para
    // que um preset consiga salvar de volta o arquivo em uso — é o único
    // estado do Cabinet que não é um Parameter.
    const std::string& irPath() const;

    // O arquivo do preset não existe nesta máquina. O Cabinet passa o sinal
    // direto e guarda o caminho, para que salvar de novo não perca a IR.
    void markImpulseResponseMissing(const std::string& path);
    bool impulseResponseMissing() const { return m_irMissing; }

    // Segundo microfone. Mesmas regras da IR principal: domínio de
    // controle, qualquer taxa, nível normalizado.
    void loadSecondImpulseResponseFile(const std::string& path);
    const std::string& secondIrPath() const { return m_secondIrPath; }
    void markSecondImpulseResponseMissing(const std::string& path);
    bool secondImpulseResponseMissing() const { return m_secondIrMissing; }
    void clearSecondImpulseResponse();
    bool hasSecondMicrophone() const { return !m_originalSecondIr.empty(); }

    // Timbre do microfone, em série com as IRs do gabinete. Mesmas regras:
    // domínio de controle, qualquer taxa, nível normalizado.
    void loadMicImpulseResponseFile(const std::string& path);
    const std::string& micIrPath() const { return m_micIrPath; }
    void markMicImpulseResponseMissing(const std::string& path);
    bool micImpulseResponseMissing() const { return m_micIrMissing; }
    void clearMicImpulseResponse();
    bool hasMicColor() const { return !m_originalMicIr.empty(); }

    // A mistura atual dos dois microfones, ou vazio sem os dois. Aloca e
    // faz FFTs: domínio de controle.
    std::optional<micblend::Report> micBlendReport() const;

    // Quanto do sinal convolvido entra na saída.
    void setMix(float amount);
    float mix() const;

    const char* name() const override;

    // Converte a IR para sampleRate, se ela foi gravada em outra taxa — sem
    // isso, uma IR de 44100 Hz num motor a 48000 Hz soa com as ressonâncias
    // do gabinete ~9% mais agudas. Aloca: domínio de controle, como todo
    // prepare().
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;

    void process(std::vector<float>& buffer) override;

private:
    // Entrega ao ConvolutionEngine a IR original convertida para
    // m_sampleRate (ou como está, se a taxa ainda não é conhecida).
    void applyImpulseResponse();

    // Uma IR na taxa do motor (ou como está, se a taxa ainda não é
    // conhecida), com o volume compensado.
    std::vector<float> atEngineRate(const std::vector<float>& ir, double irRate) const;

    // A IR do gabinete na taxa do motor, já passada pelo timbre do
    // microfone, se houver um.
    std::vector<float> withMicColor(const std::vector<float>& ir, double irRate) const;

    ConvolutionEngine m_engine;
    std::string m_irPath;
    bool m_irMissing = false;

    ConvolutionEngine m_secondEngine;
    std::string m_secondIrPath;
    bool m_secondIrMissing = false;
    std::vector<float> m_originalSecondIr;
    double m_secondIrSampleRate = 0.0;
    // Só a thread de áudio lê; o controle muda junto com a IR.
    bool m_hasSecond = false;

    std::string m_micIrPath;
    bool m_micIrMissing = false;
    std::vector<float> m_originalMicIr;
    double m_micIrSampleRate = 0.0;

    FractionalDelay m_delayA, m_delayB;
    SmoothedValue m_blend, m_offset, m_polarity;

    // A IR como veio do arquivo (só com o volume normalizado, ver
    // normalizeImpulseResponseLevel() em IRLoader.h), e a taxa dela.
    // Guardada para poder reconverter se o motor for preparado de novo em
    // outra taxa — converter a partir de uma IR já convertida acumularia
    // erro.
    std::vector<float> m_originalIr;
    double m_irSampleRate = 0.0;

    // 0 até o primeiro prepare(): taxa do motor ainda desconhecida.
    double m_sampleRate = 0.0;
};
