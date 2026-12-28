#include "JubileePreamp.h"

#include <algorithm>
#include <cmath>

#include "IronheartTriodeStage.h"
#include "Preamp.h"

namespace
{
// Volts da entrada em 1,0 e da placa de V2B que valem 1,0 na saída. A saída
// deixa os canais com volume parecido no meio do curso, como no amp.
constexpr double kInputVolts = 1.4;
constexpr double kOutputVolts = 40.0, kLeadOutputVolts = 50.0;
// No Rhythm sem os diodos, a entrada e a escala da saída caem juntas: o volume
// fica e o pré suja mais tarde. Com 1, o fim das notas sai áspero. Ajustado por
// medição (docs/canais-jubilee.md).
constexpr double kRhythmScale = 0.57;

// O que vem depois do pré e o PowerAmp não tem. Acoplamento e transformador
// cortam o subgrave que a assimetria das válvulas gera e arredondam o agudo. A
// ressonância do falante sobe a impedância perto de 120 Hz, e a potência
// entrega mais ali: é o corpo do som. Os números do topo e da ressonância
// foram ajustados por medição (docs/canais-jubilee.md).
constexpr double kRumbleHz = 20.0, kTopHz = 5500.0, kLeadTopHz = 8000.0;
constexpr double kBodyHz = 120.0, kBodyDb = 2.0, kBodyQ = 0.7;

// Tensões calculadas nos três resistores de 10k da fonte, a partir de ~460 V.
constexpr double kFirstSupply = 336.0, kSecondSupply = 355.0;

// Corrente de grade, como no BritPreamp.
constexpr double kGridStart = -0.4, kGridSlope = 2.5e-4;

// 1N4007: ~0,55 V em 1 mA.
constexpr double kDiodeVolts = 1.8 * 0.02585, kDiodeAmps = 7e-9;

// LEDs, uma curva para cada lado: queda em 1 mA e inclinação.
constexpr double kLedVolts = 2.80, kLedSlope = 0.142, kLedBackVolts = 2.25, kLedBackSlope = 0.0956;

constexpr double kTwoPi = 6.283185307179586;
constexpr double kFadeSeconds = 0.01;
constexpr int kWiperBlock = 4;  // amostras entre recálculos da rede com um botão girando

enum Node { Source, PotTop, Wiper, Grid1, Cathode1, Plate1, Coupled, Summing, Grid2, Clip, Cathode2, Plate2, Output, Led, kNodes };
constexpr int kGround = -1;

struct Capacitor { int from, to; double farads; };
constexpr std::array<Capacitor, JubileePreamp::Core::kCaps> kCapacitors{{
    {Source, PotTop, 22e-9}, {PotTop, Wiper, 1e-9},
    {Grid1, Plate1, 2.5e-12}, {Cathode1, kGround, 10e-6}, {Plate1, kGround, 470e-12},
    {Plate1, Coupled, 22e-9}, {Clip, kGround, 2.2e-9}, {Grid2, Plate2, 2.5e-12}, {Plate2, Output, 100e-9},
    {Led, kGround, 1e-9}}};

// Os ramos não lineares: placa e grade de V1B, placa e grade de V2A, diodos, LEDs.
struct Branch { int from, to; };
constexpr std::array<Branch, JubileePreamp::Core::kPorts> kBranches{{
    {Plate1, Cathode1}, {Grid1, Cathode1}, {Plate2, Cathode2}, {Grid2, Cathode2}, {Clip, kGround}, {Led, kGround}}};

using Matrix = std::array<std::array<double, kNodes>, kNodes>;

constexpr std::size_t at(int node) { return static_cast<std::size_t>(node); }

void conductance(Matrix& matrix, int from, int to, double siemens)
{
    matrix[at(from)][at(from)] += siemens;
    if (to == kGround) return;
    matrix[at(to)][at(to)] += siemens;
    matrix[at(from)][at(to)] -= siemens;
    matrix[at(to)][at(from)] -= siemens;
}

// Simétrica e com diagonal dominante: não precisa de pivô.
Matrix inverseOf(Matrix matrix)
{
    Matrix inverse{};
    for (std::size_t k = 0; k < kNodes; ++k) inverse[k][k] = 1.0;
    for (std::size_t column = 0; column < kNodes; ++column)
    {
        const double scale = 1.0 / matrix[column][column];
        for (std::size_t k = 0; k < kNodes; ++k)
        {
            matrix[column][k] *= scale;
            inverse[column][k] *= scale;
        }
        for (std::size_t row = 0; row < kNodes; ++row)
        {
            const double factor = matrix[row][column];
            if (row == column || factor == 0.0) continue;
            for (std::size_t k = 0; k < kNodes; ++k)
            {
                matrix[row][k] -= factor * matrix[column][k];
                inverse[row][k] -= factor * inverse[column][k];
            }
        }
    }
    return inverse;
}

// capacitorStep 0: capacitores abertos, para o repouso.
Matrix network(const JubileePreamp::Panel& panel, double capacitorStep)
{
    Matrix m{};
    const auto resistor = [&m](int from, int to, double ohms) { conductance(m, from, to, 1.0 / ohms); };
    resistor(Source, kGround, 40e3);
    resistor(PotTop, Wiper, std::max(1.0, 1e6 * (1.0 - panel.wiper)));
    resistor(Wiper, kGround, std::max(1.0, 1e6 * panel.wiper));
    resistor(Wiper, Grid1, 100e3);
    resistor(Grid1, Summing, 220e3);
    resistor(Cathode1, kGround, 1.5e3);
    resistor(Plate1, kGround, 100e3);
    resistor(Coupled, Summing, 220e3);
    resistor(Summing, Grid2, 110e3);
    resistor(Grid2, Clip, 47e3);
    // Lead Master de 220k: dos LEDs ao terra, com 47k do cursor à grade. O
    // cursor sai da conta (estrela em triângulo).
    const double above = std::max(1.0, 220e3 * (1.0 - panel.master)), below = std::max(1.0, 220e3 * panel.master);
    if (panel.lead)
    {
        const double star = above * below + below * 47e3 + 47e3 * above;
        resistor(Coupled, Led, 47e3);
        resistor(Led, Grid2, star / below);
        resistor(Led, kGround, star / 47e3);
        resistor(Grid2, kGround, star / above);
        resistor(Summing, kGround, 1.0);  // o relé aterra S
    }
    else
    {
        // O relé aterra os LEDs. O Lead Master continua pendurado na grade;
        // aqui, sempre no meio.
        resistor(Coupled, kGround, 47e3);
        resistor(Led, kGround, 1.0);
        resistor(Grid2, kGround, 47e3 + 55e3);
        // De 1 MΩ a 1 ohm: a chave fecha aos poucos e não estala.
        if (panel.clip > 0.0) resistor(Summing, Clip, std::pow(1e6, 1.0 - panel.clip));
    }
    resistor(Grid2, Output, 1e6);
    resistor(Cathode2, kGround, 1.5e3);
    resistor(Plate2, kGround, 100e3);
    resistor(Output, kGround, 110e3);
    for (const auto& c : kCapacitors)
        conductance(m, c.from, c.to, capacitorStep > 0.0 ? c.farads / capacitorStep : 1e-13);
    return m;
}

// Condução de grade com o resistor em série: u + R*k*u^2 = excesso.
double gridAbove(double excess, double resistance)
{
    return 2.0 * excess / (1.0 + std::sqrt(1.0 + 4.0 * resistance * kGridSlope * excess));
}

struct Curves
{
    BritPreamp::Curve first = BritPreamp::commonCathode(kFirstSupply, 2700.0, true, 100e3);
    // V2B: 470 ohms sem capacitor, placa de 220k direto no EQ.
    BritPreamp::Curve last = BritPreamp::commonCathode(kSecondSupply, 470.0, false, 220e3);
    double lastRest = 0.0;
    Curves()
    {
        double amps = 0.0;
        last.at(0.0, lastRest, amps);
    }
};

const Curves& curves()
{
    static const Curves all;
    return all;
}

// Resolve J s = f no lugar, nas N primeiras linhas; f vira s. Diagonal dominante.
template <std::size_t N, std::size_t M>
void solve(std::array<std::array<double, M>, M>& j, std::array<double, M>& f)
{
    for (std::size_t k = 0; k < N; ++k)
    {
        const double pivot = 1.0 / j[k][k];
        for (std::size_t row = k + 1; row < N; ++row)
        {
            const double factor = j[row][k] * pivot;
            for (std::size_t c = k + 1; c < N; ++c) j[row][c] -= factor * j[k][c];
            f[row] -= factor * f[k];
        }
    }
    for (std::size_t k = N; k-- > 0;)
    {
        for (std::size_t c = k + 1; c < N; ++c) f[k] -= j[k][c] * f[c];
        f[k] /= j[k][k];
    }
}
}

