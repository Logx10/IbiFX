#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "AudioGraph.h"
#include "LiveEngine.h"
#include "PedalboardUI.h"
#include "ChainArgs.h"
#include "Clipper.h"
#include "Delay.h"
#include "GainProcessor.h"
#include "GearLibrary.h"
#include "ModuleChain.h"
#include "NamDiagnostics.h"
#include "PedalboardChain.h"
#include "Preset.h"
#include "PresetManager.h"
#include "SoftClipper.h"
#include "Tuner.h"
#include "WavFile.h"
#include "offline.h"

// Demo do IbiFX.
//
// Monta uma cadeia em tempo de execução e a manipula sem recompilar: lista os
// parâmetros que existem, ajusta um deles pelo id, desliga um módulo e
// reordena a cadeia.
//
// A parte importante é o que o setParameter() abaixo NÃO faz: ele não
// menciona GainProcessor, Clipper nem SoftClipper. Recebe dois textos e um
// número, e é só disso que um preset, um controlador MIDI ou um knob de tela
// dispõem.

// Imprime um buffer alinhado, para comparação visual.
void printBuffer(const char* label, const std::vector<float>& buffer)
{
    std::cout << std::left << std::setw(24) << label << std::right;

    for (float sample : buffer)
        std::cout << std::fixed << std::setprecision(2) << std::setw(8) << sample;

    std::cout << '\n';
}

// Descreve a cadeia em uma linha, marcando os módulos em bypass.
void printChain(const ModuleChain& chain)
{
    std::cout << "cadeia: ";

    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        if (i > 0)
            std::cout << " -> ";

        std::cout << chain.moduleAt(i).name();

        if (chain.isBypassed(i))
            std::cout << " (bypass)";
    }

    std::cout << "\n\n";
}

// Lista todos os parâmetros da cadeia, com valor, faixa e forma normalizada.
void printParameters(const ModuleChain& chain)
{
    std::cout << std::left << std::setw(20) << "MODULO"
              << std::setw(12) << "ID"
              << std::setw(10) << "VALOR"
              << std::setw(16) << "FAIXA"
              << "NORMALIZADO\n";

    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        const AudioModule& module = chain.moduleAt(i);

        for (std::size_t p = 0; p < module.parameterCount(); ++p)
        {
            const Parameter& parameter = module.parameterAt(p);

            const std::string range = std::to_string(static_cast<int>(parameter.minValue()))
                                    + " .. "
                                    + std::to_string(static_cast<int>(parameter.maxValue()));

            std::cout << std::left << std::setw(20) << module.name()
                      << std::setw(12) << parameter.id()
                      << std::fixed << std::setprecision(2)
                      << std::setw(10) << parameter.value()
                      << std::setw(16) << range
                      << parameter.normalized() << '\n';
        }
    }

    std::cout << '\n';
}

// Ajusta um parâmetro sem saber de que tipo é o módulo.
//
// Percorre a cadeia procurando o módulo pelo nome e o parâmetro pelo id. É
// exatamente a operação que um preset ou um mapeamento MIDI precisa fazer.
bool setParameter(ModuleChain& chain,
                  const std::string& moduleName,
                  const std::string& parameterId,
                  float value)
{
    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        if (moduleName != chain.moduleAt(i).name())
            continue;

        Parameter* parameter = chain.moduleAt(i).findParameter(parameterId);

        if (parameter == nullptr)
            return false;

        parameter->setValue(value);
        return true;
    }

    return false;
}

// Processa uma cópia do sinal original e imprime entrada e saída.
void runChain(ModuleChain& chain, const std::vector<float>& original)
{
    printChain(chain);

    std::vector<float> buffer = original;
    printBuffer("entrada:", buffer);

    chain.process(buffer);
    printBuffer("saida:", buffer);
}

