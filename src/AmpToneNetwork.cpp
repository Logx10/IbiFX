#include "AmpToneNetwork.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr int kUpdateInterval = 16;

double audioTaper(double position)
{
    return (std::pow(81.0, position) - 1.0) / 80.0;
}

float bounded(float position)
{
    return std::isfinite(position) ? std::clamp(position, 0.0f, 1.0f) : 0.5f;
}
}

void AmpToneNetwork::reset(double rate, int circuit, float bass, float mid, float treble, float volume, bool bright,
                           bool linearTone)
{
    m_bright = bright;
    m_linearTone = linearTone;
    m_rate = rate;
    m_circuit = circuit;
    const std::array positions{bass, mid, treble, volume};
    for (std::size_t i = 0; i < m_controls.size(); ++i)
        m_controls[i].prepare(rate, kDefaultRampSeconds, bounded(positions[i]));
    m_history = {};
    m_untilUpdate = 0;
    rebuild();
}

void AmpToneNetwork::setTargets(float bass, float mid, float treble, float volume, bool bright,
                                bool linearTone)
{
    const std::array positions{bass, mid, treble, volume};
    bool changed = bright != m_bright || linearTone != m_linearTone;
    m_bright = bright;
    m_linearTone = linearTone;
    for (std::size_t i = 0; i < m_controls.size(); ++i)
    {
        const auto previous = m_controls[i].current();
        m_controls[i].setTarget(bounded(positions[i]));
        changed |= previous != m_controls[i].current();
    }
    if (changed) rebuild();
}

void AmpToneNetwork::stamp(int a, int b, double conductance)
{
    if (a != kGround) m_factor[a][a] += conductance;
    if (b != kGround) m_factor[b][b] += conductance;
    if (a != kGround && b != kGround)
    {
        m_factor[a][b] -= conductance;
        m_factor[b][a] -= conductance;
    }
}

void AmpToneNetwork::resistor(int a, int b, double resistance)
{
    stamp(a, b, 1.0 / std::max(1.0, resistance));
}

void AmpToneNetwork::capacitor(int a, int b, double capacitance, double series)
{
    const double g = 2.0 * m_rate * capacitance;
    const double conductance = g / (1.0 + series * g);
    stamp(a, b, conductance);
    m_caps[m_count++] = {a, b, conductance, conductance * series};
}

void AmpToneNetwork::pot(int top, int wiper, int bottom, double resistance, double position)
{
    resistor(top, wiper, resistance * (1.0 - position));
    resistor(wiper, bottom, resistance * position);
}

void AmpToneNetwork::configureFmv(double bass, double mid, double treble)
{
    enum { Feed, Slope, TrebleTop, BassTop, MidTop, MidWiper, ToneOut, Grid };
    const bool major = m_circuit == Major;
    m_sourceConductance = 1.0 / (major ? 38000.0 : 680.0);
    m_nodes = major ? Grid + 1 : ToneOut + 1;
    m_output = major ? Grid : ToneOut;

    // Major 1967 Lead, July 1970 / Dual Rectifier RP-1F, RED, May 1993.
    resistor(Feed, Slope, major ? 33000.0 : 47000.0);
    capacitor(Feed, TrebleTop, major ? 500e-12 : 680e-12);
    capacitor(Slope, BassTop, major ? 22e-9 : 20e-9);
    capacitor(Slope, MidWiper, major ? 22e-9 : 20e-9);
    resistor(BassTop, MidTop, 1e6 * audioTaper(bass));
    pot(MidTop, MidWiper, kGround, 25000.0, mid);
    pot(TrebleTop, ToneOut, BassTop, 250000.0, treble);
    if (major)
        capacitor(ToneOut, Grid, 22e-9);
    else
        capacitor(ToneOut, kGround, 3e-9, 22000.0 + 12500.0); // Presence Red no meio
    resistor(m_output, kGround, 1e6);
}

