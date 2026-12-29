// Testes do Preset, Serialization e PresetManager.
//
// Cobrem as três voltas possíveis: cadeia -> Preset -> cadeia (capture/
// apply), Preset -> texto -> Preset (serialize/deserialize) e Preset ->
// arquivo -> Preset (save/load). PresetManager grava de verdade num
// diretório temporário, pelo mesmo motivo do test_wav_file.cpp: exercitar a
// ida ao disco, não só a montagem do texto em memória.
//
// A infra de verificação vive em test_helpers.h.

#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "Cabinet.h"
#include "Delay.h"
#include "GainProcessor.h"
#include "ModuleChain.h"
#include "PedalGroups.h"
#include "Preset.h"
#include "PresetManager.h"
#include "Serialization.h"
#include "SoftClipper.h"
#include "WavFile.h"
#include "test_helpers.h"

namespace
{
std::filesystem::path tempPath(const std::string& name)
{
    return std::filesystem::temp_directory_path() / ("ibifx_test_preset_" + name);
}

void removeIfExists(const std::filesystem::path& path)
{
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

// Uma cadeia pequena, com um módulo em bypass, para exercitar os três
// campos que um preset precisa guardar: tipo, bypass e parâmetros.
void buildSampleChain(ModuleChain& chain)
{
    auto gain = std::make_unique<GainProcessor>();
    gain->setGain(3.5f);
    chain.add(std::move(gain));

    auto drive = std::make_unique<SoftClipper>();
    drive->setDrive(12.0f);
    chain.add(std::move(drive));
    chain.setBypassed(1, true);

    auto delay = std::make_unique<Delay>();
    delay->setTime(0.4f);
    delay->setFeedback(0.6f);
    delay->setMix(0.25f);
    chain.add(std::move(delay));
}
}

// ---------------------------------------------------------------------

// capture() lê tipo, bypass e parâmetros de cada posição, na ordem certa.
void testCaptureReadsChainState()
{
    std::cout << "capture le tipo, bypass e parametros\n";

    ModuleChain chain;
    buildSampleChain(chain);

    const Preset p = preset::capture("Teste", chain);

    check(p.name == "Teste", "nome preservado");
    check(p.modules.size() == 3, "3 modulos capturados");

    check(p.modules[0].type == "Gain", "modulo 0 e Gain");
    check(!p.modules[0].bypassed, "modulo 0 nao esta em bypass");
    check(p.modules[0].parameters.size() == 1, "Gain tem 1 parametro");
    checkClose(p.modules[0].parameters[0].second, 3.5f, "gain capturado e 3.5");

    check(p.modules[1].type == "SoftClipper", "modulo 1 e SoftClipper");
    check(p.modules[1].bypassed, "modulo 1 esta em bypass");

    check(p.modules[2].type == "Delay", "modulo 2 e Delay");
    check(p.modules[2].parameters.size() == 4, "Delay tem 4 parametros, com a voz");
}

// apply() reconstrói a cadeia inteira a partir do preset — tipo, ordem,
// bypass e parâmetros, inclusive depois de a cadeia já ter outra coisa
// dentro (clear() entra antes de reconstruir).
void testApplyRebuildsChain()
{
    std::cout << "apply reconstroi a cadeia\n";

    ModuleChain original;
    buildSampleChain(original);
    const Preset p = preset::capture("Teste", original);

    ModuleChain rebuilt;
    rebuilt.add(std::make_unique<GainProcessor>());
    preset::apply(p, rebuilt);

    check(rebuilt.size() == 3, "cadeia reconstruida tem 3 modulos");
    check(std::string(rebuilt.moduleAt(0).name()) == "Gain", "posicao 0 e Gain");
    check(std::string(rebuilt.moduleAt(1).name()) == "SoftClipper", "posicao 1 e SoftClipper");
    check(std::string(rebuilt.moduleAt(2).name()) == "Delay", "posicao 2 e Delay");

    check(rebuilt.isBypassed(1), "SoftClipper volta em bypass");
    check(!rebuilt.isBypassed(0), "Gain nao volta em bypass");

    checkClose(rebuilt.moduleAt(0).findParameter("gain")->value(), 3.5f, "gain restaurado");
    checkClose(rebuilt.moduleAt(2).findParameter("time")->value(), 0.4f, "delay time restaurado");
    checkClose(rebuilt.moduleAt(2).findParameter("feedback")->value(), 0.6f, "delay feedback restaurado");
}

// O caminho da IR do Cabinet não é um Parameter, e precisa sobreviver à
// mesma volta cadeia -> preset -> cadeia.
void testCabinetIrPathRoundTrips()
{
    std::cout << "ir do cabinet sobrevive ao round trip\n";

    const std::filesystem::path irPath = tempPath("ir.wav");

    WavFile ir;
    ir.sampleRate = 44100.0;
    ir.channels = {{1.0f, 0.5f}};
    wav::write(irPath.string(), ir);

    ModuleChain original;
    auto cabinet = std::make_unique<Cabinet>();
    cabinet->loadImpulseResponseFile(irPath.string());
    cabinet->setMix(0.7f);
    original.add(std::move(cabinet));

    const Preset p = preset::capture("Com cabinet", original);
    check(p.modules[0].irPath == irPath.string(), "irPath capturado");

    ModuleChain rebuilt;
    preset::apply(p, rebuilt);

    const auto& cabinetRebuilt = static_cast<const Cabinet&>(rebuilt.moduleAt(0));
    check(cabinetRebuilt.irPath() == irPath.string(), "irPath restaurado");
    checkClose(cabinetRebuilt.mix(), 0.7f, "mix do cabinet restaurado");

    removeIfExists(irPath);
}

// apply() lança para um tipo que não existe, em vez de montar uma cadeia
// incompleta em silêncio.
void testApplyThrowsOnUnknownType()
{
    std::cout << "apply lanca em tipo desconhecido\n";

    Preset p;
    p.name = "Invalido";
    Preset::ModuleState state;
    state.type = "ModuloQueNaoExiste";
    p.modules.push_back(state);

    ModuleChain chain;
    bool lancou = false;

    try
    {
        preset::apply(p, chain);
    }
    catch (const std::runtime_error&)
    {
        lancou = true;
    }

    check(lancou, "tipo desconhecido lanca runtime_error");
}

// serialize()/deserialize() não perdem nada: nome, ordem, tipos, bypass,
// parâmetros e a IR do cabinet.
void testSerializeRoundTrip()
{
    std::cout << "serialize/deserialize preservam o preset\n";

    ModuleChain chain;
    buildSampleChain(chain);
    const Preset original = preset::capture("Lead Classico", chain);

    const std::string text = preset::serialize(original);
    const Preset restored = preset::deserialize(text);

    check(restored.name == "Lead Classico", "nome preservado no texto");
    check(restored.modules.size() == original.modules.size(), "mesma quantidade de modulos");
    check(restored.modules[1].type == "SoftClipper", "tipo preservado");
    check(restored.modules[1].bypassed, "bypass preservado");

    checkClose(restored.modules[2].parameters[0].second,
               original.modules[2].parameters[0].second,
               "parametro do delay preservado");
}

// O rótulo de rig (linhas "rig ...") vai e volta pelo texto, e um preset
// sem ele — todos os salvos antes de ele existir — continua carregando.
void testRigRoundTrips()
{
    std::cout << "o rig do preset vai e volta pelo texto\n";

    ModuleChain chain;
    buildSampleChain(chain);
    Preset original = preset::capture("Interstate", chain);
    original.rig.stomps = {"stomp.orange-squeeze", "stomp.yellow-drive"};
    original.rig.amp = "amp.brit-plexi";
    original.rig.cabinet = "cab.importados.jcm900-1-sm57";
    original.rig.rack = {"rack.room"};

    const Preset restored = preset::deserialize(preset::serialize(original));

    check(restored.rig.stomps == original.rig.stomps, "stomps na ordem");
    check(restored.rig.amp == original.rig.amp, "amp preservado");
    check(restored.rig.cabinet == original.rig.cabinet, "cabinet preservado");
    check(restored.rig.rack == original.rig.rack, "rack preservado");
    check(restored.modules.size() == original.modules.size(), "modulos continuam todos la");

    const Preset withoutRig = preset::deserialize("preset Antigo\nmodule Gain 0\nparam gain 1\n");
    check(withoutRig.rig.empty(), "preset sem linha rig carrega com rig vazio");

    bool lancouPosicaoDesconhecida = false;
    try
    {
        preset::deserialize("preset X\nrig pedal stomp.gate\n");
    }
    catch (const std::runtime_error&)
    {
        lancouPosicaoDesconhecida = true;
    }
    check(lancouPosicaoDesconhecida, "posicao de rig desconhecida lanca");
}

// O agrupamento visual (linhas "item ...") vai e volta pelo texto, com
// "-" para módulo cru. Ele não muda os módulos, e um preset sem itens
// continua carregando com a lista vazia.
void testChainItemsRoundTrip()
{
    std::cout << "os itens da cadeia vao e voltam pelo texto\n";

    ModuleChain chain;
    buildSampleChain(chain);
    Preset original = preset::capture("Livre", chain);
    original.chainItems = {{"stomp.yellow-drive", 2}, {"", 1}};

    const std::string text = preset::serialize(original);
    check(text.find("item - 1\n") != std::string::npos, "modulo cru vira '-'");

    const Preset restored = preset::deserialize(text);
    check(restored.chainItems.size() == 2, "dois itens");
    check(restored.chainItems[0].gearId == "stomp.yellow-drive", "gearId preservado");
    check(restored.chainItems[0].moduleCount == 2, "quantidade preservada");
    check(restored.chainItems[1].gearId.empty(), "'-' volta como modulo cru");
    check(restored.modules.size() == original.modules.size(), "modulos intactos");

    const Preset withoutItems = preset::deserialize("preset Antigo\nmodule Gain 0\nparam gain 1\n");
    check(withoutItems.chainItems.empty(), "preset sem 'item' carrega sem itens");

    bool lancouSemQuantidade = false;
    try
    {
        preset::deserialize("preset X\nitem amp.brit-800\n");
    }
    catch (const std::runtime_error&)
    {
        lancouSemQuantidade = true;
    }
    check(lancouSemQuantidade, "'item' sem quantidade lanca");

    bool lancouZero = false;
    try
    {
        preset::deserialize("preset X\nitem amp.brit-800 0\n");
    }
    catch (const std::runtime_error&)
    {
        lancouZero = true;
    }
    check(lancouZero, "'item' com quantidade zero lanca");
}

// A regra do clique no grupo: misturado liga todos; só desliga quando todos
// já estão ligados.
void testPedalGroupRule()
{
    std::cout << "o clique no grupo liga todos se algum estiver desligado\n";

    check(pedal_groups::shouldTurnOn({false, false}), "todos desligados: liga");
    check(pedal_groups::shouldTurnOn({true, false, true}), "misturado: liga todos");
    check(!pedal_groups::shouldTurnOn({true, true}), "todos ligados: desliga");

    unsigned mask = 0;
    check(pedal_groups::fromLetters("AC", mask) && mask == 0b101u, "'AC' vira os bits de A e C");
    check(pedal_groups::toLetters(0b110u) == "BC", "bits de B e C viram 'BC'");
    check(pedal_groups::toLetters(0u).empty(), "sem grupo vira texto vazio");
    check(!pedal_groups::fromLetters("AZ", mask) && mask == 0b101u, "letra invalida falha sem mexer na mascara");
}

// Os grupos de cada item e as teclas de cada grupo vão e voltam pelo texto,
// e um preset de antes dos grupos continua carregando sem nenhum.
void testGroupsRoundTrip()
{
    std::cout << "os grupos e as teclas vao e voltam pelo texto\n";

    ModuleChain chain;
    buildSampleChain(chain);
    Preset original = preset::capture("Solo", chain);
    original.chainItems = {{.gearId = "stomp.yellow-drive", .moduleCount = 2,
                            .groups = pedal_groups::bit(0) | pedal_groups::bit(2)},
                           {.gearId = "", .moduleCount = 1}};
    original.groupKeys = {"1", "", "F3"};

    const std::string text = preset::serialize(original);
    check(text.find("item stomp.yellow-drive 2 AC\n") != std::string::npos, "grupos viram letras no item");
    check(text.find("item - 1\n") != std::string::npos, "item sem grupo fica como antes");
    check(text.find("groupkey A 1\n") != std::string::npos, "tecla do grupo A gravada");
    check(text.find("groupkey B") == std::string::npos, "grupo sem tecla nao grava linha");

    const Preset restored = preset::deserialize(text);
    check(restored.chainItems[0].groups == original.chainItems[0].groups, "grupos do item preservados");
    check(restored.chainItems[1].groups == 0, "item sem grupo continua sem");
    check(restored.groupKeys == original.groupKeys, "teclas preservadas");

    const Preset old = preset::deserialize("preset Antigo\nitem amp.brit-800 1\nmodule Gain 0\n");
    check(old.chainItems[0].groups == 0, "preset antigo carrega sem grupos");

    bool lancouGrupoInvalido = false;
    try
    {
        preset::deserialize("preset X\nitem amp.brit-800 1 AZ\n");
    }
    catch (const std::runtime_error&)
    {
        lancouGrupoInvalido = true;
    }
    check(lancouGrupoInvalido, "grupo desconhecido no item lanca");

    bool lancouTeclaSemGrupo = false;
    try
    {
        preset::deserialize("preset X\ngroupkey D 1\n");
    }
    catch (const std::runtime_error&)
    {
        lancouTeclaSemGrupo = true;
    }
    check(lancouTeclaSemGrupo, "'groupkey' de grupo inexistente lanca");
}

// Uma linha fora do formato (module/param/ir malformados, ou palavra-chave
// desconhecida) lança, em vez de ser ignorada.
void testDeserializeThrowsOnMalformedText()
{
    std::cout << "deserialize lanca em texto malformado\n";

    bool lancouLinhaDesconhecida = false;
    try
    {
        preset::deserialize("preset X\nisto nao e uma linha valida\n");
    }
    catch (const std::runtime_error&)
    {
        lancouLinhaDesconhecida = true;
    }
    check(lancouLinhaDesconhecida, "linha desconhecida lanca");

    bool lancouParamSemModulo = false;
    try
    {
        preset::deserialize("preset X\nparam gain 1.0\n");
    }
    catch (const std::runtime_error&)
    {
        lancouParamSemModulo = true;
    }
    check(lancouParamSemModulo, "'param' antes de 'module' lanca");

    bool lancouModuleSemBypass = false;
    try
    {
        preset::deserialize("preset X\nmodule Gain\n");
    }
    catch (const std::runtime_error&)
    {
        lancouModuleSemBypass = true;
    }
    check(lancouModuleSemBypass, "'module' sem bypass lanca");
}

// save()/load() fecham o ciclo completo: cadeia -> preset -> arquivo ->
// preset -> cadeia.
void testPresetManagerRoundTripsThroughDisk()
{
    std::cout << "save/load fecham o ciclo pelo disco\n";

    const std::filesystem::path path = tempPath("preset.ibifx");

    ModuleChain chain;
    buildSampleChain(chain);
    Preset original = preset::capture("Disco", chain);
    for (std::size_t i = 0; i < original.scenes.size(); ++i)
    {
        original.scenes[i] = scene::capture(chain);
        original.scenes[i]->midiProgram = static_cast<int>(i);
    }
    preset::save(original, path.string());
    original.scenes[2]->midiProgram = 1;
    bool rejected = false;
    try { preset::save(original, path.string()); }
    catch (const std::runtime_error&) { rejected = true; }
    check(rejected, "erro de validacao antes de sobrescrever o arquivo");
    const Preset loaded = preset::load(path.string());

    check(loaded.scenes[2] && loaded.scenes[2]->midiProgram == 2 && loaded.scenes[3],
          "as cenas salvas continuam intactas apos tentativa invalida");
    check(loaded.name == "Disco", "nome sobreviveu ao disco");
    check(loaded.modules.size() == 3, "3 modulos sobreviveram ao disco");

    ModuleChain rebuilt;
    preset::apply(loaded, rebuilt);

    check(rebuilt.size() == 3, "cadeia reconstruida do arquivo tem 3 modulos");
    check(rebuilt.isBypassed(1), "bypass sobreviveu ao disco");
    checkClose(rebuilt.moduleAt(1).findParameter("drive")->value(), 12.0f, "drive sobreviveu ao disco");

    removeIfExists(path);
}

// Arquivo inexistente lança com mensagem clara, igual a wav::read.
void testLoadMissingFileThrows()
{
    std::cout << "load de arquivo inexistente\n";

    bool lancou = false;
    try
    {
        preset::load("/definitivamente/nao/existe/preset.ibifx");
    }
    catch (const std::runtime_error&)
    {
        lancou = true;
    }

    check(lancou, "load de arquivo inexistente lanca");
}

// A linha "format" separa arquivos atuais dos antigos. Só os antigos passam
// pelas migrações deduzidas da estrutura, e um formato futuro é recusado.
void testFormatVersions()
{
    std::cout << "versao do formato\n";

    Preset original;
    original.name = "Atual";
    original.modules.push_back({"Gain", false, {{"gain", 2.0f}}, {}});
    const std::string text = preset::serialize(original);
    check(text.find("format 5\n") == text.find('\n') + 1, "format 5 logo depois do nome");
    check(preset::deserialize(text).sourceFormat == 5, "arquivo atual lido como formato 5");
    check(preset::deserialize("preset Antigo\nmodule Gain 0\nparam gain 2\n").sourceFormat == 1,
          "sem a linha, formato 1");

    // Um Gain sozinho no item do Clean Boost era a receita antiga: o formato
    // 1 converte, o formato 2 confia no que foi gravado.
    const std::string boost = "item stomp.clean-boost 1\nmodule Gain 0\nparam gain 2\n";
    check(preset::deserialize("preset A\n" + boost).modules[0].type == "CleanBoost", "formato 1 migra o boost antigo");
    check(preset::deserialize("preset A\nformat 2\n" + boost).modules[0].type == "Gain", "formato 2 nao migra");

    for (const std::string bad : {"format 6\n", "format 0\n", "format x\n", "format 2\nformat 2\n", "format 2 extra\n"})
    {
        std::string message;
        try { preset::deserialize("preset A\n" + bad); }
        catch (const std::runtime_error& error) { message = error.what(); }
        check(!message.empty(), "recusa '" + bad.substr(0, bad.size() - 1) + "'");
        if (bad == "format 6\n") check(message.find("atualize o IbiFX") != std::string::npos, "formato futuro pede atualizacao");
    }
}

// "loop N" na linha do amp: os N itens seguintes estão no loop dele.
void testLoopItemsRoundTrip()
{
    std::cout << "loop de efeitos no arquivo\n";

    const std::string text = "preset Loop\nformat 5\nitem amp.brit-800 7 loop 2\nitem rack.digital-delay 1\n"
                             "item stomp.clean-boost 1\nitem cab.factory.brit-4x12 1\n";
    const Preset loaded = preset::deserialize(text);
    check(loaded.chainItems.size() == 4 && loaded.chainItems[0].loopItems == 2
          && loaded.chainItems[1].loopItems == 0, "loop lido no item do amp");
    check(preset::serialize(loaded) == text, "loop sobrevive ao round trip");

    for (const std::string bad : {"format 2\nitem amp.brit-800 7 loop 3\nitem rack.hall 1\n",
                                  "format 2\nitem amp.brit-800 7 loop 2\nitem rack.hall 1 loop 1\nitem rack.room 1\n",
                                  "format 2\nitem amp.brit-800 7 loop 0\nitem rack.hall 1\n",
                                  "format 2\nitem amp.brit-800 7 laco 1\nitem rack.hall 1\n",
                                  "item amp.brit-800 7 loop 1\nitem rack.hall 1\n"})
    {
        bool rejected = false;
        try { preset::deserialize("preset A\n" + bad); }
        catch (const std::runtime_error&) { rejected = true; }
        check(rejected, "recusa loop malformado ou no formato 1");
    }
}

// Arquivos ao lado do preset, ou em pastas acima dele, viram caminhos
// relativos. A pasta inteira pode mudar de lugar sem perder IRs.
void testRelativePathsTravelWithThePreset()
{
    std::cout << "caminhos relativos acompanham o preset\n";

    namespace fs = std::filesystem;
    const fs::path root = tempPath("pasta");
    fs::remove_all(root);
    fs::create_directories(root / "presets" / "meus");
    fs::create_directories(root / "irs" / "Casa");
    WavFile ir;
    ir.sampleRate = 48000.0;
    ir.channels = {{1.0f, 0.25f}};
    wav::write((root / "irs" / "Casa" / "Sala.wav").string(), ir);

    Preset original;
    original.name = "Portatil";
    original.modules.push_back({"Cabinet", false, {{"mix", 1.0f}}, (root / "irs" / "Casa" / "Sala.wav").string()});
    original.modules.push_back({"Cabinet", false, {{"mix", 1.0f}}, "/nao/existe/Longe.wav"});
    const fs::path path = root / "presets" / "meus" / "portatil.ibifxpreset";
    preset::save(original, path.string());
    const Preset onDisk = preset::deserialize([&] {
        std::ifstream in(path);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }());
    check(onDisk.modules[0].irPath == "irs/Casa/Sala.wav", "IR acima do preset vira caminho relativo");
    check(onDisk.modules[1].irPath == "/nao/existe/Longe.wav", "caminho ausente fica como estava");

    const fs::path moved = tempPath("pasta-movida");
    fs::remove_all(moved);
    fs::rename(root, moved);
    const Preset loaded = preset::load((moved / "presets" / "meus" / "portatil.ibifxpreset").string());
    check(fs::equivalent(loaded.modules[0].irPath, moved / "irs" / "Casa" / "Sala.wav"),
          "a IR e encontrada depois de mover a pasta");

    ModuleChain chain;
    bool strict = false;
    try { preset::apply(loaded, chain); }
    catch (const std::runtime_error&) { strict = true; }
    check(strict, "sem lista de ausentes, arquivo ausente e erro");
    std::vector<std::string> missing;
    preset::apply(loaded, chain, &missing);
    check(missing == std::vector<std::string>{"/nao/existe/Longe.wav"}, "o ausente e listado");
    const auto& absent = static_cast<const Cabinet&>(chain.moduleAt(1));
    check(absent.impulseResponseMissing() && absent.irPath() == "/nao/existe/Longe.wav", "o gabinete guarda o caminho");
    check(!static_cast<const Cabinet&>(chain.moduleAt(0)).impulseResponseMissing(), "a IR presente carrega");
    std::vector<float> block(64, 0.5f);
    chain.prepare(48000, 64);
    auto copy = preset::cloneModule(chain.moduleAt(1));
    copy->prepare(48000, 64);
    copy->process(block);
    check(block.front() == 0.5f && block.back() == 0.5f, "gabinete ausente passa o sinal direto");
    check(static_cast<const Cabinet&>(*copy).impulseResponseMissing(), "a copia do canal direito continua ausente");
    fs::remove_all(moved);
}

// O fator de oversampling vai e volta pelo arquivo, chega ao módulo antes
// do prepare() e passa para a cópia do lado direito do estéreo.
void testOversamplingTravelsWithTheModule()
{
    std::cout << "oversampling por modulo no arquivo\n";

    Preset original;
    original.name = "Modos";
    original.modules.push_back({"SoftClipper", false, {{"drive", 4.0f}}, {}});
    original.modules.back().oversampling = 8;
    original.modules.push_back({"SoftClipper", false, {{"drive", 4.0f}}, {}});
    original.modules.push_back({"SoftClipper", false, {{"drive", 4.0f}}, {}});
    original.modules.back().oversampling = 1;

    const std::string text = preset::serialize(original);
    check(text.find("oversampling 8\n") != std::string::npos && text.find("oversampling 1\n") != std::string::npos
          && text.find("oversampling 4") == std::string::npos, "so os modos fora do padrao vao para o arquivo");

    const Preset loaded = preset::deserialize(text);
    check(loaded.modules[0].oversampling == 8 && loaded.modules[1].oversampling == 0
          && loaded.modules[2].oversampling == 1, "modos lidos de volta");

    ModuleChain chain;
    chain.prepare(48000.0, 64);
    preset::apply(loaded, chain);
    check(chain.moduleAt(0).oversampling() == 8 && chain.moduleAt(1).oversampling() == 4
          && chain.moduleAt(2).oversampling() == 1, "modos aplicados aos modulos");
    check(chain.moduleAt(0).latencySamples() == 31 && chain.moduleAt(2).latencySamples() == 0,
          "1x nao atrasa, 8x atrasa como 4x");
    check(chain.latencySamples() == 62, "cadeia soma 31 + 31 + 0");

    const Preset captured = preset::capture("Modos", chain);
    check(captured.modules[0].oversampling == 8 && captured.modules[1].oversampling == 0
          && captured.modules[2].oversampling == 1, "capture le os modos");
    check(preset::cloneModule(chain.moduleAt(0))->oversampling() == 8, "a copia estereo mantem o modo");

    const auto rejected = [](const std::string& body) {
        try { ModuleChain target; preset::apply(preset::deserialize("preset A\nformat 3\n" + body), target); }
        catch (const std::runtime_error&) { return true; }
        return false;
    };
    check(rejected("module SoftClipper 0\noversampling 3\n"), "recusa fator 3");
    check(rejected("module SoftClipper 0\noversampling 2 extra\n"), "recusa campo a mais");
    check(rejected("oversampling 2\nmodule SoftClipper 0\n"), "recusa oversampling antes do modulo");
    check(rejected("module Delay 0\noversampling 2\n"), "recusa oversampling em modulo sem curva");
}

int main()
{
    std::cout << "\n=== testes do Preset ===\n\n";

    testCaptureReadsChainState();
    testApplyRebuildsChain();
    testCabinetIrPathRoundTrips();
    testApplyThrowsOnUnknownType();
    testSerializeRoundTrip();
    testRigRoundTrips();
    testChainItemsRoundTrip();
    testPedalGroupRule();
    testGroupsRoundTrip();
    testDeserializeThrowsOnMalformedText();
    testPresetManagerRoundTripsThroughDisk();
    testLoadMissingFileThrows();
    testFormatVersions();
    testLoopItemsRoundTrip();
    testOversamplingTravelsWithTheModule();
    testRelativePathsTravelWithThePreset();

    return reportResults();
}