// Demonstração no terminal, com buffers pequenos e valores conferíveis.
void runTerminalDemo()
{

    // Valores escolhidos para o ganho 4.0 produzir os três casos de uma vez:
    // amostras que continuam na faixa, uma que cai exatamente no teto
    // (0.25 * 4 = 1.0) e várias que estouram.
    const std::vector<float> original = {0.0f, 0.1f, 0.2f, 0.25f, 0.3f, 0.5f, -0.4f, -0.9f};

    ModuleChain chain;
    chain.add(std::make_unique<GainProcessor>());
    chain.add(std::make_unique<Clipper>());

    std::cout << "1. PARAMETROS DA CADEIA — descobertos, nao codificados\n\n";
    printParameters(chain);

    std::cout << "2. AJUSTE GENERICO — setParameter(\"Gain\", \"gain\", 4.0)\n\n";
    setParameter(chain, "Gain", "gain", 4.0f);
    runChain(chain, original);

    std::cout << "\n3. FORA DA FAIXA — o teto do Clipper vai ate 2.0\n\n";
    setParameter(chain, "Clipper", "threshold", 99.0f);
    std::cout << "pedimos 99.0 e o parametro guardou "
              << chain.moduleAt(1).parameterAt(0).value() << "\n\n";
    setParameter(chain, "Clipper", "threshold", 1.0f);

    std::cout << "4. BYPASS — o clipper continua na cadeia, mas e pulado\n\n";
    chain.setBypassed(1, true);
    runChain(chain, original);

    std::cout << "\n5. CORTE TROCADO — o clipper sai, o softclipper entra\n\n";
    chain.remove(1);
    chain.add(std::make_unique<SoftClipper>());
    runChain(chain, original);

    std::cout << "\nno hard clipping, 1.20 / 2.00 / -3.60 viraram todos o mesmo valor.\n";
    std::cout << "no soft, eles continuam distinguiveis entre si.\n";

    // -----------------------------------------------------------------
    // O DELAY — o primeiro modulo com memoria.
    // -----------------------------------------------------------------
    //
    // Sample rate de 10 Hz é absurdo para áudio e ideal para ver o efeito:
    // com time = 0.3 s o atraso dá exatamente 3 amostras, e os ecos cabem
    // numa linha de terminal.
    //
    // A entrada é um impulso — um único 1.0 seguido de silêncio. Onde ele
    // reaparecer na saída é, literalmente, o atraso do módulo.
    std::cout << "\n\n6. DELAY — um impulso e seus ecos (10 Hz, 0.3 s, feedback 0.5)\n\n";

    ModuleChain echoChain;
    echoChain.add(std::make_unique<Delay>());
    echoChain.prepare(10.0, 16);

    setParameter(echoChain, "Delay", "time", 0.3f);
    setParameter(echoChain, "Delay", "feedback", 0.5f);
    setParameter(echoChain, "Delay", "mix", 1.0f);

    std::vector<float> impulso(13, 0.0f);
    impulso[0] = 1.0f;

    printBuffer("impulso:", impulso);
    echoChain.process(impulso);
    printBuffer("ecos:", impulso);

    std::cout << "\ncada eco vale metade do anterior: 1.00, 0.50, 0.25, 0.12...\n";
    std::cout << "e por isso que feedback >= 1.0 nunca pararia de crescer.\n";

    // O eco continua vivo dentro do módulo: o buffer circular ainda guarda o
    // que foi gravado. Processar silêncio agora traz o resto dos ecos.
    std::cout << "\n7. O ESTADO ATRAVESSA OS BLOCOS — agora entra so silencio\n\n";

    std::vector<float> silencio(13, 0.0f);

    printBuffer("silencio:", silencio);
    echoChain.process(silencio);
    printBuffer("ecos:", silencio);

    std::cout << "\nnada entrou, e mesmo assim saiu som: e a memoria do delay.\n";

    // reset() descarta essa memória sem tocar nos parâmetros.
    std::cout << "\n8. RESET — descarta o eco pendente\n\n";

    echoChain.reset();

    std::vector<float> depoisDoReset(13, 0.0f);
    echoChain.process(depoisDoReset);
    printBuffer("apos reset:", depoisDoReset);

    std::cout << "\nsilencio absoluto: o reset esvaziou o buffer circular.\n";

    // -----------------------------------------------------------------
    // SMOOTHING — por que mudar um parametro de uma vez estala.
    // -----------------------------------------------------------------
    //
    // A entrada é um sinal constante de 1.0, o mais simples possível de ler:
    // qualquer coisa que apareça na saída veio do parâmetro, não do sinal.
    //
    // 500 Hz faz a rampa padrão de 20 ms durar exatamente 10 amostras.
    std::cout << "\n\n9. SMOOTHING — ganho indo de 1.0 para 0.0\n\n";

    GainProcessor semRampa;
    semRampa.setGain(0.0f);

    std::vector<float> abrupto(12, 1.0f);
    semRampa.process(abrupto);

    GainProcessor comRampa;
    comRampa.prepare(500.0, 16);
    comRampa.setGain(0.0f);

    std::vector<float> suave(12, 1.0f);
    comRampa.process(suave);

    printBuffer("sem prepare:", abrupto);
    printBuffer("com rampa:", suave);

    std::cout << "\nsem rampa o valor cai de 1.00 para 0.00 entre duas amostras vizinhas.\n";
    std::cout << "esse degrau nao estava no sinal: o ouvido escuta um clique.\n";
    std::cout << "com rampa a queda leva 10 amostras e a onda continua continua.\n";

    // -----------------------------------------------------------------
    // O GRAFO — roteamento que a cadeia linear nao consegue fazer.
    // -----------------------------------------------------------------
    //
    // Na cadeia, cada modulo recebe a saida do anterior. Aqui o sinal se
    // divide em dois caminhos independentes e volta a se somar:
    //
    //              ┌── Gain x2 ──┐
    //     entrada ─┤             ├─ saida
    //              └── Gain x3 ──┘
    //
    // Numa fila isso seria impossivel: o segundo caminho receberia a saida
    // do primeiro em vez do sinal original, e o resultado seria x6 em vez
    // de x2 + x3 = x5.
    std::cout << "\n\n10. GRAFO — dois caminhos paralelos somados\n\n";

    AudioGraph graph;

    auto caminhoA = std::make_unique<GainProcessor>();
    caminhoA->setGain(2.0f);
    const AudioGraph::NodeId noA = graph.addNode(std::move(caminhoA));

    auto caminhoB = std::make_unique<GainProcessor>();
    caminhoB->setGain(3.0f);
    const AudioGraph::NodeId noB = graph.addNode(std::move(caminhoB));

    graph.connectFromInput(noA);
    graph.connectFromInput(noB);
    graph.connectToOutput(noA);
    graph.connectToOutput(noB);

    graph.prepare(1000.0, 16);

    std::vector<float> paralelo = {1.0f, 0.5f, -0.25f, 0.1f};
    printBuffer("entrada:", paralelo);
    graph.process(paralelo);
    printBuffer("A(x2) + B(x3):", paralelo);

    std::cout << "\ncada caminho recebeu o sinal ORIGINAL, nao a saida do outro.\n";
    std::cout << "1.00 virou 2.00 + 3.00 = 5.00, e nao 1.00 x 2 x 3 = 6.00.\n";

    // Um ciclo nao tem ordem valida: para processar A e preciso B, e para
    // processar B e preciso A. O connect() recusa antes de criar.
    std::cout << "\n11. CICLO — o grafo recusa realimentacao sem atraso\n\n";

    auto extra = std::make_unique<GainProcessor>();
    const AudioGraph::NodeId noC = graph.addNode(std::move(extra));
    graph.connect(noA, noC);

    std::cout << "conectar C -> A fecharia um ciclo? "
              << (graph.wouldCreateCycle(noC, noA) ? "sim" : "nao") << "\n";

    try
    {
        graph.connect(noC, noA);
        std::cout << "conexao aceita (isto seria um bug)\n";
    }
    catch (const std::exception& error)
    {
        std::cout << "recusada: " << error.what() << "\n";
    }

    std::cout << "\nordem de processamento: ";
    for (AudioGraph::NodeId id : graph.processingOrder())
    {
        std::cout << graph.moduleAt(id).name() << "(" << id << ") ";
    }
    std::cout << "\n";
}

