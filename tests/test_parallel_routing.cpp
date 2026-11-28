// Testes dos caminhos paralelos do ModuleChain (Split / Branch / Merge).
//
// Cada caminho é só um GainProcessor, para a saída esperada ser conta de
// cabeça: entrada 0.1 por um caminho x2 e outro x3 tem que dar 0.5.
//
// A infra de verificação (check, checkClose, reportResults) vive em
// test_helpers.h, compartilhada com os outros testes.

#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "GainProcessor.h"
#include "Delay.h"
#include "ModuleChain.h"
#include "ParallelMarker.h"
#include "Preset.h"
#include "test_helpers.h"

namespace
{
std::unique_ptr<GainProcessor> gain(float value)
{
    auto module = std::make_unique<GainProcessor>();
    module->setGain(value);
    return module;
}

std::unique_ptr<ParallelMarker> marker(ParallelMarker::Kind kind)
{
    return std::make_unique<ParallelMarker>(kind);
}

// Passa um bloco constante de 0.1 pela cadeia e devolve a última amostra
// (depois de a suavização de volume dos marcadores assentar).
float run(ModuleChain& chain)
{
    chain.prepare(1000.0, 64);
    std::vector<float> buffer(64, 0.1f);
    chain.process(buffer);
    return buffer.back();
}

std::pair<float, float> runStereo(ModuleChain& chain)
{
    chain.prepare(1000.0, 64);
    std::vector<float> left(64, 0.1f), right;
    right.reserve(64);
    chain.processStereo(left, right);
    return {left.back(), right.back()};
}
}

// Dois caminhos somados: 0.1·2 + 0.1·3 = 0.5.
void testTwoLanesAreSummed()
{
    std::cout << "dois caminhos sao somados\n";

    ModuleChain chain;
    chain.add(marker(ParallelMarker::Kind::Split));
    chain.add(gain(2.0f));
    chain.add(marker(ParallelMarker::Kind::Branch));
    chain.add(gain(3.0f));
    chain.add(marker(ParallelMarker::Kind::Merge));

    checkClose(run(chain), 0.5f, "0.1*2 + 0.1*3 = 0.5");
}

// Cada caminho recebe o sinal ORIGINAL, não a saída do anterior: com três
// caminhos x2, a soma é 0.6, e não 0.1·2·2·2.
void testEveryLaneStartsFromTheSplitInput()
{
    std::cout << "cada caminho comeca do sinal do Split\n";

    ModuleChain chain;
    chain.add(marker(ParallelMarker::Kind::Split));
    chain.add(gain(2.0f));
    chain.add(marker(ParallelMarker::Kind::Branch));
    chain.add(gain(2.0f));
    chain.add(marker(ParallelMarker::Kind::Branch));
    chain.add(gain(2.0f));
    chain.add(marker(ParallelMarker::Kind::Merge));

    checkClose(run(chain), 0.6f, "3 caminhos x2 = 0.6");
}

// O que vem antes do Split alimenta todos os caminhos, e o que vem depois
// do Merge recebe a soma.
void testModulesAroundTheSectionSeeInputAndSum()
{
    std::cout << "antes do Split alimenta todos, depois do Merge recebe a soma\n";

    ModuleChain chain;
    chain.add(gain(2.0f));
    chain.add(marker(ParallelMarker::Kind::Split));
    chain.add(gain(1.0f));
    chain.add(marker(ParallelMarker::Kind::Branch));
    chain.add(gain(1.0f));
    chain.add(marker(ParallelMarker::Kind::Merge));
    chain.add(gain(0.5f));

    checkClose(run(chain), 0.2f, "(0.1*2)*(1+1)*0.5 = 0.2");
}

// Level e fase vêm do marcador que ABRE o caminho. Dois caminhos iguais,
// um com a fase invertida, se cancelam — o problema real que o botão de
// fase resolve.
void testLevelAndInvertBelongToTheOpeningMarker()
{
    std::cout << "level e fase do marcador que abre o caminho\n";

    {
        ModuleChain chain;
        auto split = marker(ParallelMarker::Kind::Split);
        split->setLevel(0.5f);
        chain.add(std::move(split));
        chain.add(gain(2.0f));
        chain.add(marker(ParallelMarker::Kind::Merge));

        checkClose(run(chain), 0.1f, "level 0.5 num caminho x2: 0.1");
    }
    {
        ModuleChain chain;
        chain.add(marker(ParallelMarker::Kind::Split));
        chain.add(gain(1.0f));
        auto branch = marker(ParallelMarker::Kind::Branch);
        branch->setInvert(true);
        chain.add(std::move(branch));
        chain.add(gain(1.0f));
        chain.add(marker(ParallelMarker::Kind::Merge));

        checkClose(run(chain), 0.0f, "caminho com fase invertida cancela o igual");
    }
}

void testPanAndPolarityReachSeparateOutputs()
{
    std::cout << "pan e polaridade chegam aos canais corretos\n";
    ModuleChain chain;
    auto split = marker(ParallelMarker::Kind::Split);
    split->setPan(-1.0f);
    chain.add(std::move(split));
    chain.add(gain(2.0f));
    auto branch = marker(ParallelMarker::Kind::Branch);
    branch->setPan(1.0f);
    branch->setInvert(true);
    chain.add(std::move(branch));
    chain.add(gain(3.0f));
    chain.add(marker(ParallelMarker::Kind::Merge));
    chain.add(gain(0.5f));

    const auto [left, right] = runStereo(chain);
    checkClose(left, 0.1f, "amp A so em L, pos Merge x0.5");
    checkClose(right, -0.15f, "amp B invertido so em R, pos Merge x0.5");
}

