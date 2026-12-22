// Testes do dispositivo de áudio e do LiveEngine.
//
// TODOS usam o backend NULO do miniaudio, em que a biblioteca gera os blocos
// pelo relógio, sem placa de som. Isso permite verificar automaticamente que
// o dispositivo abre, que o callback roda na thread de áudio, que o DSP é
// executado e que os comandos chegam — sem depender de hardware, de permissão
// de microfone nem de alguém escutando.
//
// O que estes testes NÃO provam: que sai som pelo alto-falante. Isso só se
// verifica ouvindo, e o §50 do AI_GUIDELINES já diz que testes não substituem
// audição.
//
// A infra de verificação vive em test_helpers.h.

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "AudioDevice.h"
#include "Clipper.h"
#include "ParallelMarker.h"
#include <cmath>
#include "Delay.h"
#include "GainProcessor.h"
#include "LiveEngine.h"
#include "WavFile.h"
#include "test_helpers.h"

namespace
{
// Espera até o dispositivo processar pelo menos `wanted` blocos, ou desistir.
//
// Dormir por um tempo fixo tornaria o teste lento e ainda assim frágil em
// máquina carregada. Esperar por uma condição com prazo máximo é mais rápido
// no caso comum e mais robusto no caso ruim.
bool waitForBlocks(const AudioDevice& device, std::size_t wanted, int maxMillis = 3000)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxMillis);

    while (std::chrono::steady_clock::now() < deadline)
    {
        if (device.processedBlocks() >= wanted)
        {
            return true;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    return false;
}

bool waitForEngineBlocks(const LiveEngine& engine, std::size_t wanted, int maxMillis = 3000)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxMillis);

    while (std::chrono::steady_clock::now() < deadline)
    {
        if (engine.processedBlocks() >= wanted)
        {
            return true;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    return false;
}
}

// ---------------------------------------------------------------------

// O dispositivo abre e chama o callback repetidamente.
void testDeviceStartsAndCallsBack()
{
    std::cout << "o dispositivo abre e chama o callback\n";

    AudioDevice device;

    const bool started = device.start(
        [](float* output, const float*, std::size_t frames, std::size_t channels)
        {
            for (std::size_t i = 0; i < frames * channels; ++i)
            {
                output[i] = 0.0f;
            }
        },
        AudioDevice::Mode::Null, 48000.0, 128);

    check(started, "start devolveu true");

    if (!started)
    {
        std::cout << "          erro: " << device.lastError() << "\n";
        return;
    }

    check(device.isRunning(), "isRunning e verdadeiro");
    check(device.sampleRate() > 0.0, "negociou um sample rate");
    check(device.channelCount() > 0, "negociou pelo menos um canal");

    check(waitForBlocks(device, 5), "o callback rodou pelo menos 5 blocos");

    device.stop();
    check(!device.isRunning(), "parou depois do stop");
}

// stop() pode ser chamado sem start(), e duas vezes seguidas.
void testStopIsSafeToRepeat()
{
    std::cout << "stop repetido e seguro\n";

    AudioDevice device;

    device.stop();
    device.stop();

    check(!device.isRunning(), "continua parado");
}

// Iniciar duas vezes é recusado com mensagem.
void testDoubleStartIsRefused()
{
    std::cout << "iniciar duas vezes e recusado\n";

    AudioDevice device;

    const auto silence = [](float* output, const float*, std::size_t frames, std::size_t channels)
    {
        for (std::size_t i = 0; i < frames * channels; ++i)
        {
            output[i] = 0.0f;
        }
    };

    if (!device.start(silence, AudioDevice::Mode::Null))
    {
        check(false, "o primeiro start deveria ter funcionado");
        return;
    }

    check(!device.start(silence, AudioDevice::Mode::Null), "o segundo start devolve false");
    check(!device.lastError().empty(), "e explica o motivo");

    device.stop();
}

// Callback vazio é recusado antes de abrir qualquer coisa.
void testEmptyCallbackIsRefused()
{
    std::cout << "callback vazio e recusado\n";

    AudioDevice device;

    check(!device.start(nullptr, AudioDevice::Mode::Null), "start com callback nulo devolve false");
    check(!device.lastError().empty(), "com mensagem de erro");
}