// Mostra os valores que os módulos realmente guardaram.
//
// Não são necessariamente os pedidos: a faixa de cada parâmetro limita o que
// entra. Imprimir o valor efetivo evita a confusão de pedir feedback 2.0 e
// não entender por que o som não cresce sem parar.
void printChainSettings(const ModuleChain& chain)
{
    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        const AudioModule& module = chain.moduleAt(i);

        for (std::size_t p = 0; p < module.parameterCount(); ++p)
        {
            const Parameter& parameter = module.parameterAt(p);

            std::cout << "  " << std::left << std::setw(20) << module.name()
                      << std::setw(10) << parameter.id()
                      << std::fixed << std::setprecision(2) << parameter.value() << "\n";
        }
    }

    std::cout << "\n";
}

void printUsage(const char* program)
{
    std::cout << "uso:\n"
              << "  " << program << "                          demonstracao no terminal\n"
              << "  " << program << " --generate saida.wav     gera um sinal de teste\n"
              << "  " << program << " entrada.wav saida.wav    processa um arquivo\n"
              << "  " << program << " --live [segundos] [bloco] [opcoes]  toca ao vivo pela placa de som\n"
              << "                            bloco: tamanho do bloco em amostras (padrao 128)\n"
              << "                            --no-toggle: nao alterna o bypass do drive sozinho\n"
              << "                            aceita as mesmas opcoes de cadeia do processamento\n"
              << "                            de arquivo (--cabinet, --tonestack...), mas elas\n"
              << "                            precisam vir DEPOIS de segundos/bloco\n"
              << "  " << program << " --tuner [segundos]       afinador (padrao 60s)\n"
              << "  " << program << " --devices                testa o dispositivo sem hardware\n"
              << "  " << program << " --list-gear [pasta-irs]  lista pedais, amplis, cabinets e rack\n"
              << "  " << program << " --nam-info arquivo.nam [taxa] [bloco]  confere um modelo NAM e\n"
              << "                          mede o custo dele (padrao 48000 Hz, bloco 128)\n"
              << "  " << program << " --inspect-audio entrada.wav pasta-nova [flags da cadeia]\n"
              << "  " << program << " --ui [opcoes]            pedaleira interativa no terminal\n"
              << "  " << program << " --ui-demo [opcoes]       a pedaleira sem placa de som\n"
              << "                            --ui e --ui-demo tambem aceitam as opcoes de cadeia\n"
              << "\n"
              << "opcoes de cadeia (processamento de arquivo, --live, --ui e --ui-demo):\n"
              << "  --gate-threshold N  piso do noise gate      (0 a 0.3,  padrao 0.005)\n"
              << "  --gate-release N    decay nominal (s)       (0.01 a 1, padrao 0.15)\n"
              << "  --comp-threshold N  piso do compressor (dB) (-60 a 0,  padrao -20)\n"
              << "  --comp-ratio N      taxa de compressao      (1 a 20,   padrao 4.0)\n"
              << "  --comp-attack N     ataque do compressor(s) (0.001 a 0.5, padrao 0.01)\n"
              << "  --comp-release N    release do compressor(s)(0.01 a 2, padrao 0.15)\n"
              << "  --highpass N   corta grave antes do drive  (20 a 2000, padrao 100)\n"
              << "  --gain N       volume antes da distorcao   (-8 a 8,   padrao 6.0)\n"
              << "  --drive N      quantidade de distorcao     (0 a 100,  padrao 4.0)\n"
              << "  --asymmetric   troca a distorcao simetrica por uma assimetrica\n"
              << "  --bias N       polarizacao (so com --asymmetric) (-1 a 1, padrao 0.3)\n"
              << "  --preamp       troca a distorcao por 3 estagios de saturacao em cascata\n"
              << "  --preamp-drive N  (so com --preamp)  (0.1 a 5, padrao 1.0)\n"
              << "  --tonestack    acrescenta o tone stack (bass/mid/treble) do ampli\n"
              << "  --tone-bass N     (so com --tonestack)  (0 a 1, padrao 0.5)\n"
              << "  --tone-mid N      (so com --tonestack)  (0 a 1, padrao 0.5)\n"
              << "  --tone-treble N   (so com --tonestack)  (0 a 1, padrao 0.5)\n"
              << "  --time N       atraso do eco em segundos   (0 a 2,    padrao 0.28)\n"
              << "  --feedback N   quantas repeticoes          (0 a 0.95, padrao 0.45)\n"
              << "  --mix N        quanto do eco na saida      (0 a 1,    padrao 0.35)\n"
              << "  --reverb-decay N    duracao da cauda        (0 a 0.98, padrao 0.5)\n"
              << "  --reverb-damping N  quanto a cauda escurece (0 a 1,    padrao 0.5)\n"
              << "  --reverb-mix N      quanto do reverb na saida (0 a 1,  padrao 0.3)\n"
              << "  --poweramp      acrescenta o estagio de power amp (com sag) no fim\n"
              << "  --poweramp-drive N  (so com --poweramp)  (0.1 a 5, padrao 1.0)\n"
              << "  --poweramp-sag N    (so com --poweramp)  (0 a 1,   padrao 0.3)\n"
              << "  --cabinet arquivo.wav  convolve com uma impulse response\n"
              << "  --cabinet-mix N     (so com --cabinet)   (0 a 1,   padrao 1.0)\n"
              << "  --preset arquivo.ibifxpreset  monta a cadeia a partir de um preset,\n"
              << "                          ignorando as demais opcoes acima\n"
              << "  --save-preset arquivo.ibifxpreset  grava a cadeia montada neste\n"
              << "                          comando (com --preset ou com as flags)\n"
              << "  --stomp ID     poe um pedal da GearLibrary (repetivel, na ordem dada)\n"
              << "  --amp ID       escolhe o ampli\n"
              << "  --nam arquivo.nam  usa uma captura NAM como ampli (mono)\n"
              << "  --cab ID       escolhe o cabinet (gabinete + microfone, de irs/)\n"
              << "  --rack ID      poe um efeito de rack (repetivel)\n"
              << "  --irs PASTA    onde procurar cabinets (padrao irs)\n"
              << "                 com qualquer uma dessas, a cadeia e o rig, e as\n"
              << "                 flags classicas sao ignoradas (--preset vence o rig)\n"
              << "  --no-gate       tira o noise gate da cadeia\n"
              << "  --no-compressor tira o compressor da cadeia\n"
              << "  --no-highpass  tira o filtro da cadeia\n"
              << "  --no-drive     tira a distorcao da cadeia\n"
              << "  --no-delay     tira o eco da cadeia\n"
              << "  --no-reverb    tira o reverb da cadeia\n"
              << "\n"
              << "valores fora da faixa param na borda, como o batente de um knob.\n"
              << "\n"
              << "exemplos:\n"
              << "  " << program << " audio/guitar.wav audio/limpo.wav --gain 1 --no-drive\n"
              << "  " << program << " audio/guitar.wav audio/suave.wav --gain 2 --drive 1.5 --mix 0.2\n"
              << "  " << program << " audio/guitar.wav audio/crunch.wav --highpass 250 --gain 2 --drive 2 --no-delay\n"
              << "  " << program << " audio/guitar.wav audio/fuzz.wav --gain 8 --drive 40\n"
              << "  " << program << " --live 30 128 --cabinet audio/minha_ir.wav\n"
              << "  " << program << " audio/guitar.wav audio/lead.wav --stomp gate --stomp green-screamer --amp brit-800 --rack hall\n"
              << "\n"
              << "nota: --gain e --drive multiplicam antes da mesma curva, entao\n"
              << "so o PRODUTO deles importa. gain 2 drive 4 soa igual a gain 4 drive 2.\n";
}