void testCenterPanPreservesLegacyMonoMix()
{
    std::cout << "pan central preserva o mix mono\n";
    ModuleChain chain;
    chain.add(marker(ParallelMarker::Kind::Split));
    chain.add(gain(2.0f));
    chain.add(marker(ParallelMarker::Kind::Branch));
    chain.add(gain(3.0f));
    chain.add(marker(ParallelMarker::Kind::Merge));
    const auto [left, right] = runStereo(chain);
    checkClose(left, 0.5f, "L recebe soma antiga");
    checkClose(right, 0.5f, "R recebe soma antiga");
}

void testPostMergeEffectsKeepChannelsIndependent()
{
    std::cout << "efeito depois do Merge mantem L/R independentes\n";
    ModuleChain chain;
    auto split = marker(ParallelMarker::Kind::Split);
    split->setPan(-1.0f);
    chain.add(std::move(split));
    chain.add(marker(ParallelMarker::Kind::Merge));
    auto delay = std::make_unique<Delay>();
    delay->setTime(0.01f);
    delay->setFeedback(0.0f);
    delay->setMix(1.0f);
    chain.add(std::move(delay));
    chain.prepare(1000.0, 64);

    std::vector<float> left(64, 0.0f), right;
    right.reserve(64);
    left[0] = 0.5f;
    chain.processStereo(left, right);
    checkClose(left[10], 0.5f, "eco permanece no canal L");
    checkClose(right[10], 0.0f, "eco nao vaza para R");
}

void testPostMergeControlsUpdateBothChannels()
{
    std::cout << "controles depois do Merge atualizam L e R\n";
    ModuleChain chain;
    chain.add(marker(ParallelMarker::Kind::Split));
    chain.add(marker(ParallelMarker::Kind::Merge));
    chain.add(gain(1.0f));
    chain.prepare(1000.0, 64);

    Command change;
    change.type = Command::Type::SetParameter;
    change.moduleIndex = 2;
    change.parameterIndex = 0;
    change.value = 2.0f;
    check(chain.pushCommand(change), "comando de ganho aceito");
    std::vector<float> left(64, 0.1f), right;
    right.reserve(64);
    chain.processStereo(left, right);
    checkClose(left.back(), 0.2f, "ganho atualizado em L");
    checkClose(right.back(), 0.2f, "ganho atualizado em R");
}

// Bypass no marcador silencia o caminho inteiro.
void testBypassedMarkerMutesItsLane()
{
    std::cout << "bypass no marcador silencia o caminho\n";

    ModuleChain chain;
    chain.add(marker(ParallelMarker::Kind::Split));
    chain.add(gain(2.0f));
    chain.add(marker(ParallelMarker::Kind::Branch));
    chain.add(gain(3.0f));
    chain.add(marker(ParallelMarker::Kind::Merge));
    chain.setBypassed(2, true);

    checkClose(run(chain), 0.2f, "so o caminho A (x2) sobra");
}

// Estrutura malformada não quebra: Merge e Branch sem Split passam o sinal
// direto; Split sem Merge fecha no fim da fila.
void testMalformedStructureIsHarmless()
{
    std::cout << "estrutura malformada nao quebra o audio\n";

    {
        ModuleChain chain;
        chain.add(marker(ParallelMarker::Kind::Merge));
        chain.add(marker(ParallelMarker::Kind::Branch));
        chain.add(gain(2.0f));

        checkClose(run(chain), 0.2f, "Merge e Branch soltos sao ignorados");
    }
    {
        ModuleChain chain;
        chain.add(marker(ParallelMarker::Kind::Split));
        chain.add(gain(2.0f));
        chain.add(marker(ParallelMarker::Kind::Branch));
        chain.add(gain(3.0f));

        checkClose(run(chain), 0.5f, "Split sem Merge fecha no fim");
    }
}

// Os marcadores salvam e voltam por preset como qualquer módulo.
void testMarkersRoundTripThroughPresets()
{
    std::cout << "marcadores voltam por preset\n";

    ModuleChain original;
    original.add(marker(ParallelMarker::Kind::Split));
    original.add(gain(2.0f));
    auto branch = marker(ParallelMarker::Kind::Branch);
    branch->setLevel(1.5f);
    branch->setPan(0.5f);
    original.add(std::move(branch));
    original.add(gain(3.0f));
    original.add(marker(ParallelMarker::Kind::Merge));

    ModuleChain restored;
    preset::apply(preset::capture("teste", original), restored);

    check(restored.size() == 5, "cinco modulos");
    check(restored.moduleAt(2).name() == std::string("Branch"), "Branch restaurado");
    checkClose(static_cast<const ParallelMarker&>(restored.moduleAt(2)).pan(), 0.5f,
               "pan restaurado");
    checkClose(run(restored), 0.1f * 2.0f + 0.1f * 3.0f * 1.5f, "mesma soma: 0.65");
}

int main()
{
    std::cout << "\n=== testes dos caminhos paralelos ===\n\n";

    testTwoLanesAreSummed();
    testEveryLaneStartsFromTheSplitInput();
    testModulesAroundTheSectionSeeInputAndSum();
    testLevelAndInvertBelongToTheOpeningMarker();
    testPanAndPolarityReachSeparateOutputs();
    testCenterPanPreservesLegacyMonoMix();
    testPostMergeEffectsKeepChannelsIndependent();
    testPostMergeControlsUpdateBothChannels();
    testBypassedMarkerMutesItsLane();
    testMalformedStructureIsHarmless();
    testMarkersRoundTripThroughPresets();

    return reportResults();
}
