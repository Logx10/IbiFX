#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "AudioDevice.h"
#include "DiLooper.h"
#include "RigTransition.h"
#include "ModuleChain.h"
#include "OutputAnalyzer.h"
#include "PickupSimulator.h"
#include "PracticeSession.h"
#include "ReampRecorder.h"
#include "Tuner.h"

// LiveEngine — liga o dispositivo de áudio à cadeia de módulos.
//
// O QUE ELE RESOLVE
// O driver entrega as amostras INTERCALADAS (L R L R L R...), enquanto os
// módulos processam um canal por vez, num std::vector<float>. Alguém precisa
// converter entre os dois formatos — e não pode alocar para isso, porque a
// conversão acontece dentro do callback.
//
// Este é esse alguém. Os buffers de trabalho nascem no start(), no domínio de
// controle, e o callback apenas os reutiliza.
//
// A entrada da guitarra é mono. Split/Branch podem abrir dois buses de saída
// para posicionar amps e cabinets à esquerda/direita; sem Split a saída
// continua igual nos dois canais.
//
// Efeitos genuinamente estéreo, como um ping-pong delay, precisariam de outro
// desenho, e esse desenho depende de decidir antes o que "estéreo" significa
// para cada módulo.
//
// SEM ENTRADA, SILÊNCIO
// No modo de só reprodução não há sinal de entrada, e o engine alimenta a
// cadeia com zeros. Isso não é inútil: um delay com eco pendente continua
// devolvendo som, e é assim que dá para ouvir a cauda de um efeito.
//
// COMO MUDAR ALGO ENQUANTO TOCA
// Não chame add(), remove() nem move() com o dispositivo rodando: elas
// realocam o vetor de módulos e a thread de áudio estaria percorrendo ele.
// Para mudanças durante o som, use os métodos abaixo, que passam pela fila de
// comandos e nunca bloqueiam.
class LiveEngine
{
public:
    // O engine é dono de um dispositivo com thread ativa e de uma cadeia com
    // índices atômicos. Nada disso deve ser copiado ou movido.
    LiveEngine() = default;
    ~LiveEngine();
    LiveEngine(const LiveEngine&) = delete;
    LiveEngine& operator=(const LiveEngine&) = delete;
    LiveEngine(LiveEngine&&) = delete;
    LiveEngine& operator=(LiveEngine&&) = delete;

    // A cadeia processada. Monte-a ANTES de chamar start().
    ModuleChain& chain();
    const ModuleChain& chain() const;

    // Controle. Enquanto houver pedido, chame pollRig() entre quadros.
    // Uma confirmação bem-sucedida invalida referências à cadeia antiga.
    void requestRig(RigTransition::Request request);
    bool rigBusy() const { return m_rigs.busy(); }
    std::optional<RigTransition::Result> pollRig() { return m_rigs.poll(); }

    // Abre o dispositivo, prepara os módulos com o sample rate negociado e
    // começa a processar. Devolve false em caso de falha.
    bool start(AudioDevice::Mode mode = AudioDevice::Mode::Duplex,
               double sampleRate = 48000.0,
               int blockSize = 128);

    void stop();

    bool isRunning() const;

    // Sem dispositivo: prepara como start() e deixa quem chama entregar os
    // blocos. Serve para comparar o motor nativo com o WASM amostra a
    // amostra, pelo mesmo processBlock() do callback.
    bool prepareOffline(double sampleRate, int blockSize);
    // Como o callback: entrada e saída intercaladas com `channels` canais,
    // e só o primeiro canal da entrada é lido. Só depois de
    // prepareOffline() e com o dispositivo parado; frames até blockSize.
    bool renderOffline(const float* input, float* output, std::size_t frames, std::size_t channels);

    // Ajusta um parâmetro com o áudio rodando, pela fila de comandos.
    // Devolve false se a fila estiver cheia.
    bool setParameter(std::size_t moduleIndex, std::size_t parameterIndex, float value);

    // Liga ou desliga o bypass de um módulo com o áudio rodando.
    bool setBypassed(std::size_t moduleIndex, bool bypassed);

    // A decisão usa o estado no instante do consumo, inclusive se dois
    // cliques chegarem entre os mesmos blocos.
    bool toggleBypass(std::size_t firstModule, std::size_t moduleCount = 1);

    // Descarta o estado acumulado de um módulo com o áudio rodando.
    bool resetModule(std::size_t moduleIndex);

    // Pico do sinal antes e depois da cadeia, para medidores de nível.
    //
    // Escritos pela thread de áudio, lidos pela interface — atômicos pelo
    // mesmo motivo do Parameter. O valor decai sozinho a cada bloco: um
    // medidor que só sobe ficaria travado no maior pico de sempre.
    float inputPeak() const;
    float outputPeak() const;

    // Loudness (LUFS), true peak e espectro da saída. Os valores se leem de
    // qualquer thread; requestReset() zera o integrado no próximo bloco.
    OutputAnalyzer& analyzer() { return m_analyzer; }

    // Informações do dispositivo negociado.
    double sampleRate() const;
    std::size_t channelCount() const;
    std::string deviceName() const;
    std::string captureDeviceName() const;
    std::string lastError() const;
    CallbackStats callbackStats() const { return m_device.callbackStats(); }
    void setModuleProfiling(bool enabled) { m_rigs.profiler().enable(enabled); }
    bool moduleProfiling() const { return m_rigs.profiler().enabled(); }
    double moduleMicros(std::size_t index) const { return m_rigs.profiler().micros(index); }
    std::size_t processedBlocks() const;