void AmpToneNetwork::configureJubilee(double bass, double mid, double treble)
{
    enum { Plate, Feed, BassHigh, TrebleTop, BassTop, Slope, MidTop, MidWiper, ToneOut };
    m_nodes = ToneOut + 1;
    m_output = ToneOut;
    m_sourceConductance = 1.0 / 73000.0;

    // Marshall 2555 STD, rev. 3. Os dois elementos de Bass giram juntos.
    const double bassResistance = 1e6 * audioTaper(bass);
    capacitor(Plate, Feed, 4.7e-9);
    capacitor(Plate, BassHigh, 100e-9);
    resistor(BassHigh, Feed, 1e6 - bassResistance);
    resistor(Feed, kGround, 1e5 + bassResistance);
    capacitor(Feed, TrebleTop, 220e-12);
    resistor(Feed, Slope, 100000.0);
    capacitor(Slope, BassTop, 100e-9, 10000.0);
    capacitor(BassTop, kGround, 2.2e-9);
    resistor(BassTop, kGround, 1e5 + bassResistance);
    capacitor(Slope, MidWiper, 10e-9);
    capacitor(TrebleTop, MidTop, 470e-12);
    pot(MidTop, MidWiper, kGround, 100000.0, audioTaper(mid));
    pot(TrebleTop, ToneOut, BassTop, 220000.0, treble);
    resistor(ToneOut, kGround, 1e6);
}

void AmpToneNetwork::configureTopBoost(double bass, double treble)
{
    enum { Feed, Slope, TrebleTop, BassTop, Tail, ToneOut };
    m_nodes = ToneOut + 1;
    m_output = ToneOut;
    // Alimentada por um cathode follower, como a rede do Rectifier.
    m_sourceConductance = 1.0 / 1000.0;

    // Top Boost britânico de 30 W: só Treble e Bass, ambos 1M log. É a rede
    // FMV sem o pot de Middle: no lugar dele, 10k fixos para a terra. Valores
    // mais citados (R 100k, 50 pF, 2 × 22 nF); os desenhos de fábrica variam
    // entre revisões, então isto é uma aproximação do circuito.
    resistor(Feed, Slope, 100000.0);
    capacitor(Feed, TrebleTop, 50e-12);
    capacitor(Slope, BassTop, 22e-9);
    capacitor(Slope, Tail, 22e-9);
    resistor(BassTop, Tail, 1e6 * audioTaper(bass));
    resistor(Tail, kGround, 10000.0);
    pot(TrebleTop, ToneOut, BassTop, 1e6, audioTaper(treble));
    resistor(ToneOut, kGround, 1e6);
}

void AmpToneNetwork::configureBlackface(double bass, double mid, double treble, double volume)
{
    enum { Plate, Slope, TrebleTop, BassTop, MidTop, ToneOut, Grid };
    m_nodes = Grid + 1;
    m_output = Grid;
    m_sourceConductance = 0.0;

    // Twin Reverb AB763, canal Normal. Middle é
    // reostato para terra, ligado ao mesmo nó que a base de Bass.
    resistor(Plate, Slope, 100e3);
    capacitor(Plate, TrebleTop, 250e-12);
    capacitor(Slope, BassTop, 100e-9);
    capacitor(Slope, MidTop, 47e-9);
    resistor(BassTop, MidTop, 250e3 * audioTaper(bass));
    resistor(MidTop, kGround, 10e3 * (m_linearTone ? mid : audioTaper(mid)));
    pot(TrebleTop, ToneOut, BassTop, 250e3, m_linearTone ? treble : audioTaper(treble));
    pot(ToneOut, Grid, kGround, 1e6, audioTaper(volume));
    capacitor(Grid, kGround, 100e-12); // aproximação de Miller na grade V1B
    // Chave Bright. Desligada, o ramo continua na conta, sem capacitância,
    // para os históricos dos outros capacitores não mudarem de lugar.
    capacitor(ToneOut, Grid, m_bright ? 120e-12 : 0.0);
}

AmpToneNetwork::Vector AmpToneNetwork::solve(const Vector& rhs) const
{
    Vector forward{}, result{};
    for (int row = 0; row < m_nodes; ++row)
    {
        double x = rhs[row];
        for (int col = 0; col < row; ++col) x -= m_factor[row][col] * forward[col];
        forward[row] = x / m_factor[row][row];
    }
    for (int row = m_nodes - 1; row >= 0; --row)
    {
        double x = forward[row];
        for (int col = row + 1; col < m_nodes; ++col) x -= m_factor[col][row] * result[col];
        result[row] = x / m_factor[row][row];
    }
    return result;
}

