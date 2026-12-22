#pragma once

// Incluído antes de todo arquivo do projeto pelo CMake (-include / /FI).
//
// O NeuralAmpModelerCore lê os campos de um .nam com operator[] sobre um
// nlohmann::json const. Quando a chave falta, a biblioteca só tem um assert:
// em Debug o processo aborta, em Release o acesso é comportamento indefinido.
// Um arquivo .nam vem do usuário, então a falta de um campo precisa virar
// uma exceção comum, que o carregamento já trata.
//
// A definição vale para todos os arquivos, e não só para o core: as funções
// do nlohmann são inline, e duas versões diferentes da mesma função no mesmo
// programa violariam a regra de definição única.
#ifdef __cplusplus
#include <stdexcept>

#define JSON_ASSERT(condition)                                                                      \
    ((condition) ? static_cast<void>(0)                                                            \
                 : throw std::runtime_error("JSON sem o campo ou o valor esperado"))
#endif
