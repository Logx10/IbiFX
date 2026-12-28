#pragma once

#include "AudioModule.h"
#include "CircuitMath.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"

// VOZ (parâmetro voice, fora do painel)
// 0 e 1 resolvem o circuito de silício; 1 só levanta a saída. 2 é a voz por medição
// (docs/plano-revisao-pedais.md): um transistor quase em corte, que quase não amplifica
// a nota fraca e dispara na forte. Ausente, vale 0: o som de antes.
class BakersfieldFuzz : public OversampledModule
{
public:
    static constexpr float kDefaultVolume = 0.75f;
    BakersfieldFuzz();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    static bool solve(circuit::Voltages& nodes, const circuit::Matrix& linear,
                      const circuit::Voltages& source, int maxIterations);
    void updateDepth(float position);
    float processSample(float input);
    bool starved() const { return m_parameters[2].value() >= 1.5f; }
    float processStarved(float input);

    SmoothedValue m_depth, m_volume;
    circuit::Matrix m_linear{};
    circuit::Voltages m_nodes{};
    double m_inputConductance = 0.0, m_inputStep = 0.0;
    double m_interstageConductance = 0.0, m_mixCapResistance = 0.0;
    double m_mixConductance1 = 0.0, m_mixConductance2 = 0.0;
    double m_mixWeight1 = 0.0, m_mixWeight2 = 0.0;
    double m_mixSelf1 = 0.0, m_mixSelf2 = 0.0, m_mixCross = 0.0;
    double m_inputCap = 0.0, m_interstageCap = 0.0;
    double m_firstOutputCap = 0.0, m_secondOutputCap = 0.0;
    float m_lastOutput = 0.0f;

    struct OnePole
    {
        double low(double input) { return state += coefficient * (input - state); }
        double high(double input) { return input - low(input); }
        double coefficient = 0.0, state = 0.0;
    };
    bool m_starved = false;
    double m_internalRate = 0.0, m_starvedGain = 0.0, m_starvedSwing = 1.0;
    OnePole m_starvedBlock, m_starvedInput, m_starvedOutput, m_starvedTreble;
};
