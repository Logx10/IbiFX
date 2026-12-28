#pragma once

#include <array>

#include "SmoothedValue.h"

// Redes passivas dos amps com EQ resolvido por análise nodal.
class AmpToneNetwork
{
public:
    // TopBoost vem antes de Blackface porque o ToneStack aceita os circuitos
    // de Major até TopBoost; o Blackface só existe dentro do BlackfacePreamp.
    enum Circuit { Major = 3, Jubilee, Rectifier, TopBoost, Blackface };
    struct InputLoad { double conductance, historyAmps; };

    void reset(double rate, int circuit, float bass, float mid, float treble, float volume = 1.0f, bool bright = false,
               bool linearTone = false);
    void setTargets(float bass, float mid, float treble, float volume = 1.0f, bool bright = false, bool linearTone = false);
    float processSample(float input);
    // No Blackface, a tensão de entrada é a placa resolvida com esta carga.
    InputLoad beginSample();
    double finishSample(double input);

private:
    static constexpr int kGround = -1;
    static constexpr int kMaxNodes = 9;
    static constexpr int kMaxCaps = 7;
    using Vector = std::array<double, kMaxNodes>;
    using Matrix = std::array<Vector, kMaxNodes>;
    using History = std::array<double, kMaxCaps>;

    struct Capacitor
    {
        int a, b;
        double conductance, seriesRatio;
    };

    void stamp(int a, int b, double conductance);
    void resistor(int a, int b, double resistance);
    void capacitor(int a, int b, double capacitance, double series = 0.0);
    void pot(int top, int wiper, int bottom, double resistance, double position);
    void configureFmv(double bass, double mid, double treble);
    void configureJubilee(double bass, double mid, double treble);
    void configureTopBoost(double bass, double treble);
    void configureBlackface(double bass, double mid, double treble, double volume);
    void rebuild();
    void updateControls();
    Vector solve(const Vector& rhs) const;
    void setResponse(int index, const Vector& response);

    std::array<SmoothedValue, 4> m_controls;
    double m_rate = 48000.0;
    int m_circuit = Major;
    bool m_bright = false;  // só no Blackface: 120 pF por cima do Volume
    bool m_linearTone = false;  // só no Blackface: Middle e Treble lineares
    int m_nodes = 0, m_count = 0, m_output = 0, m_untilUpdate = 0;
    double m_sourceConductance = 0.0;
    double m_portConductance = 0.0;
    History m_portHistory{};
    Matrix m_factor{};
    std::array<Capacitor, kMaxCaps> m_caps{};
    History m_history{};
    // Coluna zero é a entrada. As demais são as correntes de histórico.
    using Response = std::array<double, kMaxCaps + 1>;
    Response m_outputResponse{};
    std::array<Response, kMaxCaps> m_stateResponse{};
};
