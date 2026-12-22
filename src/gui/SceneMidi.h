#pragma once

#include <atomic>
#include <cstdint>
#include <memory>

#include "MidiMessage.h"

struct MIDIEventList;

// Entrada opcional do desktop macOS. Nenhuma referência à cadeia sai da UI.
class SceneMidi
{
public:
    SceneMidi() = default;
    SceneMidi(const SceneMidi&) = delete;
    SceneMidi& operator=(const SceneMidi&) = delete;
    ~SceneMidi();
    bool start();
    void stop();
    bool active() const { return m_client != 0; }
    static int lastProgram(const MIDIEventList& events);
    MidiMessage poll();

private:
    std::uint32_t m_client = 0;
    std::shared_ptr<std::atomic<int>> m_program;
};
