#pragma once

#include "AudioDevice.h"
#include "RigBindings.h"

#include <filesystem>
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

private:
    struct Session;

    Json handle(Json& request);
    void resolveFiles(Json& config) const;

    AudioDevice::Mode m_mode;
    bool m_offline;
    std::filesystem::path m_resources;
    std::filesystem::path m_recordings;
    std::unique_ptr<Session> m_session;
};