void JubileePreamp::Core::currents(const Ports& volts, Ports& amps, std::array<Ports, kPorts>& slope, bool lead)
{
    slope = {};
    for (const std::size_t tube : {std::size_t{0}, std::size_t{2}})
    {
        const auto plate = IronheartTriodeStage::evaluateTable(volts[tube], volts[tube + 1]);
        amps[tube] = plate.amps;
        slope[tube][tube] = plate.plateDerivative;
        slope[tube][tube + 1] = plate.gridDerivative;
        const double over = std::max(0.0, volts[tube + 1] - kGridStart);
        amps[tube + 1] = kGridSlope * over * over;
        slope[tube + 1][tube + 1] = 2.0 * kGridSlope * over;
    }
    const double up = std::exp(std::min(volts[4] / kDiodeVolts, 60.0)), down = 1.0 / up;
    amps[4] = kDiodeAmps * (up - down);
    slope[4][4] = kDiodeAmps * (up + down) / kDiodeVolts;
    amps[5] = 0.0;
    if (!lead) return;
    const bool forward = volts[5] > 0.0;
    const double knee = forward ? kLedSlope : kLedBackSlope;
    const double led = 1e-3 * std::exp(std::min((std::fabs(volts[5]) - (forward ? kLedVolts : kLedBackVolts)) / knee, 20.0));
    amps[5] = forward ? led : -led;
    slope[5][5] = led / knee;
}

