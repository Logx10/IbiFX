#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "GearLibrary.h"
#include "ModuleChain.h"
#include "json.hpp"

// Como um rig da interface (itens com receita, valores, bypass e loop) vira
// uma lista plana de módulos. O motor da sessão e a conversão para preset
// usam exatamente esta montagem.
namespace rigassembly
{
using Json = nlohmann::json;
inline constexpr std::size_t maxItems = 16;

// As caixas de fábrica: o arquivo no FS da web e o do repositório.
struct FactoryCabinet
{
    const char* id;
    const char* name;
    const char* webPath;
    const char* file;
};
const std::array<FactoryCabinet, 8>& factoryCabinets();
const FactoryCabinet* findFactoryCabinet(const std::string& id);

// Catálogo do motor: o GearLibrary e os gabinetes que a web fornece por FS.
const std::vector<GearModel>& models();
const GearModel* findModel(const std::string& id);
const GearModel& requireModel(const std::string& id);
std::string controlKey(const GearControl& control);

// Split, Caminho e Merge bem formados, sem trecho aninhado ou aberto.
void validateRoutes(const Json& items);

struct Entry
{
    const Json* item;
    const GearModel* model;
    // slots[k] é a posição em modules do k-ésimo módulo da receita.
    std::vector<std::size_t> slots;
};

// Acrescenta a modules os módulos de cada item, na ordem do áudio: o pré do
// amp, os efeitos do loop e a potência. Entradas na ordem de declaração:
// cada amp seguido dos efeitos do seu loop. Um "filePath" no item substitui
// o arquivo da receita. Lança com mensagem para a interface.
std::vector<Entry> assemble(const Json& items, std::vector<Preset::ModuleState>& modules);

// Aplica "values" ao módulo montado. A chave é "k:parâmetro" de qualquer
// módulo da receita. Knobs do painel ficam na faixa do painel; os demais,
// na faixa do próprio parâmetro.
void applyValues(const Entry& entry, ModuleChain& chain);

// Faixas contíguas ocupadas pelo item: uma, ou duas num amp com loop.
std::vector<std::pair<std::size_t, std::size_t>> ranges(const Entry& entry);
}
