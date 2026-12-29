#pragma once

#include "ModuleChain.h"
#include "Scene.h"
#include "json.hpp"

#include <optional>

// A mesma receita e os mesmos endereços de controle para o AudioWorklet
// e o processo nativo. O dono mantém a cadeia estável por toda a sessão.
class RigBindings
{
public:
    using Json = nlohmann::json;
    RigBindings(ModuleChain& chain, const Json& config);
    static const std::string& catalog();
    // Identidade deste build: versão do IbiFX, formato de preset e um hash
    // do catálogo. A interface compara com o que foi empacotado junto e
    // recusa um motor de outro build (ver docs/web-distribution.md).
    static const Json& buildInfo();
    const Json& layout() const { return m_layout; }

    // De onde vem o ajuste. Cada fila da cadeia tem um só produtor: a tela usa
    // a de controle; a automação de um DAW chega na thread de áudio e usa a de
    // MIDI, que dentro de um plugin ninguém mais usa.
    enum class From { Control, Audio };
    bool parameter(std::size_t item, std::size_t control, float value, From from = From::Control);
    bool bypass(std::size_t item, bool off, From from = From::Control);
    // Solo de um caminho: só vale no Split e no Branch, que abrem as vias.
    bool solo(std::size_t item, bool on);
    bool soloed(std::size_t item) const;
    // Módulos de um item na cadeia: (primeiro, quantidade) por faixa.
    const std::vector<std::pair<std::size_t, std::size_t>>& moduleRanges(std::size_t item) const
    {
        return bindings.at(item).ranges;
    }
    bool policy(int mode, int seconds);
    bool master(std::size_t index, float value, From from = From::Control);
    float masterValue(std::size_t index) const;
    float value(std::size_t item, std::size_t control) const;
    bool bypassed(std::size_t item) const;

    // Cenas salvas, com os slots só dos módulos dos itens, como num preset.
    Json scenesJson() const;
    bool saveScene(std::size_t index, int ms);
    bool setScene(std::size_t index);
    unsigned sceneMask() const { return m_sceneMask; }
    // Cena ligada a um Program Change, como no desktop. Sem nenhum número
    // definido nas cenas, os programas 0 a 3 chamam as cenas 1 a 4.
    std::optional<std::size_t> sceneForProgram(int program) const
    {
        if (auto index = scene::program(m_scenes, {MidiMessage::Type::ProgramChange, 0, program, 0})) return index;
        for (const auto& saved : m_scenes)
            if (saved && saved->midiProgram >= 0) return std::nullopt;
        const auto index = static_cast<std::size_t>(program);
        if (program >= 0 && index < m_scenes.size() && m_scenes[index]) return index;
        return std::nullopt;
    }

private:
    void importScenes(const Json& scenes);
    bool push(const Command& command, From from);
    struct ParameterBinding
    {
        std::size_t module, parameter;
        float minimum, maximum;
    };
    struct ItemBinding
    {
        // (primeiro módulo, quantidade). Um amp com loop tem duas faixas.
        std::vector<std::pair<std::size_t, std::size_t>> ranges;
        std::vector<ParameterBinding> controls;
    };
    ModuleChain& chain;
    std::vector<ItemBinding> bindings;
    std::array<std::size_t, 3> m_master{};
    Json m_layout;
    SceneBank m_scenes{};
    unsigned m_sceneMask = 0;
};
