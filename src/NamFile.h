#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

#include "NamSummary.h"
#include "json.hpp"

namespace nam
{
class DSP;
}

// Leitura segura de arquivos .nam, antes de entregá-los ao core NAM.
//
// O core confia no arquivo: lê os pesos em sequência e só confere a contagem
// no fim, depois de ter lido além do vetor quando faltam pesos (o LSTM nem
// confere). Um .nam vem do usuário, então tudo o que o core vai ler é
// conferido aqui primeiro: tipos dos campos, versão, taxa, dimensões e a
// quantidade exata de pesos de cada arquitetura, calculada a partir da
// configuração já interpretada pelo próprio core. Um arquivo que passa por
// aqui é construído sem leitura fora do vetor; um que não passa é recusado
// com uma mensagem em português.
namespace namfile
{
struct Error : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

nlohmann::json parse(std::string_view text);
nlohmann::json read(const std::filesystem::path& path);

// Confere o modelo inteiro, inclusive submodelos. Lança Error.
Summary validate(const nlohmann::json& model);

// Constrói o DSP do core sem preaquecimento; validate() vem antes.
std::unique_ptr<nam::DSP> build(const nlohmann::json& model);

// Quantos pesos a arquitetura espera para a configuração. Usado pela
// validação e pelos testes, que conferem a conta contra os modelos de exemplo
// do core.
std::size_t expectedWeights(const nlohmann::json& model);
}
