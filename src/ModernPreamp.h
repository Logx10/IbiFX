#pragma once

#include <array>
#include <vector>

#include "BritPreamp.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"
#include "VoiceFilter.h"

// ModernPreamp — o pré do Modern Hi-Gain, com os canais Clean, Vintage e
// Modern. Segue o esquema da versão de três canais (docs/canais-amps.md):
//
//   Vintage e Modern: V1A -> 20 nF -> 680k/2 nF -> Gain de 250k com bright de
//          500 pF (1 nF no desenho) -> 475k -> V2A -> 475k -> V2B (cátodo de 39k), 1 nF na placa
//          -> 220k -> V3A -> seguidor -> EQ
//   Clean: V1A -> EQ -> Gain de 1M com bright de 120 pF -> V2A -> 3,3M/39 pF
//          -> V1B (cátodo sem capacitor)
//
// O QUE ISSO MUDA NO SOM
// - V2B quase não conduz em repouso: corta um lado da onda bem antes do outro.
//   O capacitor de 1 nF tira o chiado que esse corte cria.
// - O Clean não passa por ela. Entre V2A e V1B o sinal cai 11 vezes, por isso
//   ele segue limpo com o Gain alto.
// - Vintage e Modern têm o mesmo pré. Muda o que vem depois: o filtro do
//   Presence e a realimentação da potência, que o Modern desliga.
//
// O EQ do painel é o módulo ToneStack, depois do pré, com a rede dos canais de
// distorção. No Clean, a diferença entre os dois EQs no meio do curso está nos
// filtros deste módulo.
class ModernPreamp : public OversampledModule
{
public:
    // A ordem é gravada nos presets.
    enum Channel { Clean = 0, Vintage, Modern };

    ModernPreamp();

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    // O circuito inteiro num canal. São dois, para a troca não estalar.
    struct Path
    {
        Channel channel = Modern;
        BritPreamp::Stage first, second, cold, last;
        BritPreamp::Network gain, coldInput, lastInput;
        double inputStep = 1.0, input = 0.0;
        double coldStep = 1.0, coldPlate = 0.0;
        double topStep = 1.0, top = 0.0, level = 1.0;
        VoiceFilter bass;
        std::array<VoiceFilter, 3> voice;

        void prepare(Channel selected, double step, double wiper);
        double process(double volts);
    };

    Channel channelParameter() const;

    std::array<Path, 2> m_paths;
    std::size_t m_active = 0;
    int m_fadeLeft = 0, m_fadeLength = 1;
    SmoothedValue m_wiper;
    float m_currentWiper = -1.0f;
    double m_sampleRate = 48000.0;
};
