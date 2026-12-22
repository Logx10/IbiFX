#include "SceneMidi.h"

#include <CoreMIDI/CoreMIDI.h>

SceneMidi::~SceneMidi()
{
    stop();
}

void SceneMidi::stop()
{
    if (m_client) MIDIClientDispose(m_client);
    m_client = 0;
    m_program.reset();
}

int SceneMidi::lastProgram(const MIDIEventList& events)
{
    int result = -1;
    if (__builtin_available(macOS 12.0, *))
    {
        MIDIEventListForEachEvent(&events, [](void* context, MIDITimeStamp, MIDIUniversalMessage event) {
            if (event.type == kMIDIMessageTypeChannelVoice1
                && event.channelVoice1.status == kMIDICVStatusProgramChange)
                *static_cast<int*>(context) = event.channelVoice1.program;
        }, &result);
    }
    return result;
}

bool SceneMidi::start()
{
    stop();
    if (__builtin_available(macOS 12.0, *))
    {
        if (MIDIClientCreate(CFSTR("IbiFX"), nullptr, nullptr, &m_client) != noErr)
            return false;
        // O bloco do CoreMIDI mantém somente esta caixa de entrada viva.
        // Entre dois quadros da UI prevalece o último Program Change.
        auto program = std::make_shared<std::atomic<int>>(-1);
        MIDIPortRef port = 0;
        auto receive = ^(const MIDIEventList* events, void*) {
            const int value = SceneMidi::lastProgram(*events);
            if (value >= 0) program->store(value);
        };
        if (MIDIInputPortCreateWithProtocol(m_client, CFSTR("Cenas"), kMIDIProtocol_1_0,
                                            &port, receive) == noErr)
        {
            const auto count = MIDIGetNumberOfSources();
            for (ItemCount i = 0; i < count; ++i)
                if (MIDIPortConnectSource(port, MIDIGetSource(i), nullptr) == noErr)
                    m_program = program;
        }
        if (!m_program) stop();
    }
    return active();
}

MidiMessage SceneMidi::poll()
{
    return {MidiMessage::Type::ProgramChange, 0, m_program ? m_program->exchange(-1) : -1};
}