    // Repassados do AudioDevice — ver o comentário lá sobre o que significam
    // e por que orçamento de bloco é o jeito certo de olhar para latência.
    std::uint64_t lastCallbackMicros() const;
    std::uint64_t maxCallbackMicros() const;
    std::size_t overBudgetBlocks() const;
    std::size_t rerouteCount() const;
    std::size_t interruptionCount() const;

    // Acesso ao gravador de reamp (Fase 18) — start()/stop() são chamados
    // do domínio de controle. Sempre existe, mesmo sem gravar nada: é por
    // isso que não há um setReampRecorder() trocando um ponteiro enquanto
    // o áudio roda — isso teria a mesma corrida de trocar a cadeia (ver
    // ModuleChain.h). pushBlock() já não faz nada quando não está
    // gravando, então tê-lo sempre presente custa só uma checagem atômica
    // por bloco.
    ReampRecorder& reampRecorder();

    // Acesso à sessão de prática (Fase 19) — play()/loadBackingTrack()/
    // etc são chamados do domínio de controle. Mesma política do
    // reampRecorder(): sempre existe, e processar sem nada carregado nem
    // nada gravando custa só algumas checagens baratas por bloco.
    //
    // A ORDEM EM processBlock() IMPORTA: a sessão de prática mistura
    // backing track e clique DEPOIS do ReampRecorder já ter capturado o
    // sinal processado — senão a track "processada" do reamp sairia
    // contaminada com a faixa de apoio e o clique, que não fazem parte do
    // que se quer reamplificar depois.
    PracticeSession& practiceSession();

    // O loop de DI para timbrar sem tocar (ver DiLooper.h): grava a
    // guitarra seca e, ao tocar, coloca o take NO LUGAR da entrada, antes da
    // cadeia — e também antes do afinador e do reamp, que passam a ouvir o
    // take. Mesma política do reampRecorder(): sempre existe, e parado custa
    // uma leitura atômica por bloco.
    DiLooper& diLooper();

    // Afinador sempre à mão, sem precisar entrar na cadeia. Ele escuta o
    // sinal SECO (antes dos pedais), como um afinador de verdade no começo
    // do pedalboard — uma distorção na frente bagunçaria a leitura.
    //
    // Desligado por padrão: a análise do YIN custa CPU na thread de áudio
    // (ver Tuner.h), então só roda enquanto alguém está olhando para ele.
    // Com mute ligado, a saída fica em silêncio enquanto o afinador está
    // ativo — afinar sem o som passar pelo resto da cadeia.
    void setTunerEnabled(bool enabled);
    bool isTunerEnabled() const;
    void setTunerMuted(bool muted);
    bool isTunerMuted() const;
    const Tuner& tuner() const;

    // Simulacao de captador global, antes da cadeia. Pode mudar com o audio
    // ligado; a thread de audio suaviza a troca. Nao altera o sinal seco.
    void setPickupMode(PickupSimulator::Mode mode);
    PickupSimulator::Mode pickupMode() const;
    // Brilho e volume da conversao, em dB.
    void setPickupTrim(double toneDb, double levelDb);
    double pickupToneDb() const;
    double pickupLevelDb() const;

private:
    // Prepara cadeia, gravador, prática e afinador numa taxa. Só com o
    // dispositivo parado — ver start().
    void prepareAll(double sampleRate, int blockSize);
    // Reserva os buffers do callback, com folga sobre o bloco pedido.
    void reserveBuffers(int blockSize);

    // Chamado na thread de áudio.
    void processBlock(float* output, const float* input, std::size_t frameCount, std::size_t channelCount);

    std::string m_startError;
    AudioDevice m_device;
    RigTransition m_rigs;
    ReampRecorder m_reampRecorder;
    PracticeSession m_practiceSession;
    DiLooper m_diLooper;
    Tuner m_tuner;
    PickupSimulator m_pickupSimulator;

    std::atomic<bool> m_tunerEnabled{false};
    std::atomic<bool> m_tunerMuted{false};

    // Só a thread de áudio lê e escreve: detecta a borda de "acabou de
    // ligar" para zerar a janela do afinador ali mesmo, sem que a interface
    // precise chamar reset() de outra thread.
    bool m_tunerWasEnabled = false;

    // Buffer mono de trabalho, alocado no start(). O callback só muda o
    // tamanho lógico dele, nunca a capacidade — então não aloca.
    std::size_t m_maxFrames = 0;
    std::size_t m_offlineFrames = 0;
    std::vector<float> m_monoBuffer;
    // Durante o processamento estéreo guarda R; antes da prática vira R-L.
    std::vector<float> m_stereoBuffer;

    // Cópia do sinal ANTES da cadeia, para o ReampRecorder e o afinador —
    // só preenchida quando um dos dois precisa dela (ver processBlock()). Mesma política de
    // alocação do m_monoBuffer: reservado no start(), nunca redimensionado
    // além da capacidade dentro do callback.
    std::vector<float> m_dryBuffer;

    std::atomic<float> m_inputPeak{0.0f};
    std::atomic<float> m_outputPeak{0.0f};

    OutputAnalyzer m_analyzer;
};
