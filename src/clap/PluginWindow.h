#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

// A tela React dentro da janela do DAW, com o WebView do sistema.
// Tudo na thread principal do host.
class PluginWindow
{
public:
    static constexpr std::uint32_t kWidth = 1280, kHeight = 800, kMinWidth = 900, kMinHeight = 560;

    struct Setup
    {
        std::filesystem::path web;      // a interface compilada
        std::filesystem::path files;    // onde ficam os NAM e IR escolhidos
        std::filesystem::path presets;  // onde "Salvar" grava
        std::function<std::string(const std::string&)> request;
    };

    static std::unique_ptr<PluginWindow> open(Setup setup);
    virtual ~PluginWindow() = default;

    // parent: a NSView do host.
    virtual bool attach(void* parent) = 0;
    virtual void resize(std::uint32_t width, std::uint32_t height) = 0;
    virtual void show(bool visible) = 0;
    // O rig mudou por fora da tela (projeto reaberto, cena por MIDI).
    virtual void notify(const char* event, int detail) = 0;
};
