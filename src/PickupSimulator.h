#pragma once

#include <array>
#include <atomic>
#include <vector>

// Simulacao global da captacao na entrada, antes da cadeia de efeitos.
// Os perfis representam captadores genericos, nao modelos de instrumentos.
class PickupSimulator
{
public:
    // Os dois ultimos somam a resposta eletrica ao efeito medio da posicao e
    // das duas bobinas: de uma guitarra de tres singles (escala de 647,7 mm)
    // para uma de dois humbuckers (628,65 mm), no mesmo lado do corpo.
    enum class Mode { Original, SingleToHumbucker, HumbuckerToSingle, BridgeHumbucker, NeckHumbucker };
    static constexpr int kModes = 5;
    static constexpr double kTrimDb = 6.0;

    void prepare(double sampleRate);
    void setMode(Mode mode);
    Mode mode() const;
    // Ajuste da conversao, em dB (+-kTrimDb): brilho acima de ~2 kHz e volume.
    // Em Original nao fazem nada; em zero, o som e o do perfil.
    void setTrim(double toneDb, double levelDb);
    double toneDb() const;
    double levelDb() const;
    void process(std::vector<float>& buffer);

private:
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        float process(float sample);
        void reset();
    };

    static Biquad makeConversion(double sampleRate, double sourceHz, double sourceQ,
                                 double targetHz, double targetQ, double levelDb);
    static Biquad makePeak(double sampleRate, double hz, double q, double db);
    static Biquad makeHighShelf(double sampleRate, double hz, double q, double db);

    Biquad m_singleToHumbucker;
    Biquad m_humbuckerToSingle;
    Biquad m_bridgePeak, m_bridgeShelf, m_neckShelf;
    std::atomic<Mode> m_mode{Mode::Original};
    std::atomic<double> m_toneDb{0.0}, m_levelDb{0.0};
    Mode m_activeMode = Mode::Original;
    std::array<double, kModes> m_weights{1.0};
    double m_transition = 1.0;
    double m_tone = 1.0, m_level = 1.0, m_low = 0.0, m_lowCoefficient = 0.0;
};