void AmpToneNetwork::setResponse(int index, const Vector& response)
{
    m_outputResponse[index] = response[m_output];
    for (int i = 0; i < m_count; ++i)
    {
        const auto& [a, b, g, ratio] = m_caps[i];
        const double voltage = (a == kGround ? 0.0 : response[a]) - (b == kGround ? 0.0 : response[b]);
        const double self = index == i + 1 ? 2.0 * ratio - 1.0 : 0.0;
        m_stateResponse[i][index] = 2.0 * g * (1.0 - ratio) * voltage + self;
    }
}

void AmpToneNetwork::rebuild()
{
    const double bass = m_controls[0].current(), mid = m_controls[1].current(), treble = m_controls[2].current();
    m_factor = {};
    m_count = 0;
    const bool platePort = m_circuit == Blackface;
    if (platePort) configureBlackface(bass, mid, treble, m_controls[3].current());
    else if (m_circuit == Jubilee) configureJubilee(bass, mid, treble);
    else if (m_circuit == TopBoost) configureTopBoost(bass, treble);
    else configureFmv(bass, mid, treble);

    // A placa do Blackface é um nó de fronteira. Elimine os outros nós
    // para devolver à válvula a carga que depende dos pots e capacitores.
    Vector feed{};
    if (platePort)
    {
        m_portConductance = m_factor[0][0];
        m_factor[0][0] = 1.0;
        for (int node = 1; node < m_nodes; ++node)
        {
            feed[node] = -m_factor[node][0];
            m_factor[node][0] = m_factor[0][node] = 0.0;
        }
    }
    else
    {
        stamp(0, kGround, m_sourceConductance);
        feed[0] = m_sourceConductance;
    }

    // Fatora a rede trapezoidal e pré-calcula a resposta à entrada e a cada
    // corrente de histórico. Com os knobs parados, o áudio só combina essas
    // respostas; os estados dos capacitores persistem ao mexer nos knobs.
    for (int row = 0; row < m_nodes; ++row)
        for (int col = 0; col <= row; ++col)
        {
            double value = m_factor[row][col];
            for (int i = 0; i < col; ++i) value -= m_factor[row][i] * m_factor[col][i];
            m_factor[row][col] = row == col ? std::sqrt(value) : value / m_factor[col][col];
        }

    auto input = solve(feed);
    if (platePort)
    {
        input[0] = 1.0;
        for (int node = 1; node < m_nodes; ++node) m_portConductance -= feed[node] * input[node];
    }
    setResponse(0, input);
    for (int i = 0; i < m_count; ++i)
    {
        Vector rhs{};
        if (m_caps[i].a != kGround) rhs[m_caps[i].a] = 1.0;
        if (m_caps[i].b != kGround) rhs[m_caps[i].b] = -1.0;
        const double plateHistory = rhs[0];
        if (platePort) rhs[0] = 0.0;
        const auto response = solve(rhs);
        if (platePort)
        {
            m_portHistory[i] = plateHistory;
            for (int node = 1; node < m_nodes; ++node) m_portHistory[i] += feed[node] * response[node];
        }
        setResponse(i + 1, response);
    }
}

void AmpToneNetwork::updateControls()
{
    const auto active = [](const SmoothedValue& control) { return control.isSmoothing(); };
    if (std::any_of(m_controls.begin(), m_controls.end(), active))
    {
        for (auto& control : m_controls) control.nextValue();
        const bool finished = std::none_of(m_controls.begin(), m_controls.end(), active);
        if (m_untilUpdate == 0 || finished)
        {
            rebuild();
            m_untilUpdate = finished ? 0 : kUpdateInterval;
        }
        if (m_untilUpdate > 0) --m_untilUpdate;
    }
}

AmpToneNetwork::InputLoad AmpToneNetwork::beginSample()
{
    updateControls();
    double history = 0.0;
    for (int i = 0; i < m_count; ++i) history += m_portHistory[i] * m_history[i];
    return {m_portConductance, history};
}

float AmpToneNetwork::processSample(float input)
{
    updateControls();
    return static_cast<float>(finishSample(input));
}

double AmpToneNetwork::finishSample(double input)
{
    const double x = std::isfinite(input) ? input : 0.0;
    const auto apply = [&](const Response& response) {
        double value = response[0] * x;
        for (int i = 0; i < m_count; ++i) value += response[i + 1] * m_history[i];
        return value;
    };
    const double output = apply(m_outputResponse);
    History next{};
    for (int i = 0; i < m_count; ++i) next[i] = apply(m_stateResponse[i]);
    m_history = next;
    return m_circuit == Blackface && m_controls[3].current() == 0.0f ? 0.0 : output;
}
