#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// BackingTrackPlayer — toca um arquivo de apoio sincronizado ao relógio
// compartilhado (Fase 16: "Load, play, seek, loop A/B").
//
// POR QUE PLAY/SEEK/LOOP NÃO APARECEM AQUI
// Já existem no MasterTransport (Fase 14), e não por acaso: o motivo de
// construir o relógio compartilhado ANTES das backing tracks era
// justamente este — qualquer consumidor que leia a posição do transport
// ganha play/stop/seek/loop de graça, sem reimplementar nada. Esta classe
// não guarda nem referencia um MasterTransport: ela só faz duas coisas que
// ele não pode fazer por ela — carregar um arquivo e, dada uma posição
// (que quem chama já leu de algum transport), dizer qual amostra dele
// toca ali. Isso também a deixa testável sem precisar montar um transport
// de verdade.
//
// Se o transport de quem chama estiver com loop ligado entre os pontos A
// e B, quando a posição dele voltar para A (ver o comentário de
// MasterTransport::advance() sobre preservar o excesso por módulo), basta
// chamar process() de novo com essa posição — é o "loop A/B" do título da
// fase, resolvido por composição, não por código novo aqui.
//
// ESTÉREO COMO CENTRO E DIFERENÇA
// A cadeia do IbiFX entrega um buffer mono; o LiveEngine guarda o estéreo à
// parte, como a diferença entre os lados (direita - esquerda). A faixa usa a
// mesma forma: o centro (média dos canais) é somado ao buffer mono, e a
// diferença, ao outro. Numa saída mono basta ignorar a diferença, e o
// resultado é a média de sempre.
//
// A conversão de sample rate acontece ao carregar a faixa ou mudar a taxa
// do motor, fora da thread de áudio. A cópia original fica guardada para
// evitar conversões sucessivas quando o dispositivo de áudio muda.
class BackingTrackPlayer
{
public:
    // A faixa pronta para tocar, na taxa do motor e na velocidade escolhida.
    struct Rendered
    {
        std::vector<float> samples;     // centro
        std::vector<float> difference;  // direita - esquerda; vazio = mono
    };

    BackingTrackPlayer() = default;

    // Define o sample rate do motor e reconverte uma faixa já carregada
    // quando necessário. Chamar apenas com o áudio parado.
    void prepare(double sampleRate);

    // Lê um .wav, reduz a mono e converte à taxa do motor. Lança se o arquivo
    // não puder ser lido. Chamar apenas com o áudio parado.
    void load(const std::string& path);

    // O mesmo em dois passos, para o som não parar durante o cálculo:
    // prepareTrack() converte e estica fora da thread de áudio e pode rodar
    // com outra faixa tocando; adopt() só troca os vetores e exige o áudio
    // parado. Quem lê o arquivo é quem chama (ver TrackReader.h).
    struct Source
    {
        std::vector<float> samples;     // centro, na taxa do arquivo
        std::vector<float> difference;  // direita - esquerda; vazio = mono
        double sampleRate = 0.0;
    };
    struct Prepared
    {
        Source source;
        Rendered rendered;
    };
    Prepared prepareTrack(Source source) const;
    void adopt(Prepared track);

    // A faixa original, na velocidade normal: é nela que se mede o BPM.
    const Source& source() const;

    // A faixa como ela está tocando.
    const Rendered& rendered() const;

    bool isLoaded() const;
    std::uint64_t lengthSamples() const;
    double lengthSeconds() const;

    void setVolume(float volume);
    float volume() const;

    // Velocidade de estudo, de 0,5 (metade) a 1,25, sem mudar o tom (ver
    // TimeStretch.h). Recalcula a faixa inteira: chamar apenas com o áudio
    // parado. A duração (lengthSamples) muda junto: a 0,5 a faixa dura o
    // dobro.
    void setSpeed(double speed);
    double speed() const;

    // setSpeed() em dois passos, para o som não parar durante o cálculo:
    // renderAtSpeed() só lê a cópia original e pode rodar com o áudio
    // tocando; adoptSpeed() troca o vetor e exige o áudio parado.
    Rendered renderAtSpeed(double speed) const;
    void adoptSpeed(double speed, Rendered rendered);
    static double clampSpeed(double speed);

    // Soma o trecho do arquivo correspondente à posição informada ao
    // buffer. startPositionSamples é a posição, no relógio de QUALQUER
    // transport que quem chama esteja usando, do PRIMEIRO frame deste
    // buffer — mesmo contrato do Metronome::process(). Depois do fim do
    // arquivo, sem loop que traga de volta, fica em silêncio — não trava,
    // não repete a última amostra, não lança.
    //
    // difference, se houver, tem o tamanho do buffer e recebe a diferença
    // entre os lados. silentFrames deixa o começo do buffer intocado, sem
    // mudar a conta da posição: é como a contagem termina no meio de um bloco.
    void process(std::vector<float>& buffer, std::uint64_t startPositionSamples, std::vector<float>* difference = nullptr,
                 std::size_t silentFrames = 0);

private:
    Rendered render(const Source& source, double speed) const;

    double m_sampleRate = 48000.0;
    double m_speed = 1.0;
    Source m_original;
    Rendered m_rendered;
    // Atômico: a interface muda o volume com o áudio rodando.
    std::atomic<float> m_volume{1.0f};
};