// Lista o catálogo da GearLibrary, por categoria, com os ids que as
// opções --stomp/--amp/--cab/--rack aceitam.
int runListGear(const std::string& irsDirectory)
{
    GearLibrary library;
    const std::size_t cabinets = library.scanImpulseResponses(irsDirectory);
    library.scanNamModels("models");

    for (GearCategory category : {GearCategory::Stomp, GearCategory::Amp,
                                  GearCategory::Cabinet, GearCategory::Rack})
    {
        std::cout << gearCategoryName(category) << ":\n";

        for (const GearModel* model : library.modelsIn(category))
        {
            std::string name = model->name;
            if (!model->microphone.empty())
                name += " / " + model->microphone;

            std::printf("  %-32s %-28s %s\n", model->id.c_str(), name.c_str(), model->character.c_str());
        }

        if (category == GearCategory::Cabinet && cabinets == 0)
            std::cout << "  (nenhum - coloque IRs em " << irsDirectory << "/<gabinete>/<microfone>.wav)\n";

        std::cout << "\n";
    }

    std::cout << "ids podem ser abreviados sem o prefixo: --amp brit-800\n";
    return 0;
}

// Toca ao vivo: entrada da placa de som -> efeitos -> saida.
//
// CUIDADO COM MICROFONIA: se a entrada for o microfone embutido e a saida for
// o alto-falante embutido, o som volta para a entrada e realimenta. Com ganho
// e distorcao no caminho, isso vira um apito alto muito rapido. Use fones.
int runLive(double seconds, int blockSize, bool toggleDrive, const CliOptions& options)
{
    LiveEngine engine;
    std::cout << buildChainFromOptions(options, engine.chain()) << "\n";

    std::cout << "AVISO: se a entrada e a saida forem os dispositivos embutidos,\n"
              << "       o som realimenta e vira microfonia. Use fones de ouvido.\n\n";

    if (!engine.start(AudioDevice::Mode::Duplex, 48000.0, blockSize))
    {
        std::cerr << "erro: " << engine.lastError() << "\n";
        return 1;
    }

    std::cout << "saida:  " << engine.deviceName() << "\n"
              << "entrada: " << engine.captureDeviceName() << "\n"
              << "  " << engine.sampleRate() << " Hz, "
              << engine.channelCount() << " canal(is) de saida, "
              << "bloco pedido de " << blockSize << " amostras\n\n";

    std::cout << "cadeia: ";
    for (std::size_t i = 0; i < engine.chain().size(); ++i)
    {
        if (i > 0)
            std::cout << " -> ";
        std::cout << engine.chain().moduleAt(i).name();
    }
    std::cout << "\n\n";

    std::cout << "tocando por " << seconds << " segundos...\n";

    // Por padrao, o bypass do drive e ligado e desligado durante a execucao,
    // para demonstrar que da para mudar a cadeia com o audio rodando (o
    // comando atravessa a fila sem bloquear a thread de audio). Isso muda o
    // volume e o timbre a cada 2 segundos de forma bem perceptivel, o que
    // atrapalha quem quer só ouvir a propria cadeia tocando — por isso
    // toggleDrive existe, para desligar essa parte da demonstracao.
    //
    // O ESTAGIO DE DRIVE E ACHADO PELO NOME, NAO POR UM INDICE FIXO
    // Com a cadeia agora configuravel (--no-gate, --no-compressor etc
    // tiram modulos da frente), um indice fixo como "1" apontaria pra
    // coisas diferentes dependendo das flags — ou pra fora da cadeia, se
    // ela ficar curta demais. SoftClipper, AsymmetricClipper e Preamp sao
    // os tres nomes possiveis pro mesmo papel (ver buildChain() em
    // PedalboardChain.cpp).
    std::size_t driveIndex = engine.chain().size();

    for (std::size_t i = 0; i < engine.chain().size(); ++i)
    {
        const std::string name = engine.chain().moduleAt(i).name();

        if (name == "SoftClipper" || name == "AsymmetricClipper" || name == "Preamp")
        {
            driveIndex = i;
            break;
        }
    }

    if (toggleDrive && driveIndex == engine.chain().size())
    {
        std::cout << "(sem estagio de drive na cadeia — alternancia de demonstracao desligada)\n\n";
        toggleDrive = false;
    }

    const auto inicio = std::chrono::steady_clock::now();
    bool driveDesligado = false;

    while (std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count() < seconds)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(2000));

        if (toggleDrive)
        {
            if (engine.setBypassed(driveIndex, !driveDesligado))
            {
                driveDesligado = !driveDesligado;
                std::cout << "  drive " << (driveDesligado ? "em bypass" : "ligado") << "  ";
            }
            else
                std::cout << "  fila cheia, bypass recusado  ";
        }
        else
        {
            std::cout << "  ";
        }

        std::cout << "(" << engine.processedBlocks() << " blocos processados)\n"
                  << "  callback: " << engine.lastCallbackMicros() << " us"
                  << "  (pico " << engine.maxCallbackMicros() << " us)"
                  << "  acima do orcamento: " << engine.overBudgetBlocks() << "\n"
                  << "  pico de entrada: " << engine.inputPeak()
                  << "  pico de saida: " << engine.outputPeak()
                  << "  reroteamentos: " << engine.rerouteCount()
                  << "  interrupcoes: " << engine.interruptionCount() << "\n";

        // Pico de entrada zerado com o dispositivo ainda rodando e sem
        // reroteamento registrado e o sintoma de "parou de pegar audio sem
        // erro nenhum": o driver aceita os blocos, mas o que chega e
        // silencio. Vale registrar em qual momento isso comecou.
        if (engine.inputPeak() == 0.0f)
        {
            std::cout << "  (sem sinal de entrada neste instante)\n";
        }
    }

    // Lidos ANTES do stop(): parar o dispositivo zera o device por dentro, e
    // depois disso os números não teriam mais sentido.
    const std::uint64_t picoFinal = engine.maxCallbackMicros();
    const std::size_t acimaDoOrcamento = engine.overBudgetBlocks();

    engine.stop();

    std::cout << "\nparado. " << engine.processedBlocks() << " blocos no total.\n"
              << "pico do callback: " << picoFinal << " us"
              << "  (" << acimaDoOrcamento << " blocos acima do orcamento)\n";
    return 0;
}

