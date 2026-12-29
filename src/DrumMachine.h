#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "MasterTransport.h"

// DrumMachine — bateria de estudo: kit sintetizado + sequenciador de
// padrões, preso ao MasterTransport.
//
// ORIGEM
// As vozes são um porte do DrumSynth do SoundCraft
// (soundcraft-dsp/src/plugins/drums.rs, licença MIT, ver
// third_party/SOUNDCRAFT_DSP_LICENSE-MIT), junto com o mínimo que ele usa
// de biquad.rs e util.rs (o biquad RBJ, o gerador xorshift de ruído, o
// "flush" de denormais). Mesma síntese, mesmos envelopes, mesmos valores
// padrão dos parâmetros (que aqui viram constantes). A fila de eventos MIDI
// e os parâmetros de usuário do original ficaram de fora: quem dispara as
// vozes é o sequenciador abaixo.
//
// COMO AS VOZES SÃO SINTETIZADAS
// Nenhuma amostra gravada; tudo nasce de osciladores, ruído e filtros, com
// envelopes exponenciais (coeficiente que cai 60 dB no tempo pedido):
//   - Bumbo e tons: senoide com queda de afinação (170 -> 48 Hz no bumbo)
//     mais um estalo de ruído passa-baixas bem curto.
//   - Caixa: senoide curta (260 -> 185 Hz) + ruído passa-altas 1,2 kHz /
//     passa-baixas 9 kHz (a "esteira").
//   - Palma: três rajadas de ruído passa-banda a 11 ms e uma cauda difusa.
//   - Chimbal, prato de ataque e condução: banco de seis ondas quadradas em
//     frequências inarmônicas mais ruído, por dois passa-altas. O chimbal
//     fechado abafa ("choke") o aberto que estiver soando.
// São 24 vozes; sem voz livre, a mais antiga é roubada.
//
// COMO O SEQUENCIADOR LÊ O TRANSPORT
// Igual ao Metronome: a origem da grade do transport (posição 0, se ninguém
// a mudar) é o início de um compasso 4/4, e o BPM
// vem do transport. Cada estilo tem uma grade (4 passos por tempo =
// semicolcheias; 3 por tempo = tercinas no shuffle) e um padrão de um ou
// dois compassos. O passo absoluto k começa na amostra
// llround(origem + k * amostrasPorPasso), sempre derivado da posição absoluta,
// nunca acumulado, para não derivar quando a conta não é inteira. Em cada
// bloco, os passos que caem dentro de [início, início + tamanho) disparam
// exatamente na amostra certa: o bloco é renderizado até ali, as vozes
// disparam, e a renderização continua.
//
// SALTOS DE POSIÇÃO (seek, loop)
// Só dispara o que cai dentro do bloco atual: um salto para frente não
// "recupera" passos pulados, e um salto para trás não dispara rajada
// nenhuma. Repetir a mesma posição não redispara o passo que acabou de
// tocar (mesma regra do m_lastTriggeredBeat do Metronome). As vozes que
// estavam soando continuam soando depois do salto; reset() as cala.
//
// TEMPO REAL
// process() não aloca: o banco de vozes é criado no construtor e prepare()
// só ajusta a taxa de amostragem. process() antes de prepare() roda a
// 48 kHz. Volume e estilo são atômicos (a interface muda com o áudio
// rodando) e lidos uma vez por bloco; o volume anda em rampa linear ao
// longo do bloco, sem degrau.
class DrumMachine
{
public:
    explicit DrumMachine(const MasterTransport& transport);
    ~DrumMachine();

    DrumMachine(const DrumMachine&) = delete;
    DrumMachine& operator=(const DrumMachine&) = delete;

    void prepare(double sampleRate);

    // Cala todas as vozes e esquece o último passo disparado, sem tocar em
    // volume e estilo. O volume "pula" direto para o valor pedido.
    void reset();

    // Volume do kit, 0 a 1 (fora disso é limitado). Em 1, os picos ficam
    // por volta de -6 dBFS.
    void setVolume(float volume);
    float volume() const;

    // Índice do estilo, 0 a styleCount() - 1 (fora disso é limitado). A
    // troca vale a partir do próximo bloco, na mesma grade de tempo.
    void setStyle(int style);
    int style() const;

    static int styleCount();
    // Nome para exibição; nullptr fora do intervalo.
    static const char* styleName(int style);

    // SOMA a bateria (mono) ao buffer. startPositionSamples é a posição,
    // no relógio do MasterTransport, do PRIMEIRO frame do buffer (lida
    // antes de advance(), como no Metronome).
    void process(std::vector<float>& buffer, std::uint64_t startPositionSamples);

    // O mesmo com a posição (que pode ser negativa) e o "tocando" ditos por
    // quem chama. Com running falso, só as vozes que já soavam continuam.
    void processAt(std::vector<float>& buffer, std::int64_t startPositionSamples, bool running);

private:
    struct Voice;

    void triggerStep(int style, std::int64_t absoluteStep);
    void trigger(int instrument, float velocity);
    float renderSample();

    const MasterTransport& m_transport;

    float m_sampleRate = 48000.0f;
    std::atomic<float> m_volume{0.8f};
    std::atomic<int> m_style{0};

    // Volume aplicado no fim do último bloco (ponto de partida da rampa).
    float m_currentVolume = 0.8f;

    std::vector<Voice> m_voices;
    std::uint64_t m_voiceCounter = 0;
    std::size_t m_clapGap = 528;

    // Último passo absoluto disparado. Pode ser negativo: antes da origem da
    // grade os passos são contados para trás.
    static constexpr std::int64_t kNoStep = std::numeric_limits<std::int64_t>::min();
    std::int64_t m_lastTriggeredStep = kNoStep;
};
