#pragma once

#include <array>
#include <vector>

#include "OversampledModule.h"
#include "SmoothedValue.h"

// BritPreamp — os prés do Brit Plexi, Brit 800, Brit 200 e Chime 30, estágio
// por estágio.
//
// O Preamp genérico repete a mesma curva três vezes. Aqui cada válvula tem o
// ponto de operação dela, e entre elas ficam os resistores e capacitores do
// esquema (valores e fontes em docs/pre-plexi-800.md):
//
//   Plexi: V1 -> 3,3 nF -> Volume com bright de 4,7 nF -> 470k/470 pF
//          -> V2 -> seguidor de cátodo; o canal normal entra somado em V2
//   800:   V1 -> 22 nF -> 470k/470 pF -> Gain com bright de 1 nF
//          -> V1B (cátodo de 10k) -> 22 nF -> 470k/470 pF -> V2 -> seguidor
//   200:   V1 -> 2,2 nF -> Volume -> 470k/500 pF -> V2, sem seguidor: a placa
//          alimenta o EQ; o canal normal entra somado em V2
//   30:    V1 (placa de 220k) -> 500 pF -> Volume com bright de 100 pF -> V2
//          -> seguidor
//
// O QUE ISSO MUDA NO SOM
// - Gain baixo soa aberto: o bright leva os agudos por fora do knob. Subir o
//   Gain engrossa o som, em vez de só distorcer mais.
// - O Plexi e o 200 estão com os dois canais ligados juntos, o velho truque do
//   cabo entre as entradas: o brilhante sozinho é magro. O Gain gira os dois.
// - No 800, V1B quase não conduz em repouso (cold clipper): corta um lado da
//   onda bem antes do outro. É a mordida dele.
// - A grade que passa a conduzir carrega o capacitor de acoplamento, e o
//   ponto de operação desloca enquanto o acorde soa.
//
// CUSTO
// Resolver a válvula a cada amostra, como no Ironheart, pesa. Aqui a curva de
// cada estágio é resolvida uma vez e vira tabela; por amostra sobram a
// interpolação, o cátodo e a rede linear entre os estágios.
//
// A entrada é em volts. A saída fica perto de [-1, +1] (kOutputVolts no .cpp)
// e alimenta o ToneStack, que bloqueia o DC como no circuito.
class BritPreamp : public OversampledModule
{
public:
    enum Circuit { Plexi = 0, Lead800, Major200, Chime30 };

    BritPreamp();

    const char* name() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;

    // Curva estática de um estágio, em função da tensão de controle: grade
    // menos cátodo quando há capacitor de cátodo, grade para terra sem ele.
    struct Curve
    {
        static constexpr int kPoints = 8192;
        double low = 0.0, scale = 0.0;
        std::vector<float> plate, current;
        double cathodeVolts = 0.0;  // repouso
        double gridLimit = 0.0;     // controle em que a grade começa a conduzir

        void at(double control, double& plateVolts, double& amps) const;
    };

private:
    // Válvula com cátodo: a tensão do cátodo só é estado quando há capacitor.
    struct Stage
    {
        const Curve* curve = nullptr;
        double cathodeResistance = 0.0, cathodeStep = 0.0;
        double cathode = 0.0;
        double restCathode = 0.0, restPlate = 0.0, restAmps = 0.0;

        void prepare(const Curve& shape, double resistance, double farads, double step);
        void reset();
        double gridLimit() const;
        double process(double grid);  // volts AC na saída
    };

    // Rede entre dois estágios: acoplamento, nó A, nó B (topo do pot),
    // cursor W e grade G. A corrente de grade volta para os capacitores.
    struct Network
    {
        struct Values
        {
            double source = 0.0, coupling = 0.0;
            double seriesR = 0.0, seriesC = 0.0;  // A-B
            double pot = 0.0, bright = 0.0;       // B-W-terra
            double mixR = 0.0, mixC = 0.0;        // W-G
            double leak = 0.0, gridC = 0.0;       // G-terra
            double secondPot = 0.0;               // canal normal, por dentro do leak
        } values;
        double step = 0.0;
        double sourceConductance = 0.0, secondConductance = 0.0;
        double couplingVolts = 0.0;
        std::array<double, 4> node{};
        std::array<std::array<double, 4>, 4> inverse{};

        void prepare(const Values& circuit, double timeStep, double wiper);
        void setWiper(double wiper);
        void reset();
        double process(double sourceVolts, double gridLimit, double secondVolts = 0.0);
    };

    int circuitParameter() const;
    double processSample(double input);

    Stage m_first, m_normal, m_cold, m_second;
    Network m_gainNetwork, m_coldNetwork;
    SmoothedValue m_wiper;
    float m_currentWiper = -1.0f;
    int m_circuit = Plexi;
    double m_sampleRate = 48000.0;
    double m_inputStep = 1.0, m_input = 0.0;
    double m_normalStep = 0.0, m_normalVolts = 0.0;  // 22 nF do canal normal
};
