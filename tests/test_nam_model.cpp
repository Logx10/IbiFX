#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "ModuleChain.h"
#include "NamModel.h"
#include "GearLibrary.h"
#include "Preset.h"
#include "PresetManager.h"
#include "Serialization.h"
#include "WavFile.h"
#include "offline.h"
#include "test_helpers.h"

int main()
{
    const std::string path = IBIFX_NAM_TEST_MODEL;
    NamModel empty;
    std::vector<float> dry(80, 0.1f);
    empty.prepare(48000.0, 32);
    empty.process(dry);
    check(std::all_of(dry.begin(), dry.end(), [](float x) { return x == 0.1f; }),
          "NAM sem arquivo passa o sinal direto");

    auto model = std::make_unique<NamModel>();
    model->loadModel(path);
    model->findParameter("input")->setValue(3.0f);
    model->findParameter("output")->setValue(-2.0f);
    model->prepare(48000.0, 32);
    std::vector<float> processed(80, 0.1f);
    model->process(processed);
    check(std::all_of(processed.begin(), processed.end(), [](float x) { return std::isfinite(x); }),
          "NAM produz amostras finitas em bloco maior que o preparado");
    check(std::any_of(processed.begin(), processed.end(), [](float x) { return std::abs(x - 0.1f) > 1e-4f; }),
          "NAM processa o sinal carregado");

    ModuleChain chain;
    chain.add(std::move(model));
    const Preset captured = preset::capture("NAM", chain);
    check(captured.modules[0].modelPath == path, "preset captura caminho do modelo");
    const Preset restored = preset::deserialize(preset::serialize(captured));
    check(restored.modules[0].modelPath == path, "texto preserva caminho do modelo");

    ModuleChain rebuilt;
    preset::apply(restored, rebuilt);
    rebuilt.prepare(48000.0, 32);
    std::vector<float> replay(80, 0.1f);
    rebuilt.process(replay);
    bool same = true;
    for (std::size_t i = 0; i < replay.size(); ++i)
        same = same && std::abs(replay[i] - processed[i]) < 1e-4f;
    check(same, "preset restaurado produz o mesmo audio");

    WavFile stereo;
    stereo.sampleRate = 48000.0;
    stereo.channels = {std::vector<float>(80, 0.1f), std::vector<float>(80, 0.1f)};
    const WavFile rendered = offline::processFile(stereo, rebuilt, 32);
    check(rendered.channels[0] == rendered.channels[1],
          "render offline reinicia o NAM entre canais iguais");

    bool rejectedRate = false;
    try
    {
        rebuilt.prepare(44100.0, 32);
    }
    catch (const std::runtime_error&)
    {
        rejectedRate = true;
    }
    check(rejectedRate, "taxa incompativel e rejeitada para modelo sem resampling");

    bool rejectedMissing = false;
    try
    {
        empty.loadModel("/arquivo/que/nao/existe.nam");
    }
    catch (const std::runtime_error&)
    {
        rejectedMissing = true;
    }
    check(rejectedMissing, "arquivo NAM ausente e rejeitado");

    namespace fs = std::filesystem;
    const fs::path tempRoot = fs::temp_directory_path()
        / ("ibifx_nam_catalog_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tempRoot / "models");
    fs::create_directories(tempRoot / "presets");
    const fs::path localModel = (tempRoot / "models/Example Head.nam").lexically_normal();
    fs::copy_file(path, localModel);

    GearLibrary library;
    check(library.scanNamModels((tempRoot / "models").string()) == 1,
          "catalogo encontra o modelo NAM local");
    check(library.scanNamModels((tempRoot / "models").string()) == 1,
          "releitura nao duplica o modelo NAM");
    const GearModel* gear = library.find("amp.nam-file.example-head");
    check(gear != nullptr && fs::path(gear->modules[0].modelPath).lexically_normal() == localModel,
          "modelo local aparece como ampli Neural");

    Preset portable;
    portable.name = "NAM relativo";
    Preset::ModuleState state;
    state.type = "NamModel";
    state.modelPath = "models/Example Head.nam";
    portable.modules.push_back(state);
    const fs::path presetPath = tempRoot / "presets/nam.ibifxpreset";
    preset::save(portable, presetPath.string());
    const Preset reloaded = preset::load(presetPath.string());
    check(fs::path(reloaded.modules[0].modelPath).lexically_normal() == localModel,
          "preset resolve modelo relativo a partir da pasta do projeto");
    fs::remove_all(tempRoot);

    std::cout << "\n=== testes do NAM ===\n";
    return failures == 0 ? 0 : 1;
}
