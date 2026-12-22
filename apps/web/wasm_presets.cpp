// Arquivos na thread da interface, sem iniciar o áudio: abre e grava
// .ibifxpreset com a mesma montagem do motor (apps/engine) e confere e mede
// modelos .nam com o mesmo diagnóstico do desktop (src/NamDiagnostics).
#include <array>
#include <cstdio>
#include <string>

#include "NamDiagnostics.h"
#include "PresetBridge.h"

namespace
{
std::array<char, 512> lastError{};
std::string result;

template<class Convert>
const char* guarded(const char* input, Convert convert) noexcept
{
    lastError[0] = '\0';
    try
    {
        if (!input) throw std::runtime_error("Entrada vazia");
        result = convert(std::string(input));
        return result.c_str();
    }
    catch (const std::exception& error)
    {
        std::snprintf(lastError.data(), lastError.size(), "%s", error.what());
        return nullptr;
    }
    catch (...)
    {
        std::snprintf(lastError.data(), lastError.size(), "Falha ao ler o arquivo");
        return nullptr;
    }
}
}

extern "C"
{
const char* ibifx_preset_error() noexcept { return lastError.data(); }

// Texto do preset para o JSON do rig. Devolve nulo em erro.
const char* ibifx_preset_to_rig(const char* text) noexcept
{
    return guarded(text, [](const std::string& input) { return presetbridge::toRig(input).dump(); });
}

// JSON do rig para o texto do preset. Devolve nulo em erro.
const char* ibifx_rig_to_preset(const char* json) noexcept
{
    return guarded(json, [](const std::string& input) {
        return presetbridge::toPreset(presetbridge::Json::parse(input));
    });
}

// Conteúdo de um .nam para o diagnóstico em JSON, medido na taxa e no bloco
// do motor web. Devolve nulo em erro, com a mensagem em ibifx_preset_error.
const char* ibifx_nam_report(const char* text, const char* label, double rate, int block) noexcept
{
    const std::string name = label ? label : "modelo.nam";
    return guarded(text, [&name, rate, block](const std::string& input) {
        return namdiag::toJson(namdiag::analyzeText(input, name, rate, block, 0.25));
    });
}
}
