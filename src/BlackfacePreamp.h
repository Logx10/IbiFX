#pragma once

#include "AmpToneNetwork.h"
#include "AudioModule.h"
#include "IronheartTriodeStage.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"

// Os dois canais do Twin Reverb AB763, da entrada à mistura antes da inversora.
// A chave Bright liga 120 pF por cima do Volume.
//
// O Vibrato começa igual ao Normal e tem uma válvula a mais, a que mistura o
// reverb: 3,3M com 10 pF em volta seguram o sinal antes dela. O resultado são
// uns 8 dB a mais, que fazem a potência quebrar antes. O tremolo e o reverb do
// original não estão aqui: há pedais para os dois.
//
// CURSO DE MIDDLE E TREBLE (parâmetro taper, fora do painel)
// 1 é o curso linear, em que o meio do knob é o meio do efeito. 0 é a curva
// logarítmica de antes, que quase não agia até a metade e disparava no fim:
// presets antigos não têm o parâmetro e abrem com ela, iguais ao que eram.
class BlackfacePreamp : public OversampledModule
{
public:
    static constexpr float kDefaultVolume = 0.4f;

    BlackfacePreamp();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    float processSample(float input);
    double vibratoSample(double plate);
    bool linearTone() const { return m_parameters[6].value() >= 0.5f; }

    AmpToneNetwork m_tone;
    IronheartTriodeStage m_first, m_second, m_third;
    double m_internalRate = 0.0;
    double m_gridStep = 0.0, m_gridVoltage = 0.0;
    double m_couplingResistance = 0.0, m_outputConductance = 0.0;
    double m_couplingHistory = 0.0;
    SmoothedValue m_vibrato;
    float m_currentVibrato = 0.0f;
    double m_mixPlate = 0.0, m_mixGrid = 0.0;
    double m_thirdConductance = 0.0, m_thirdResistance = 0.0, m_thirdHistory = 0.0;
};
