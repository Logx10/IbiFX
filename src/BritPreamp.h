#pragma once

#include <array>
#include <vector>

#include "OversampledModule.h"
#include "SmoothedValue.h"
#include "VoiceFilter.h"

// BritPreamp — os prés do Brit 45, Brit 800, Brit 200, Chime 30 e Tweed '59,
// estágio por estágio.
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
//   Tweed: V1 (12AY7) -> 20 nF -> Volume com bright de 100 pF -> 270k -> V2
//          -> seguidor; o canal normal entra somado em V2
//   45:    o circuito do Tweed com uma ECC83 em V1. O Plexi fica para os
//          presets de quando o Brit 45 era ele
//
// CANAIS (parâmetro channel)
// - Plexi, 45, 200 e Tweed têm dois volumes que se somam em V2. "Both" gira os
//   dois; "Bright" e "Normal" fecham o outro, como no painel.
// - O 30 tem o Top Boost no canal Brilliant. "Normal" e "Brilliant" são os
//   canais sem ele: uma válvula, o volume e a potência, sem Treble e Bass. O
//   ToneStack continua na cadeia, então a saída desses canais compensa a curva
//   dele no meio do curso.
// - O 800 tem um canal só, e ignora o parâmetro.
//
// O QUE ISSO MUDA NO SOM
// - Gain baixo soa aberto: o bright leva os agudos por fora do knob. Subir o
//   Gain engrossa o som, em vez de só distorcer mais.
// - Em "Both", os dois canais estão ligados juntos, o velho truque do cabo
//   entre as entradas: o brilhante sozinho é magro. O Gain gira os dois.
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
    enum Circuit { Plexi = 0, Lead800, Major200, Chime30, Tweed59, Brit45 };
    // A ordem é gravada nos presets; zero é o som de antes dos canais.
    enum Channel { Both = 0, Bright, Normal };
    // O parâmetro voice em 0 é o som de antes do ajuste do 200, do Tweed e do 30
    // (docs/canais-amps.md). No 30 e no Tweed, 1 é o primeiro ajuste. 2 é
    // a voz para a potência com a carga do falante (parâmetro load do PowerAmp). No
    // 45, 0 e 1 são o primeiro ajuste.
    enum ChimeChannel { TopBoost = 0, ChimeNormal, ChimeBrilliant };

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

    // Estágio de cátodo comum. Resolve a válvula ponto a ponto: só no domínio
    // de controle. tail é a parte do resistor de cátodo fora do capacitor.
    static Curve commonCathode(double supply, double cathodeResistor, bool bypassed,
                               double plateResistor, double tail = 0.0, bool lowMu = false);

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

    // Segundo estágio ligado direto a um seguidor de cátodo; plate da curva é o
    // cátodo do seguidor. toneLoad é a carga do EQ em AC.
    static Curve withFollower(double supply, double cathodeResistor, bool bypassed,
                              double followerResistor = 100e3, double toneLoad = 56e3,
                              double plateResistor = 100e3);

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

        // second: cursor do outro canal, quando há secondPot.
        void prepare(const Values& circuit, double timeStep, double wiper, double second);
        void prepare(const Values& circuit, double timeStep, double wiper) { prepare(circuit, timeStep, wiper, wiper); }
        void setWiper(double wiper, double second);
        void setWiper(double wiper) { setWiper(wiper, wiper); }
        void reset();
        double process(double sourceVolts, double gridLimit, double secondVolts = 0.0);
    };

private:
    int circuitParameter() const;
    int channelParameter() const;
    void setWipers();
    int voiceParameter() const;
    void prepareVoice();
    double chimeSample(double plate);
    void wakeChannel(std::size_t index);
    double processSample(double input);

    // Ajuste de voz do 200, do 45 e do Tweed: filtros antes da primeira válvula, que
    // decidem o que distorce, e depois do pré. Rodam na taxa do motor.
    struct Voice
    {
        std::array<VoiceFilter, 2> before;
        std::array<VoiceFilter, 3> after;
        double input = 1.0, output = 1.0;
    };
    Voice m_voice;
    int m_voiceRevision = 0;

    Stage m_first, m_normal, m_cold, m_second;
    Network m_gainNetwork, m_coldNetwork;
    SmoothedValue m_wiper, m_secondWiper;
    float m_currentWiper = -1.0f, m_currentSecond = -1.0f;

    // Chime 30: quanto de cada canal está na saída, e os dois sem Top Boost.
    struct PlainChannel
    {
        Network volume;
        std::array<VoiceFilter, 3> voice;
        double level = 0.0;
    };
    std::array<SmoothedValue, 3> m_weights;
    std::array<float, 3> m_currentWeights{1.0f, 0.0f, 0.0f};
    std::array<PlainChannel, 2> m_plain;
    std::array<VoiceFilter, 2> m_topBoostVoice;  // depois de V1, só no Top Boost
    double m_topBoostLevel = 1.0;

    // Voz 2 do 45 e do 200: o canal Bright tem um filtro só dele. No 45, o Normal
    // sozinho chega mais forte a V2.
    VoiceFilter m_brightVoice;
    bool m_brightShaped = false;
    // Voz 2 do 200: o do Bright entra com o Gain aberto, e o Normal tem o grave e o
    // agudo dele, antes da soma em V2.
    std::array<VoiceFilter, 2> m_normalVoice;
    bool m_openShaped = false;
    SmoothedValue m_normalLevel;
    float m_currentNormalLevel = 1.0f;
    int m_circuit = Plexi;
    double m_sampleRate = 48000.0;
    double m_inputStep = 1.0, m_input = 0.0;
    double m_normalStep = 0.0, m_normalVolts = 0.0;  // 22 nF do canal normal
};