void JubileePreamp::Core::prepare(double step, const Panel& panel)
{
    m_step = step;
    m_lead = panel.lead;
    // Repouso: Newton com os capacitores abertos. Não depende do Gain.
    const Matrix open = inverseOf(network({.lead = m_lead, .wiper = 0.5}, 0.0));
    std::array<double, kNodes> supply{};
    supply[Plate1] = kFirstSupply / 100e3;
    supply[Plate2] = kSecondSupply / 100e3;
    const auto nodeVolts = [&](int node) {
        double sum = 0.0;
        if (node != kGround)
            for (std::size_t k = 0; k < kNodes; ++k) sum += open[at(node)][k] * supply[k];
        return sum;
    };
    const auto transfer = [&](int a, int b) { return a == kGround || b == kGround ? 0.0 : open[at(a)][at(b)]; };
    m_restVolts = {200.0, -1.5, 200.0, -1.5, 0.0, 0.0};
    std::array<Ports, kPorts> slope{};
    for (int pass = 0; pass < 60; ++pass)
    {
        currents(m_restVolts, m_restAmps, slope, m_lead);
        Ports f{};
        std::array<Ports, kPorts> j{};
        for (std::size_t a = 0; a < kPorts; ++a)
        {
            const auto [from, to] = kBranches[a];
            f[a] = m_restVolts[a] - nodeVolts(from) + nodeVolts(to);
            j[a][a] = 1.0;
            for (std::size_t b = 0; b < kPorts; ++b)
            {
                const auto [s, t] = kBranches[b];
                const double k = transfer(from, s) - transfer(from, t) - transfer(to, s) + transfer(to, t);
                f[a] += k * m_restAmps[b];
                for (std::size_t c = 0; c < kPorts; ++c) j[a][c] += k * slope[b][c];
            }
        }
        solve<kPorts>(j, f);
        for (std::size_t a = 0; a < kPorts; ++a) m_restVolts[a] -= f[a];
    }
    currents(m_restVolts, m_restAmps, slope, m_lead);
    setCircuit(panel);
    reset();
}

