#include "Scene.h"

#include <cmath>

#include "ModuleChain.h"

namespace scene
{
Scene capture(const ModuleChain& chain)
{
    Scene result;
    result.outputDb = chain.outputDb();
    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        const auto& module = chain.moduleAt(i);
        Scene::Slot slot{module.name(), chain.isBypassed(i), chain.isSolo(i), {}};
        for (std::size_t p = 0; p < module.parameterCount(); ++p)
        {
            const auto& parameter = module.parameterAt(p);
            slot.parameters.emplace_back(parameter.id(), parameter.value());
        }
        result.slots.push_back(std::move(slot));
    }
    return result;
}

bool validOutput(float db)
{
    return std::isfinite(db) && db >= -60 && db <= 12;
}

bool validSettings(const Scene& snapshot)
{
    return snapshot.name.find_first_of("\r\n") == std::string::npos
        && snapshot.color <= 0xffffff && validOutput(snapshot.outputDb)
        && snapshot.transitionMs >= 0 && snapshot.transitionMs <= 2000
        && snapshot.midiProgram >= -1 && snapshot.midiProgram <= 127;
}

bool compatible(const Scene& snapshot, const ModuleChain& chain)
{
    if (!validSettings(snapshot) || snapshot.slots.size() != chain.size()) return false;
    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        const auto& module = chain.moduleAt(i);
        const auto& slot = snapshot.slots[i];
        if (slot.type != module.name() || slot.parameters.size() != module.parameterCount()
            || (slot.solo && slot.type != "Split" && slot.type != "Branch"))
            return false;
        for (std::size_t p = 0; p < module.parameterCount(); ++p)
        {
            const auto& parameter = module.parameterAt(p);
            const auto& [id, value] = slot.parameters[p];
            if (id != parameter.id() || !std::isfinite(value)
                || value < parameter.minValue() || value > parameter.maxValue())
                return false;
        }
    }
    return true;
}

std::optional<std::size_t> program(const SceneBank& scenes, MidiMessage message)
{
    if (message.type == MidiMessage::Type::ProgramChange && message.channel >= 0
        && message.channel < 16 && message.data1 >= 0 && message.data1 < 128)
        for (std::size_t i = 0; i < scenes.size(); ++i)
            if (scenes[i] && scenes[i]->midiProgram == message.data1) return i;
    return std::nullopt;
}
}

bool ModuleChain::pushScene(const Scene& snapshot)
{
    if (!scene::compatible(snapshot, *this)) return false;
    auto& batch = m_sceneBatch;
    batch.clear();
    for (std::size_t i = 0; i < size(); ++i)
    {
        const auto& slot = snapshot.slots[i];
        for (std::size_t p = 0; p < slot.parameters.size(); ++p)
            batch.push_back({Command::Type::SetParameter, i, p, slot.parameters[p].second});
        batch.push_back({Command::Type::SetBypass, i, 0, slot.bypassed ? 1.f : 0.f});
        if (m_slots[i].marker)
            batch.push_back({Command::Type::SetSolo, i, 0, slot.solo ? 1.f : 0.f});
    }
    batch.push_back({Command::Type::FinishScene, 0,
                     static_cast<std::size_t>(snapshot.transitionMs), snapshot.outputDb});
    return m_commands.pushBatch(batch);
}