// Afinador: escuta a entrada, sem alterar o som, e mostra a nota mais
// proxima. Usa a mesma cadeia Duplex do --live, com um unico modulo
// passthrough.
int runTuner(double seconds)
{
    LiveEngine engine;
    engine.chain().add(std::make_unique<Tuner>());

    std::cout << "afinador: toque uma corda e segure\n"
              << "(o som passa direto pros fones, sem efeito nenhum)\n\n";

    if (!engine.start(AudioDevice::Mode::Duplex, 48000.0, 128))
    {
        std::cerr << "erro: " << engine.lastError() << "\n";
        return 1;
    }

    std::cout << "entrada: " << engine.captureDeviceName() << "\n\n";

    // moduleAt() devolve a base AudioModule&; sabemos que e um Tuner porque
    // foi o unico modulo adicionado acima. static_cast e seguro aqui, mas
    // seria um bug se a cadeia mudasse sem atualizar este cast junto.
    const auto& tuner = static_cast<const Tuner&>(engine.chain().moduleAt(0));

    const auto inicio = std::chrono::steady_clock::now();

    while (std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count() < seconds)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        if (tuner.isValid())
        {
            const float cents = tuner.centsOff();
            const char indicador = cents > 5.0f ? '>' : (cents < -5.0f ? '<' : '=');

            std::cout << "\r  " << std::setw(4) << std::left << tuner.noteName()
                       << std::right << std::fixed << std::setprecision(1)
                       << std::setw(8) << tuner.frequencyHz() << " Hz   "
                       << indicador << "  " << std::showpos << cents << std::noshowpos
                       << " cents     " << std::flush;
        }
        else
        {
            std::cout << "\r  ...escutando...                              " << std::flush;
        }
    }

    engine.stop();
    std::cout << "\n\nparado.\n";
    return 0;
}