void JubileePreamp::Core::reset()
{
    m_volts = m_restVolts;
    m_caps = {};
}

// Capacitores por Euler implícito. A rede vira as matrizes do .h, já com os
// nós eliminados.
void JubileePreamp::Core::setCircuit(const Panel& panel)
{
    const Matrix inverse = inverseOf(network(panel, m_step));
    const auto get = [&](int a, int b) { return a == kGround || b == kGround ? 0.0 : inverse[at(a)][at(b)]; };
    const auto across = [&](int from, int to, int s, int t) {
        return get(from, s) - get(from, t) - get(to, s) + get(to, t);
    };
    const auto fill = [&](int from, int to, std::array<double, kCaps>& caps, double& input, Ports& amps) {
        for (std::size_t c = 0; c < kCaps; ++c)
            caps[c] = across(from, to, kCapacitors[c].from, kCapacitors[c].to) * kCapacitors[c].farads / m_step;
        input = across(from, to, Source, kGround) / 40e3;
        for (std::size_t p = 0; p < kPorts; ++p) amps[p] = across(from, to, kBranches[p].from, kBranches[p].to);
    };
    for (std::size_t p = 0; p < kPorts; ++p)
        fill(kBranches[p].from, kBranches[p].to, m_portCaps[p], m_portInput[p], m_portAmps[p]);
    for (std::size_t c = 0; c < kCaps; ++c)
        fill(kCapacitors[c].from, kCapacitors[c].to, m_capCaps[c], m_capInput[c], m_capAmps[c]);
    fill(Output, kGround, m_outCaps, m_outInput, m_outAmps);
}

template <std::size_t caps, std::size_t ports>
double JubileePreamp::Core::solveSample(double volts)
{
    const auto linear = [&](const std::array<double, kCaps>& gains, double input) {
        double sum = input * volts;
        for (std::size_t c = 0; c < caps; ++c) sum += gains[c] * m_caps[c];
        return sum;
    };
    Ports open{};
    for (std::size_t p = 0; p < ports; ++p) open[p] = linear(m_portCaps[p], m_portInput[p]) + m_restVolts[p];

    Ports amps{};
    m_iterations = 0;
    for (bool last = false; !last && m_iterations < 24;)
    {
        ++m_iterations;
        std::array<Ports, kPorts> slope{}, j{};
        currents(m_volts, amps, slope, ports > 5);
        for (std::size_t p = 0; p < ports; ++p) amps[p] -= m_restAmps[p];
        Ports f{};
        double error = 0.0;
        for (std::size_t a = 0; a < ports; ++a)
        {
            const Ports& k = m_portAmps[a];
            f[a] = m_volts[a] - open[a];
            for (std::size_t b = 0; b < ports; ++b) f[a] += k[b] * amps[b];
            error = std::max(error, std::fabs(f[a]));
            // Placa e grade de cada válvula; os outros ramos são só deles.
            j[a][0] = k[0] * slope[0][0];
            j[a][1] = k[0] * slope[0][1] + k[1] * slope[1][1];
            j[a][2] = k[2] * slope[2][2];
            j[a][3] = k[2] * slope[2][3] + k[3] * slope[3][3];
            j[a][4] = k[4] * slope[4][4];
            if constexpr (ports > 5) j[a][5] = k[5] * slope[5][5];
            j[a][a] += 1.0;
        }
        if (error < 1e-9) break;
        solve<ports>(j, f);
        // Passo limitado: a exponencial dos diodos e o corte não disparam.
        constexpr Ports kLimit{60.0, 1.0, 60.0, 1.0, 0.12, 0.4};
        double scale = 1.0;
        for (std::size_t p = 0; p < ports; ++p) scale = std::min(scale, kLimit[p] / std::max(std::fabs(f[p]), 1e-30));
        for (std::size_t p = 0; p < ports; ++p) f[p] *= -scale;
        for (std::size_t p = 0; p < ports; ++p) m_volts[p] += f[p];
        // Newton converge ao quadrado: perto da solução, basta corrigir as
        // correntes pela inclinação, sem ler as curvas de novo.
        last = scale == 1.0 && error < 2e-3;
        if (last)
            for (std::size_t p = 0; p < ports; ++p)
                for (std::size_t q = 0; q < ports; ++q) amps[p] += slope[p][q] * f[q];
    }

    const auto drop = [&amps](const Ports& gains) {
        double sum = 0.0;
        for (std::size_t p = 0; p < ports; ++p) sum += gains[p] * amps[p];
        return sum;
    };
    const double output = linear(m_outCaps, m_outInput) - drop(m_outAmps);
    std::array<double, kCaps> next{};
    for (std::size_t c = 0; c < caps; ++c) next[c] = linear(m_capCaps[c], m_capInput[c]) - drop(m_capAmps[c]);
    m_caps = next;
    return output;
}