// Parâmetros inválidos são recusados.
void testInvalidParametersAreRefused()
{
    std::cout << "parametros invalidos sao recusados\n";

    AudioDevice device;

    const auto silence = [](float* output, const float*, std::size_t frames, std::size_t channels)
    {
        for (std::size_t i = 0; i < frames * channels; ++i)
        {
            output[i] = 0.0f;
        }
    };

    check(!device.start(silence, AudioDevice::Mode::Null, 0.0, 128), "sample rate zero e recusado");
    check(!device.start(silence, AudioDevice::Mode::Null, 48000.0, 0), "bloco zero e recusado");
}

// O engine roda a cadeia dentro do callback.
void testEngineRunsTheChain()
{
    std::cout << "o engine roda a cadeia\n";

    LiveEngine engine;

    auto gain = std::make_unique<GainProcessor>();
    gain->setGain(2.0f);
    engine.chain().add(std::move(gain));

    const bool started = engine.start(AudioDevice::Mode::Null, 48000.0, 128);

    check(started, "o engine iniciou");

    if (!started)
    {
        std::cout << "          erro: " << engine.lastError() << "\n";
        return;
    }

    check(engine.isRunning(), "esta rodando");
    check(engine.sampleRate() > 0.0, "tem sample rate negociado");
    check(waitForEngineBlocks(engine, 5), "processou pelo menos 5 blocos");

    engine.stop();
    check(!engine.isRunning(), "parou");
}

// O sample rate negociado chega aos módulos.
//
// O driver pode devolver um valor diferente do pedido, e é o negociado que
// precisa alimentar o prepare() — senão o tempo do delay sairia errado.
void testNegotiatedSampleRateReachesModules()
{
    std::cout << "o sample rate negociado chega aos modulos\n";

    LiveEngine engine;

    auto echo = std::make_unique<Delay>();
    echo->setTime(0.5f);
    engine.chain().add(std::move(echo));

    if (!engine.start(AudioDevice::Mode::Null, 48000.0, 128))
    {
        check(false, "o engine deveria ter iniciado");
        return;
    }

    // O buffer do delay é dimensionado pelo tempo máximo vezes o sample rate.
    // Se o prepare tivesse recebido zero, ele estaria vazio.
    const auto& delay = static_cast<const Delay&>(engine.chain().moduleAt(0));

    check(delay.bufferSize() > 0, "o delay alocou o buffer circular");

    const std::size_t esperado = static_cast<std::size_t>(2.0 * engine.sampleRate()) + 1;
    check(delay.bufferSize() == esperado, "o tamanho corresponde ao sample rate negociado");

    engine.stop();
}

// Comandos chegam ao módulo com o áudio rodando.
//
// É o caso real: girar um knob enquanto a guitarra toca. O comando atravessa
// a fila sem bloqueio e é aplicado no início de um bloco.
void testCommandsReachModulesWhileRunning()
{
    std::cout << "comandos chegam com o audio rodando\n";

    LiveEngine engine;

    auto gain = std::make_unique<GainProcessor>();
    gain->setGain(1.0f);
    engine.chain().add(std::move(gain));

    if (!engine.start(AudioDevice::Mode::Null, 48000.0, 128))
    {
        check(false, "o engine deveria ter iniciado");
        return;
    }

    waitForEngineBlocks(engine, 3);

    check(engine.setParameter(0, 0, 4.0f), "o comando foi aceito pela fila");

    // Espera blocos suficientes para o comando ser consumido.
    const std::size_t antes = engine.processedBlocks();
    waitForEngineBlocks(engine, antes + 5);

    checkClose(engine.chain().moduleAt(0).parameterAt(0).value(), 4.0f,
               "o parametro chegou ao modulo");

    check(engine.setBypassed(0, true), "o bypass foi aceito");
    check(engine.resetModule(0), "o reset foi aceito");

    engine.stop();
}

