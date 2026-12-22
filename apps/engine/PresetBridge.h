#pragma once

#include <string>

#include "json.hpp"

// Conversão entre o rig da interface e o arquivo .ibifxpreset do desktop.
// Usa a mesma montagem do motor (RigAssembly), então um preset aberto na
// web toca os mesmos módulos, com os mesmos valores.
namespace presetbridge
{
using Json = nlohmann::json;

// Texto do preset para
//   { name, outputDb, items, scenes, files, notes }
// items segue o formato do rig da interface, com "loop" nos amps e valores
// de todos os parâmetros. files lista os arquivos que a interface precisa
// pedir: { instanceId, kind: "ir" | "nam", name, path }. notes descreve o
// que foi aproximado. Lança com mensagem para a interface quando o preset
// não pode virar um rig: módulos fora do catálogo ou rotas que o rig não
// monta.
Json toRig(const std::string& text);

// { name, outputDb, items, scenes } para o texto do preset, no formato
// atual. Gabinetes de fábrica apontam para irs/Factory. IR e NAM escolhidos
// pela pessoa entram pelo nome em "fileName", relativo ao preset.
std::string toPreset(const Json& rig);
}