double JubileePreamp::Core::process(double volts)
{
    return m_lead ? solveSample<kCaps, kPorts>(volts) : solveSample<kCaps - 1, kPorts - 1>(volts);
}

JubileePreamp::JubileePreamp()
{
    m_parameters.emplace_back("gain", "Gain", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("channel", "Channel", static_cast<float>(Lead), static_cast<float>(RhythmClip),
                              static_cast<float>(Lead));
    m_parameters.emplace_back("lead", "Lead Master", 0.0f, 1.0f, 0.5f);
    prepare(48000.0, 512);
}

const char* JubileePreamp::name() const
{
    return "JubileePreamp";
}

JubileePreamp::Channel JubileePreamp::channelParameter() const
{
    return static_cast<Channel>(std::clamp(static_cast<int>(std::lround(m_parameters[1].value())),
                                           static_cast<int>(Lead), static_cast<int>(RhythmClip)));
}

JubileePreamp::Panel JubileePreamp::panelFor(Channel channel) const
{
    return {.lead = channel == Lead, .wiper = m_currentWiper, .clip = m_currentClip, .master = m_currentMaster};
}

void JubileePreamp::Path::prepare(const Panel& panel, double step)
{
    first.prepare(curves().first, 2700.0, 0.68e-6, step);
    core.prepare(step, panel);
    inputStep = -std::expm1(-step / (68e3 * 100e-12));  // Miller de V1A
    couplingStep = step / 100e-9;
    topStep = -std::expm1(-kTwoPi * (panel.lead ? kLeadTopHz : kTopHz) * step);
    rumbleStep = -std::expm1(-kTwoPi * kRumbleHz * step);
    body.bell(kBodyHz, kBodyDb, kBodyQ, step);
    reset(panel);
}

void JubileePreamp::Path::reset(const Panel& panel)
{
    first.reset();
    core.setCircuit(panel);
    core.reset();
    input = couplingVolts = top = 0.0;
    rumble = {};
    body.reset();
}

double JubileePreamp::Path::process(double sample, const Panel& panel)
{
    const double scale = panel.lead ? 1.0 : kRhythmScale + (1.0 - kRhythmScale) * panel.clip;
    input += inputStep * (sample * kInputVolts * scale - input);
    double grid = input;
    if (const double excess = grid - first.gridLimit(); excess > 0.0) grid -= excess - gridAbove(excess, 68e3);

    // Send do loop: 100k e 10k. Depois, 100 nF, 1M e a grade de V2B.
    constexpr double kSource = 100e3 * 10e3 / 110e3;
    const double open = core.process(first.process(grid)) / 11.0 - couplingVolts;
    grid = open * 1e6 / (1e6 + kSource);
    const auto& last = curves().last;
    if (const double excess = grid - last.gridLimit; excess > 0.0) grid -= excess - gridAbove(excess, kSource);
    couplingVolts += couplingStep * (open - grid) / kSource;

    double plate = 0.0, amps = 0.0;
    last.at(grid, plate, amps);
    const double volts = panel.lead ? kLeadOutputVolts : kOutputVolts * scale;
    top += topStep * ((plate - curves().lastRest) / volts - top);
    double output = top;
    for (double& low : rumble)
    {
        low += rumbleStep * (output - low);
        output -= low;
    }
    return body.process(output);
}

void JubileePreamp::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0;
    m_wiper.prepare(m_sampleRate, kDefaultRampSeconds, Preamp::gainTaper(m_parameters[0].value()));
    m_clip.prepare(m_sampleRate, static_cast<float>(kFadeSeconds), 0.0f);
    m_master.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());
    m_fadeLength = std::max(1, static_cast<int>(kFadeSeconds * m_sampleRate));
    const double step = 1.0 / (m_sampleRate * m_oversampler.factor());
    for (const Channel channel : {Lead, Rhythm}) pathOf(channel).prepare(panelFor(channel), step);
    reset();
}

