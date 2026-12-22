#pragma once

#include "AudioModule.h"
#include "Oversampler.h"

// OversampledModule — base dos módulos que rodam a curva dentro de um
// Oversampler. Declara o atraso do modo e expõe a escolha do fator.
//
// Quem herda usa m_oversampler.factor() para calcular a taxa interna no
// prepare(). Por isso a troca de fator vale no próximo prepare(), como diz
// AudioModule::setOversampling().
class OversampledModule : public AudioModule
{
public:
    std::size_t latencySamples() const override { return m_oversampler.latencySamples(); }
    int oversampling() const override { return m_oversampler.factor(); }
    bool setOversampling(int factor) override { return m_oversampler.setFactor(factor); }

protected:
    Oversampler m_oversampler;
};
