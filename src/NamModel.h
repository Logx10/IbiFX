#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "AudioModule.h"
#include "NamSummary.h"

// Adaptador mono do NeuralAmpModelerCore para a cadeia do IbiFX.
// loadModel() e prepare() pertencem ao domínio de controle; process() não
// lê arquivos, não prepara o modelo e não aloca memória.
//
// O arquivo é conferido por namfile antes de chegar ao core. Um modelo
// treinado numa taxa diferente da do motor roda na taxa dele, com conversão
// na entrada e na saída; o atraso da conversão aparece em latencySamples().
class NamModel : public AudioModule
{
public:
    NamModel();
    ~NamModel() override;

    const char* name() const override;
    void loadModel(const std::string& path);
    // O mesmo, a partir do conteúdo de um .nam. label fica como caminho do
    // modelo; serve à análise de arquivos que não estão no disco.
    void loadModelText(std::string_view text, const std::string& label);
    const std::string& modelPath() const;
    // O arquivo do preset não existe nesta máquina: passagem direta, com o
    // caminho guardado para salvar de novo.
    void markModelMissing(const std::string& path);
    bool modelMissing() const { return m_missing; }

    bool hasModel() const { return m_impl != nullptr; }
    // Resumo do arquivo carregado. Vazio sem modelo.
    const namfile::Summary& summary() const;
    // Taxa em que o modelo processa: a dele, ou a do motor.
    double processingRate() const;
    bool resampled() const;
    std::size_t latencySamples() const override;
    // Amostras da saída do modelo que não eram finitas ou passavam de ±16
    // (+24 dBFS), substituídas desde o último prepare. Um modelo saudável
    // fica em zero.
    std::uint64_t correctedSamples() const { return m_corrected.load(std::memory_order_relaxed); }

    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    struct Impl;
    void install(std::unique_ptr<Impl> next, const std::string& label);
    void configure(Impl& impl, double sampleRate, int blockSize);

    std::unique_ptr<Impl> m_impl;
    std::string m_modelPath;
    bool m_missing = false;
    double m_sampleRate = 0.0;
    int m_blockSize = 0;
    std::atomic<std::uint64_t> m_corrected{0};
};