// Abre a pedaleira interativa.
int runInteractive(bool withHardware, const CliOptions& options)
{
    LiveEngine engine;
    std::cout << buildChainFromOptions(options, engine.chain()) << "\n";

    if (withHardware)
    {
        std::cout << "AVISO: se a entrada e a saida forem os dispositivos embutidos,\n"
                  << "       o som realimenta e vira microfonia. Use fones.\n\n"
                  << "abrindo em 2 segundos...\n";
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }

    PedalboardUI ui(engine);

    return ui.run(withHardware ? AudioDevice::Mode::Duplex : AudioDevice::Mode::Null,
                  48000.0, 128);
}

// Abre o dispositivo com o backend nulo, sem hardware.
//
// Serve para confirmar que a camada de plataforma funciona mesmo em maquina
// sem placa de som, sem permissao de microfone ou rodando em servidor.
int runDeviceCheck()
{
    LiveEngine engine;
    buildDefaultChain(engine.chain());

    if (!engine.start(AudioDevice::Mode::Null, 48000.0, 128))
    {
        std::cerr << "erro: " << engine.lastError() << "\n";
        return 1;
    }

    std::cout << "backend nulo aberto (sem hardware)\n"
              << "  " << engine.sampleRate() << " Hz, "
              << engine.channelCount() << " canal(is)\n\n";

    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    const std::size_t blocos = engine.processedBlocks();
    engine.stop();

    std::cout << blocos << " blocos processados em 0.5 s\n";

    if (blocos == 0)
    {
        std::cerr << "erro: o dispositivo abriu mas nao chamou o callback\n";
        return 1;
    }

    std::cout << "a camada de plataforma esta funcionando.\n";
    return 0;
}