// A cadeia continua íntegra depois de rodar.
void testChainSurvivesRunning()
{
    std::cout << "a cadeia sobrevive ao processamento\n";

    LiveEngine engine;

    engine.chain().add(std::make_unique<GainProcessor>());
    engine.chain().add(std::make_unique<Delay>());

    if (!engine.start(AudioDevice::Mode::Null, 48000.0, 128))
    {
        check(false, "o engine deveria ter iniciado");
        return;
    }

    waitForEngineBlocks(engine, 10);
    engine.stop();

    check(engine.chain().size() == 2, "os 2 modulos continuam la");
    check(std::string(engine.chain().moduleAt(0).name()) == "Gain", "o primeiro e o Gain");
    check(std::string(engine.chain().moduleAt(1).name()) == "Delay", "o segundo e o Delay");
}

void testCallbackWindow()
{
    CallbackMonitor monitor;
    monitor.reset(48000, 1.5, 2);
    check(!monitor.snapshot().window, "sem estatisticas antes do primeiro bloco");
    for (int i = 1; i <= 100; ++i) monitor.record(48, i);
    auto stats = monitor.snapshot();
    check(stats.window == 100 && stats.frames == 48 && stats.budgetMs == 1
          && stats.averageMs == 0.0505 && stats.p95Ms == 0.095 && stats.p99Ms == 0.099
          && stats.loadPercent == 5.05 && stats.inputBufferMs == 1.5 && stats.outputBufferMs == 2,
          "media, percentis e carga da janela parcial");
    monitor.record(48, 1000);
    monitor.record(48, 1000.1);
    for (int i = 0; i < 1500; ++i) monitor.record(i % 2 ? 96 : 48, 750);
    stats = monitor.snapshot();
    check(stats.window == 512 && stats.blocks == 1602 && stats.frames == 96
          && stats.budgetMs == 2 && stats.loadPercent == 50 && stats.averageMs == 0.75
          && stats.p99Ms == 0.75 && stats.worstMs > 1 && stats.overBudget == 1,
          "janela circular, prazos fracionarios e carga ponderada por frames");
    monitor.reset(44100);
    stats = monitor.snapshot();
    check(!stats.blocks && !stats.worstMs && !stats.overBudget && !stats.inputBufferMs,
          "reinicio descarta a sessao anterior");
}

void testDeclaredLatency()
{
    Oversampler oversampler;
    float peak = 0;
    std::size_t position = 0;
    for (std::size_t i = 0; i < 128; ++i)
    {
        const float y = std::abs(oversampler.process(i == 0 ? 1.0f : 0.0f, [](float x){ return x; }));
        if (y > peak) { peak = y; position = i; }
    }
    check(position == 31 && position == oversampler.latencySamples(), "pico do impulso do FIR");
    Clipper clipper;
    clipper.setOversampling(1);
    check(!clipper.latencySamples(), "sem atraso com oversampling desligado");

    ModuleChain chain;
    using Kind = ParallelMarker::Kind;
    chain.add(std::make_unique<Clipper>());
    chain.add(std::make_unique<ParallelMarker>(Kind::Split));
    chain.add(std::make_unique<Clipper>());
    chain.add(std::make_unique<ParallelMarker>(Kind::Branch));
    chain.add(std::make_unique<Clipper>());
    chain.add(std::make_unique<Clipper>());
    check(chain.latencySamples() == 93, "caminho mais longo, merge implicito");
    chain.add(std::make_unique<ParallelMarker>(Kind::Merge));
    chain.add(std::make_unique<Clipper>());
    check(chain.latencySamples() == 124, "serie depois do merge");
    chain.setBypassed(3, true);
    chain.setBypassed(7, true);
    check(chain.latencySamples() == 124, "via muda e modulo em bypass mantem a latencia");
}

