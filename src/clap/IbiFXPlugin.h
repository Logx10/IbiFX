#pragma once

#include <clap/clap.h>

#include <filesystem>

// O IbiFX inteiro como plugin CLAP: qualquer rig do Studio, com a mesma tela,
// automação de todos os botões e o rig guardado no projeto do DAW.
// Ver docs/plugin-clap.md.
namespace ibifxplugin
{
extern const clap_plugin_descriptor_t descriptor;

// pluginPath: o que o host passou em clap_entry.init().
const clap_plugin_t* create(const clap_host_t* host, const std::filesystem::path& pluginPath);

// Extensão própria: os pedidos da tela (o protocolo do NativeHost), sem a
// janela. É por aqui que os testes fazem o papel dela.
inline constexpr char kPageExtension[] = "com.ibifx.page";
struct PageExtension
{
    // [main-thread] A resposta vale até o próximo pedido.
    const char*(CLAP_ABI* request)(const clap_plugin_t* plugin, const char* line);
};
}
