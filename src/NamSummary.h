#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// O que um arquivo .nam diz sobre si mesmo, já conferido por namfile::validate.
// Fica separado de NamFile.h para que a interface use o resumo sem depender
// do JSON nem do core NAM.
namespace namfile
{
struct Summary
{
    std::string version;
    std::string architecture; // a do arquivo, por exemplo SlimmableContainer
    std::string core; // a que processa o som, por exemplo WaveNet
    std::string name;
    std::string modeledBy;
    std::string gear; // tipo, marca e modelo do equipamento, quando o arquivo diz
    double sampleRate = 0.0; // 0: o arquivo não informa
    std::optional<double> loudness; // dB
    std::optional<double> inputLevel; // dBu
    std::optional<double> outputLevel; // dBu
    std::optional<double> validationEsr; // erro do treino, quanto menor melhor
    std::size_t weights = 0;
    // Pesos de cada tamanho de um contêiner, do menor ao maior. O IbiFX usa o
    // maior, como o core por padrão.
    std::vector<std::size_t> sizes;
};
}
