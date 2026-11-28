#pragma once

#include <memory>
#include <string>
#include <vector>

#include "AudioModule.h"

// Adaptador mono do NeuralAmpModelerCore para a cadeia do IbiFX.
// loadModel() e prepare() pertencem ao domínio de controle; process() não
// lê arquivos, não prepara o modelo e não aloca memória.
class NamModel : public AudioModule
{
public:
    NamModel();
    ~NamModel() override;

    const char* name() const override;
    void loadModel(const std::string& path);
    const std::string& modelPath() const;

    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::string m_modelPath;
    double m_sampleRate = 0.0;
    int m_blockSize = 0;
};
