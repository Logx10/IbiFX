#pragma once

#include <array>

#include "AudioModule.h"
#include "OversampledModule.h"
#include "SmoothedValue.h"

// Modelo reduzido do Big Muff russo Tall Font, com as duas malhas de diodos.
//
// VOZ (parâmetro voice, fora do painel)
// 1 só levanta a saída. 2 também dá mais ganho no Sustain e satura o grave junto, por
// medição (docs/plano-revisao-pedais.md). Ausente, vale 0: o som de antes.
class GreenSiberian : public OversampledModule
{
public:
    GreenSiberian();
    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

private:
    static constexpr std::size_t kDiodeIntervals = 1024;
    using DiodeCurve = std::array<double, kDiodeIntervals + 1>;

    struct StageState
    {
        double inputVoltage = 0.0;
        double millerVoltage = 0.0;
        double diodeVoltage = 0.0;
    };

    struct Stage
    {
        void prepare(double rate, double inputResistance, double collectorLoad);
        double process(double input, StageState& state, const DiodeCurve* freeDiodes = nullptr,
                       const DiodeCurve* limitedDiodes = nullptr, double diodeCapResistance = 0.0) const;
        double baseConductance = 0.0, collectorConductance = 0.0, collectorFromBase = 0.0;
        double inputConductance = 0.0, inputStep = 0.0;
        double feedbackConductance = 0.0, millerConductance = 0.0, inverseDeterminant = 0.0;
        double basePerAmp = 0.0, collectorPerAmp = 0.0;
        double minimum = 0.0, maximum = 0.0;
    };

    static void buildDiodeCurve(DiodeCurve& curve, double resistance);
    static double diodeCurrent(const DiodeCurve& curve, double voltage);
    void updateTone(float position);
    void updateSustain(float position);
    void prepareDiodes();
    bool sustained() const { return m_parameters[3].value() >= 1.5f; }
    float processSample(float input);

    SmoothedValue m_sustain, m_tone, m_volume;
    Stage m_inputStage, m_clippingStage;
    StageState m_input, m_firstClip, m_secondClip;
    DiodeCurve m_freeDiodes{}, m_limitedDiodes{};
    bool m_sustained = false;
    double m_internalRate = 0.0, m_sustainTap = 0.0;
    double m_diodeCapResistance = 0.0;
    double m_sustainCoupling = 0.0, m_sustainVoltage = 0.0;
    double m_lowCapConductance = 0.0, m_highCapConductance = 0.0;
    double m_recoveryConductance = 0.0, m_recoveryStep = 0.0;
    double m_lowDivider = 0.0, m_highDivider = 0.0, m_toneResistance = 0.0;
    double m_lowVoltage = 0.0, m_highVoltage = 0.0, m_toneVoltage = 0.0;
    double m_outputCoupling = 0.0, m_outputVoltage = 0.0;
};