void JubileePreamp::reset()
{
    m_channel = m_previousChannel = channelParameter();
    m_fadeLeft = m_untilUpdate = 0;
    m_wiper.snapTo(m_currentWiper = Preamp::gainTaper(m_parameters[0].value()));
    m_clip.snapTo(m_currentClip = m_channel == RhythmClip ? 1.0f : 0.0f);
    m_master.snapTo(m_currentMaster = m_parameters[2].value());
    for (const Channel channel : {Lead, Rhythm}) pathOf(channel).reset(panelFor(channel));
    m_oversampler.reset();
}

// Anda uma amostra com os botões; diz se a rede precisa ser refeita.
bool JubileePreamp::updatePanel()
{
    const float wiper = m_wiper.nextValue(), clip = m_clip.nextValue(), master = m_master.nextValue();
    if (wiper == m_currentWiper && clip == m_currentClip && master == m_currentMaster) return false;
    const bool moving = m_wiper.isSmoothing() || m_clip.isSmoothing() || m_master.isSmoothing();
    if (--m_untilUpdate >= 0 && moving) return false;
    m_untilUpdate = kWiperBlock - 1;
    m_currentWiper = wiper;
    m_currentClip = clip;
    m_currentMaster = master;
    return true;
}

void JubileePreamp::process(std::vector<float>& buffer)
{
    // Uma troca durante a transição espera ela acabar.
    if (const Channel channel = channelParameter(); m_fadeLeft == 0 && channel != m_channel)
    {
        const bool sameCircuit = channel != Lead && m_channel != Lead;
        m_previousChannel = m_channel;
        m_channel = channel;
        // Entre Rhythm e Rhythm Clip só fecha uma chave.
        if (!sameCircuit)
        {
            m_fadeLeft = m_fadeLength;
            if (channel != Lead) m_clip.snapTo(m_currentClip = channel == RhythmClip ? 1.0f : 0.0f);
            pathOf(channel).reset(panelFor(channel));
        }
    }
    m_wiper.setTarget(Preamp::gainTaper(m_parameters[0].value()));
    // Na passagem para o Lead, a chave fica onde estava.
    if (m_channel != Lead) m_clip.setTarget(m_channel == RhythmClip ? 1.0f : 0.0f);
    m_master.setTarget(m_parameters[2].value());
    for (float& sample : buffer)
    {
        const bool changed = updatePanel();
        const Panel panel = panelFor(m_channel), oldPanel = panelFor(m_previousChannel);
        Path& path = pathOf(m_channel);
        Path& oldPath = pathOf(m_previousChannel);
        if (changed)
        {
            path.core.setCircuit(panel);
            if (m_fadeLeft > 0) oldPath.core.setCircuit(oldPanel);
        }
        const float input = std::isfinite(sample) ? std::clamp(sample, -20.0f, 20.0f) : 0.0f;
        const double old = m_fadeLeft > 0 ? static_cast<double>(m_fadeLeft) / m_fadeLength : 0.0;
        sample = m_oversampler.process(input, [&](float x) {
            const double now = path.process(x, panel);
            return static_cast<float>(old > 0.0 ? now + old * (oldPath.process(x, oldPanel) - now) : now);
        });
        if (m_fadeLeft > 0) --m_fadeLeft;
    }
}