// A medição de carga do callback fica disponível e é consistente.
void testCallbackTimingIsTracked()
{
    std::cout << "a medicao de duracao do callback funciona\n";

    LiveEngine engine;
    engine.chain().add(std::make_unique<GainProcessor>());

    if (!engine.start(AudioDevice::Mode::Null, 48000.0, 128))
    {
        check(false, "o engine deveria ter iniciado");
        return;
    }

    check(waitForEngineBlocks(engine, 10), "processou blocos suficientes para medir");

    const auto stats = engine.callbackStats();
    check(stats.window >= 10 && stats.frames == 128 && stats.sampleRate == 48000
          && stats.p95Ms <= stats.p99Ms && !stats.inputBufferMs && !stats.outputBufferMs,
          "estatisticas ao vivo sem simular hardware");
    check(engine.moduleMicros(0) < 0, "perfil desligado por padrao");
    engine.setModuleProfiling(true);
    check(waitForEngineBlocks(engine, engine.processedBlocks() + 35) && engine.moduleMicros(0) >= 0,
          "perfil publica custo por modulo");
    engine.setModuleProfiling(false);
    engine.setModuleProfiling(true);
    check(engine.moduleMicros(0) < 0, "nova ativacao descarta o lote anterior");
    engine.setModuleProfiling(false);
    engine.stop();

    // O pico é, por definição, o maior valor já visto — inclusive o do
    // último bloco medido.
    check(engine.maxCallbackMicros() >= engine.lastCallbackMicros(),
          "o pico nunca fica abaixo da duracao mais recente");
}

// Um engine sem módulo nenhum roda sem quebrar.
void testEmptyChainRuns()
{
    std::cout << "engine sem modulos\n";

    LiveEngine engine;

    if (!engine.start(AudioDevice::Mode::Null, 48000.0, 128))
    {
        check(false, "o engine deveria ter iniciado");
        return;
    }

    check(waitForEngineBlocks(engine, 5), "processou blocos com a cadeia vazia");

    engine.stop();
}

// Iniciar e parar várias vezes não vaza nem quebra.
void testRestartCycles()
{
    std::cout << "ciclos de start e stop\n";

    LiveEngine engine;
    engine.chain().add(std::make_unique<GainProcessor>());

    bool todosIniciaram = true;

    for (int i = 0; i < 3; ++i)
    {
        if (!engine.start(AudioDevice::Mode::Null, 48000.0, 128))
        {
            todosIniciaram = false;
            break;
        }

        waitForEngineBlocks(engine, 2);
        engine.stop();
    }

    check(todosIniciaram, "3 ciclos de start/stop funcionaram");
    check(!engine.isRunning(), "terminou parado");
}

// O ReampRecorder (Fase 18) ligado ao engine grava as duas tracks enquanto
// o áudio roda, sem travar nem perder blocos.
//
// O QUE ESTE TESTE NÃO PROVA
// O backend Nulo não tem hardware nenhum — a entrada que chega em
// processBlock() é sempre silêncio (ver o comentário no topo do arquivo).
// Então este teste não consegue provar que a track seca e a processada
// têm CONTEÚDOS diferentes (as duas seriam silêncio de qualquer forma,
// mesmo com um Gain no meio — 0 vezes qualquer ganho continua 0). O que
// ele prova é a FIAÇÃO: que reampRecorder() existe, que start()/stop()
// funcionam com o motor rodando de verdade, e que as duas tracks terminam
// com o MESMO tamanho — a sincronia que o reamp depende. Divergência de
// conteúdo real só se prova com uma guitarra de verdade tocando, ou no
// teste isolado de ReampRecorder (test_reamp_recorder.cpp), que não
// depende do backend nulo.
void testReampRecorderCapturesWhileEngineRuns()
{
    std::cout << "ReampRecorder grava as duas tracks com o engine rodando\n";

    const auto dryPath = std::filesystem::temp_directory_path() / "ibifx_test_live_reamp_seco.wav";
    const auto wetPath = std::filesystem::temp_directory_path() / "ibifx_test_live_reamp_processado.wav";

    LiveEngine engine;

    auto gain = std::make_unique<GainProcessor>();
    gain->setGain(4.0f);
    engine.chain().add(std::move(gain));

    if (!engine.start(AudioDevice::Mode::Null, 48000.0, 128))
    {
        check(false, "o engine deveria ter iniciado");
        return;
    }

    engine.reampRecorder().start(dryPath.string(), wetPath.string());
    check(engine.reampRecorder().isRecording(), "comecou a gravar com o motor ja rodando");

    check(waitForEngineBlocks(engine, 10), "processou blocos suficientes gravando");

    engine.reampRecorder().stop();
    engine.stop();

    check(std::filesystem::exists(dryPath), "a track seca foi escrita");
    check(std::filesystem::exists(wetPath), "a track processada foi escrita");

    const WavFile dryFile = wav::read(dryPath.string());
    const WavFile wetFile = wav::read(wetPath.string());

    check(dryFile.frameCount() == wetFile.frameCount(),
          "as duas tracks terminam com o mesmo tamanho (sincronizadas)");
    check(dryFile.frameCount() > 0, "alguma coisa foi de fato gravada");

    std::error_code ignored;
    std::filesystem::remove(dryPath, ignored);
    std::filesystem::remove(wetPath, ignored);
}