namespace
{
struct StageLevel
{
    double sum = 0.0;
    double energy = 0.0;
    double peak = 0.0;
    std::uint64_t finite = 0;
    std::uint64_t aboveFullScale = 0;
    std::uint64_t nonFinite = 0;
};

class ChainInspection : public ModuleChain::Observer
{
public:
    explicit ChainInspection(std::size_t modules) : stages(modules + 2) {}

    void observe(std::size_t position, std::span<const float> samples) override
    {
        StageLevel& stage = stages[position];
        for (double sample : samples)
        {
            if (!std::isfinite(sample))
            {
                ++stage.nonFinite;
                continue;
            }
            const double magnitude = std::abs(sample);
            stage.sum += sample;
            stage.energy += sample * sample;
            stage.peak = std::max(stage.peak, magnitude);
            stage.aboveFullScale += magnitude > 1.0;
            ++stage.finite;
        }
    }

    std::vector<StageLevel> stages;
};

int inspectAudio(int argc, char** argv)
{
    if (argc < 4) throw std::runtime_error("uso: --inspect-audio entrada.wav pasta-nova [flags da cadeia]");
    const CliOptions settings = parseSettings(argc, argv, 4);
    const WavFile input = wav::read(argv[2]);
    ModuleChain chain;
    std::cout << buildChainFromOptions(settings, chain) << '\n';
    const std::filesystem::path directory = argv[3];
    if (!std::filesystem::create_directories(directory))
        throw std::runtime_error("use uma pasta de destino nova para inspecao");

    ChainInspection inspection(chain.size());
    const WavFile output = offline::processFile(input, chain, 128, &inspection);
    const auto reportPath = directory / "estagios.csv";
    std::ofstream report(reportPath);
    report << "posicao,estagio,bypass,amostras,pico_linear,rms_dbfs,media_dc,acima_de_0_dbfs,nao_finitas\n"
           << std::setprecision(9);
    for (std::size_t i = 0; i < inspection.stages.size(); ++i)
    {
        const bool module = i > 0 && i <= chain.size();
        const char* name = module ? chain.moduleAt(i - 1).name() : (i == 0 ? "Entrada" : "Saida");
        const StageLevel& stage = inspection.stages[i];
        const double count = static_cast<double>(std::max<std::uint64_t>(stage.finite, 1));
        const double rms = std::sqrt(stage.energy / count);
        report << i << ',' << name << ',' << (module && chain.isBypassed(i - 1)) << ','
               << stage.finite + stage.nonFinite << ',' << stage.peak << ','
               << (rms > 0.0 ? 20.0 * std::log10(rms) : -std::numeric_limits<double>::infinity())
               << ',' << stage.sum / count << ','
               << stage.aboveFullScale << ',' << stage.nonFinite << '\n';
    }
    report.close();
    if (!report) throw std::runtime_error("falha ao gravar o CSV de inspecao");
    std::cout << "inspecao gravada em " << reportPath.string() << '\n';
    if (inspection.stages.back().nonFinite != 0)
        throw std::runtime_error("a saida tem amostras invalidas; consulte o CSV");

    const auto outputPath = directory / "saida.wav";
    wav::write(outputPath.string(), output);
    std::cout << "audio gravado em " << outputPath.string() << '\n';
    return 0;
}
}

