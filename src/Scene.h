#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "MidiMessage.h"

class ModuleChain;

// A cena só contém controles. Arquivos, ordem e instâncias pertencem ao preset.
struct Scene
{
    struct Slot
    {
        std::string type;
        bool bypassed = false;
        bool solo = false;
        std::vector<std::pair<std::string, float>> parameters;
    };

    std::string name;
    std::uint32_t color = 0x58b995;
    int transitionMs = 20;
    int midiProgram = -1;
    float outputDb = 0;
    std::vector<Slot> slots;
};

using SceneBank = std::array<std::optional<Scene>, 4>;

namespace scene
{
Scene capture(const ModuleChain& chain);
bool compatible(const Scene& snapshot, const ModuleChain& chain);
bool validOutput(float db);
bool validSettings(const Scene& snapshot);
std::optional<std::size_t> program(const SceneBank& scenes, MidiMessage message);
}
