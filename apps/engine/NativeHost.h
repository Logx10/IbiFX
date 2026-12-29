#pragma once

#include "AudioDevice.h"
#include "AudioGate.h"
#include "RigBindings.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

// O protocolo do motor nativo (JSON por pedido), sem transporte. O
// ibifx_native_engine o atende por stdin/stdout; o ibifx_studio, pela ponte
// do WebView. Os dois rodam exatamente este código.
//
// handle() roda na thread de controle, nunca no callback: monta o rig,
// carrega NAM e IR e só publica comandos nas filas do LiveEngine.
class NativeHost
{
public:
    using Json = RigBindings::Json;

    // resources: pasta que contém irs/Factory. Vazio usa a pasta atual.
    // recordings: onde as gravações são salvas; o host escolhe, nunca a página.
    // offline: sem dispositivo; o áudio só anda por pedidos "render".
    NativeHost(AudioDevice::Mode mode, bool offline, std::filesystem::path resources = {},
               std::filesystem::path recordings = "recordings");
    ~NativeHost();

    NativeHost(const NativeHost&) = delete;
    NativeHost& operator=(const NativeHost&) = delete;

    // Uma linha de pedido, uma linha de resposta: {"result":…} ou {"error":…}.
    std::string handleLine(const std::string& line);

    // --- Dentro de um DAW (plugin CLAP) ---
    // Não há dispositivo: o host chama a cada bloco. Exige offline.

    // Controle. A taxa e o maior bloco; com uma sessão aberta, refaz os
    // buffers dela. rigReady roda a cada remontagem, com a porta fechada: é a
    // hora de refazer o que aponta para o rig.
    void setHosted(double sampleRate, int blockSize, std::function<void(RigBindings&)> rigReady);
    // O rig como está soando agora, no formato de "start".
    Json snapshot() const;
    std::size_t latencySamples() const;
    double sampleRate() const { return m_rate; }
    // Se a tela mandou ajustes com o host parado, ninguém os aplicaria.
    void applyWhileIdle();

    // Dono do bloco: áudio, entre gate().enter() e gate().leave().
    AudioGate& gate() { return m_gate; }
    RigBindings& rig();
    bool settled() const;
    void render(const float* input, float* left, float* right, std::size_t frames);
    void resetSound();

private:
    struct Session;

    Json handle(Json& request);
    void resolveFiles(Json& config) const;

    AudioDevice::Mode m_mode;
    bool m_offline;
    double m_rate = 48000.0;
    int m_block = 128;
    bool m_hosted = false;
    std::function<void(RigBindings&)> m_rigReady;
    AudioGate m_gate;
    std::filesystem::path m_resources;
    std::filesystem::path m_recordings;
    std::unique_ptr<Session> m_session;
};