int main(int argc, char** argv)
{
    std::cout << "IbiFX starting...\n\n";

    try
    {
        if (argc == 1)
        {
            runTerminalDemo();
            std::cout << "\n\n";
            printUsage(argv[0]);
            return 0;
        }

        if (argc >= 2 && std::string(argv[1]) == "--ui")
        {
            std::vector<std::string> chainArgs;
            for (int i = 2; i < argc; ++i)
                chainArgs.push_back(argv[i]);

            return runInteractive(true, parseSettings(chainArgs));
        }

        if (argc >= 2 && std::string(argv[1]) == "--ui-demo")
        {
            std::vector<std::string> chainArgs;
            for (int i = 2; i < argc; ++i)
                chainArgs.push_back(argv[i]);

            return runInteractive(false, parseSettings(chainArgs));
        }

        if (argc >= 2 && std::string(argv[1]) == "--live")
        {
            // --no-toggle pode vir em qualquer posicao depois de --live.
            // Os primeiros argumentos sem "--" na frente (ate 2) sao
            // segundos e bloco; a partir do primeiro "--", o resto segue
            // pro mesmo parser do processamento de arquivo (--cabinet,
            // --tonestack, --gain...) — por isso precisam vir DEPOIS dos
            // posicionais, nunca misturados.
            std::vector<std::string> posicionais;
            std::vector<std::string> chainArgs;
            bool toggleDrive = true;
            bool lendoPosicionais = true;

            for (int i = 2; i < argc; ++i)
            {
                const std::string arg = argv[i];

                if (arg == "--no-toggle")
                {
                    toggleDrive = false;
                    continue;
                }

                if (lendoPosicionais && arg.rfind("--", 0) != 0 && posicionais.size() < 2)
                {
                    posicionais.push_back(arg);
                    continue;
                }

                lendoPosicionais = false;
                chainArgs.push_back(arg);
            }

            const double seconds = (!posicionais.empty()) ? std::stod(posicionais[0]) : 10.0;
            const int blockSize = (posicionais.size() >= 2) ? std::stoi(posicionais[1]) : 128;

            return runLive(seconds, blockSize, toggleDrive, parseSettings(chainArgs));
        }

        if (argc >= 2 && std::string(argv[1]) == "--tuner")
        {
            const double seconds = (argc >= 3) ? std::stod(argv[2]) : 60.0;
            return runTuner(seconds);
        }

        if (argc >= 3 && argc <= 5 && std::string(argv[1]) == "--nam-info")
        {
            const double rate = argc >= 4 ? std::stod(argv[3]) : 48000.0;
            const int block = argc >= 5 ? std::stoi(argv[4]) : 128;
            for (const std::string& line : namdiag::describe(namdiag::analyzeFile(argv[2], rate, block)))
                std::cout << line << "\n";
            return 0;
        }

        if (argc >= 2 && std::string(argv[1]) == "--list-gear")
        {
            const std::string irsDirectory = (argc >= 3) ? argv[2] : "irs";
            return runListGear(irsDirectory);
        }

        if (argc == 2 && std::string(argv[1]) == "--devices")
        {
            return runDeviceCheck();
        }

        if (argc == 3 && std::string(argv[1]) == "--generate")
        {
            const WavFile signal = offline::generateTestSignal();
            wav::write(argv[2], signal);

            std::cout << "sinal de teste gravado em " << argv[2] << "\n"
                      << "  " << signal.durationSeconds() << " s, "
                      << signal.sampleRate << " Hz, "
                      << signal.channelCount() << " canal\n";
            return 0;
        }

        if (argc >= 2 && std::string(argv[1]) == "--inspect-audio")
        {
            return inspectAudio(argc, argv);
        }

        if (argc >= 3)
        {
            const CliOptions settings = parseSettings(argc, argv, 3);

            const WavFile input = wav::read(argv[1]);

            std::cout << "lido " << argv[1] << "\n"
                      << "  " << input.durationSeconds() << " s, "
                      << input.sampleRate << " Hz, "
                      << input.channelCount() << " canal(is), "
                      << input.frameCount() << " frames\n\n";

            ModuleChain chain;

            // Preset, rig ou flags — ver a precedência em ChainArgs.h.
            Preset source;
            std::cout << buildChainFromOptions(settings, chain, &source) << "\n\n";

            std::cout << "cadeia: ";
            for (std::size_t i = 0; i < chain.size(); ++i)
            {
                if (i > 0)
                    std::cout << " -> ";
                std::cout << chain.moduleAt(i).name();
            }
            std::cout << "\n\n";

            printChainSettings(chain);

            // --save-preset grava a cadeia JÁ MONTADA acima — vinda das
            // flags ou de outro preset carregado — com os valores efetivos
            // que cada parâmetro guardou, não os que foram pedidos na
            // linha de comando.
            if (!settings.savePresetPath.empty())
            {
                const std::string presetName = std::filesystem::path(argv[2]).stem().string();
                auto captured = preset::capture(presetName, chain);
                captured.scenes = std::move(source.scenes);
                captured.chainItems = std::move(source.chainItems);
                captured.rig = std::move(source.rig);
                preset::save(captured, settings.savePresetPath);

                std::cout << "preset salvo em " << settings.savePresetPath << "\n\n";
            }

            const WavFile output = offline::processFile(input, chain);
            wav::write(argv[2], output);

            std::cout << "gravado " << argv[2] << "\n";
            return 0;
        }

        printUsage(argv[0]);
        return 1;
    }
    catch (const std::exception& error)
    {
        // Erro de arquivo é do domínio de controle: aqui exceção é o
        // mecanismo certo, e a mensagem precisa dizer o que houve.
        std::cerr << "erro: " << error.what() << "\n";
        return 1;
    }
}
