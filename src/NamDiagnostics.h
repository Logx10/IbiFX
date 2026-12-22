#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "NamSummary.h"

// Diagnóstico de um modelo NAM para uma taxa e um bloco do motor.
//
// O custo de um NAM varia muito de um arquivo para outro: um WaveNet "nano"
// e um "standard" diferem em dez vezes. A análise carrega o modelo numa
// instância própria, fora da cadeia que toca, e cronometra o processamento de
// um sinal sintético na taxa e no bloco pedidos. Roda no domínio de controle
// e leva alguns décimos de segundo.
namespace namdiag
{
struct Report
{
    namfile::Summary summary;
    double engineRate = 0.0;
    int blockSize = 0;
    double processingRate = 0.0;
    bool resampled = false;
    std::size_t latencySamples = 0;
    // Tempo de processamento dividido pela duração do áudio: 0,1 = 10% de um
    // núcleo. worstBlock é o mesmo para o bloco mais lento, que sofre também
    // com o agendamento do sistema.
    double load = 0.0;
    double worstBlock = 0.0;
    std::uint64_t correctedSamples = 0;
    std::vector<std::string> notes;
};

Report analyzeFile(const std::string& path, double engineRate, int blockSize, double seconds = 0.5);
Report analyzeText(std::string_view text, const std::string& label, double engineRate, int blockSize,
                   double seconds = 0.5);

std::string toJson(const Report& report);
// Linhas em português para o terminal e o desktop.
std::vector<std::string> describe(const Report& report);
}