void testCallbackFailureIsContained()
{
    AudioDevice device;
    const auto fail = [](float*, const float*, std::size_t, std::size_t) { throw 1; };
    check(device.start(fail, AudioDevice::Mode::Null), "callback de teste iniciado");
    check(waitForBlocks(device, 2), "a excecao nao saiu do callback");
    device.stop();
    check(!device.lastError().empty(), "controle recebe diagnostico da falha");
}

void testActiveChainLifetime()
{
    LiveEngine engine;
    engine.chain().add(std::make_unique<GainProcessor>());
    engine.chain().add(std::make_unique<GainProcessor>());
    if (!engine.start(AudioDevice::Mode::Null))
    {
        check(false, "inicio com dispositivo nulo");
        return;
    }
    ModuleChain candidate;
    candidate.add(std::make_unique<Delay>());
    check(!engine.start(AudioDevice::Mode::Null), "segundo start nao altera os buffers em uso");
    check(!engine.lastError().empty(), "segundo start explica o erro");
    try
    {
        candidate.swapModules(engine.chain());
        check(false, "nao deveria trocar a cadeia ativa");
    }
    catch (const std::logic_error&) {}
    bool refused = false;
    try { engine.chain().clear(); }
    catch (const std::logic_error&) { refused = true; }
    check(refused && engine.chain().size() == 2, "cadeia ativa protegida contra reconstrucao");
    check(engine.toggleBypass(0, 2), "equipamento composto aceito");
    check(waitForEngineBlocks(engine, engine.processedBlocks() + 3), "motor segue tocando");
    check(engine.chain().isBypassed(0) && engine.chain().isBypassed(1), "bypass de grupo publicado");
    engine.stop();
    engine.setBypassed(0, true);
    candidate.pushMidiCommand({Command::Type::SetBypass, 0, 0, 1});
    engine.chain().swapModules(candidate);
    check(engine.chain().size() == 1 && candidate.size() == 2, "montagem anterior preservada");
    check(!engine.chain().pendingCommandCount() && !candidate.pendingMidiCommandCount(),
          "a troca descarta os pedidos de ambas as montagens");
    engine.chain().swapModules(candidate);
    check(engine.chain().size() == 2 && engine.chain().isBypassed(0), "restaura estado do rig anterior");
    engine.chain().clear();
    check(engine.chain().empty(), "edicao liberada depois de stop");
    check(engine.start(AudioDevice::Mode::Null), "reinicio antes da destruicao");
    // O destrutor deve aguardar o callback mesmo sem stop explícito.
}

int main()
{
    std::cout << "\n=== testes do dispositivo de audio e do LiveEngine ===\n\n";

    testDeviceStartsAndCallsBack();
    testStopIsSafeToRepeat();
    testDoubleStartIsRefused();
    testEmptyCallbackIsRefused();
    testInvalidParametersAreRefused();
    testEngineRunsTheChain();
    testCallbackWindow();
    testDeclaredLatency();
    testCallbackTimingIsTracked();
    testNegotiatedSampleRateReachesModules();
    testCommandsReachModulesWhileRunning();
    testChainSurvivesRunning();
    testEmptyChainRuns();
    testCallbackFailureIsContained();
    testActiveChainLifetime();
    testRestartCycles();
    testReampRecorderCapturesWhileEngineRuns();

    return reportResults();
}
