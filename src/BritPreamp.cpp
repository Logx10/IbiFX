#include "BritPreamp.h"

#include <algorithm>
#include <cmath>

#include "IronheartTriodeStage.h"
#include "Preamp.h"

namespace
{
using Curve = BritPreamp::Curve;

// Volts no cátodo do seguidor que valem 1,0 na saída.
constexpr double kOutputVolts = 40.0;

// Corrente de grade: começa em Vgk = -0,4 V e cresce com o quadrado
// (~0,5 mA em +1 V), a ordem de grandeza das curvas de um ECC83.
constexpr double kGridStart = -0.4;
constexpr double kGridSlope = 2.5e-4;

constexpr double kPlateResistor = 100e3;
constexpr double kPot = 1e6;

// Tensões do pré: queda calculada nos resistores de 10k da fonte a partir de
// ~460 V. Não são medidas (os esquemas não trazem).
constexpr double kPlexiFirst = 305.0, kPlexiSecond = 335.0;
constexpr double kLeadFirst = 365.0, kLeadSecond = 380.0;
// No 200, a conta sai de ~560 V pelo divisor de 25k e 100k do desenho.
constexpr double kMajorFirst = 345.0, kMajorSecond = 365.0;
constexpr double kChimeSupply = 290.0;  // anotada nos dois desenhos
constexpr double kChimePlateResistor = 220e3;

double anode(double plateCathode, double gridCathode)
{
    return IronheartTriodeStage::evaluate(plateCathode, gridCathode).amps;
}

// Raiz de uma função crescente em [low, high].
template <typename Function>
double root(double low, double high, Function&& function)
{
    for (int i = 0; i < 34; ++i)
    {
        const double middle = 0.5 * (low + high);
        (function(middle) > 0.0 ? high : low) = middle;
    }
    return 0.5 * (low + high);
}

struct Point { double control, plate, amps; };

// Pontos com o controle crescente -> tabela de passo uniforme.
Curve resample(const std::vector<Point>& points, double low, double high)
{
    Curve curve;
    curve.low = low;
    curve.scale = (Curve::kPoints - 1) / (high - low);
    std::size_t k = 0;
    for (int i = 0; i < Curve::kPoints; ++i)
    {
        const double x = low + i / curve.scale;
        while (k + 2 < points.size() && points[k + 1].control < x) ++k;
        const Point &a = points[k], &b = points[k + 1];
        const double t = std::clamp((x - a.control) / std::max(b.control - a.control, 1e-12), 0.0, 1.0);
        curve.plate.push_back(static_cast<float>(std::lerp(a.plate, b.plate, t)));
        curve.current.push_back(static_cast<float>(std::lerp(a.amps, b.amps, t)));
    }
    return curve;
}

// Estágio comum. Varre Vgk e resolve a corrente. Com capacitor de cátodo, Vk
// fica no repouso dentro da curva; sem ele, Vk segue a corrente e o controle
// vira a tensão da grade. tail é a parte do resistor de cátodo que fica fora
// do capacitor.
Curve commonCathode(double supply, double cathodeResistor, bool bypassed,
                    double plateResistor = kPlateResistor, double tail = 0.0)
{
    const auto amps = [&](double gridCathode, double fixedCathode, double resistor) {
        return root(0.0, supply / plateResistor, [&](double i) {
            return i - anode(supply - fixedCathode - i * (plateResistor + resistor), gridCathode);
        });
    };
    const double total = cathodeResistor + tail;
    const double rest = root(0.0, 20.0, [&](double vk) { return vk - total * amps(-vk, 0.0, total); });
    // Capacitor grande em parte do resistor: essa parte segura a tensão.
    const double held = tail > 0.0 ? rest * cathodeResistor / total : 0.0;
    std::vector<Point> points;
    double limit = 0.0;
    for (double vgk = -14.0; vgk < 3.0; vgk += 0.01)
    {
        const double moving = tail > 0.0 ? tail : cathodeResistor;
        const double i = bypassed ? amps(vgk, rest, 0.0) : amps(vgk, held, moving);
        const double control = bypassed ? vgk : vgk + held + i * moving;
        if (vgk <= kGridStart) limit = control;
        points.push_back({control, supply - i * plateResistor, i});
    }
    Curve curve = resample(points, points.front().control, points.back().control);
    curve.cathodeVolts = rest;
    curve.gridLimit = limit;
    return curve;
}

// Segundo estágio ligado direto ao seguidor de cátodo. Varre a tensão de
// placa: o seguidor limita em cima (puxa corrente de grade) e embaixo (o
// EQ pede mais corrente do que o resistor do cátodo deixa passar). toneLoad é
// a carga do EQ em AC.
Curve withFollower(double supply, double cathodeResistor, bool bypassed,
                   double followerResistor = 100e3, double toneLoad = 56e3)
{
    const auto gridAmps = [](double vgk) {
        const double over = std::max(0.0, vgk - kGridStart);
        return kGridSlope * over * over;
    };
    const auto follower = [&](double plate, double restVolts, double load) {
        return root(0.0, supply, [&](double vk) {
            return vk / followerResistor + (load > 0.0 ? (vk - restVolts) / load : 0.0)
                - anode(supply - vk, plate - vk) - gridAmps(plate - vk);
        });
    };
    const auto solve = [&](double fixedCathode, double restVolts, double load) {
        std::vector<Point> points;
        // De quase sem corrente até a placa no chão: o controle cresce.
        for (double plate = supply - 0.02; plate > 8.0; plate -= 0.2)
        {
            const double vk = follower(plate, restVolts, load);
            const double amps = (supply - plate) / kPlateResistor - gridAmps(plate - vk);
            if (amps <= 0.0) continue;
            const double cathode = fixedCathode >= 0.0 ? fixedCathode : amps * cathodeResistor;
            const double vgk = root(-14.0, 6.0, [&](double g) { return anode(plate - cathode, g) - amps; });
            const double control = fixedCathode >= 0.0 ? vgk : vgk + cathode;
            if (points.empty() || control > points.back().control) points.push_back({control, vk, amps});
            if (vgk > 3.0) break;
        }
        return points;
    };
    const auto restOf = [](const std::vector<Point>& points) {
        std::size_t k = 0;
        while (k + 2 < points.size() && points[k + 1].control < 0.0) ++k;
        const double t = std::clamp(-points[k].control / (points[k + 1].control - points[k].control), 0.0, 1.0);
        return Point{0.0, std::lerp(points[k].plate, points[k + 1].plate, t),
                     std::lerp(points[k].amps, points[k + 1].amps, t)};
    };
    const Point rest = restOf(solve(-1.0, 0.0, 0.0));
    const double restCathode = rest.amps * cathodeResistor;
    const auto points = solve(bypassed ? restCathode : -1.0, rest.plate, toneLoad);
    Curve curve = resample(points, points.front().control, points.back().control);
    curve.cathodeVolts = restCathode;
    double plate = 0.0, amps = 0.0;
    curve.at(0.0, plate, amps);
    curve.gridLimit = bypassed ? kGridStart : kGridStart + amps * cathodeResistor;
    return curve;
}

// Resolvidas uma vez por processo, no domínio de controle.
struct Curves
{
    Curve plexiFirst = commonCathode(kPlexiFirst, 820.0, true);
    Curve plexiSecond = withFollower(kPlexiSecond, 820.0, true);
    Curve leadFirst = commonCathode(kLeadFirst, 2700.0, true);
    Curve leadCold = commonCathode(kLeadFirst, 10e3, false);
    Curve leadSecond = withFollower(kLeadSecond, 820.0, false);
    Curve majorFirst = commonCathode(kMajorFirst, 2700.0, true);
    Curve majorNormal = commonCathode(kMajorFirst, 820.0, true);
    // 470 ohms com 25 uF; o resto é 470 em paralelo com Presence e realimentação.
    Curve majorSecond = commonCathode(kMajorSecond, 470.0, false, kPlateResistor, 426.0);
    // As duas metades de V1 dividem 1,5k: cada uma vê o dobro.
    Curve chimeFirst = commonCathode(kChimeSupply, 3000.0, true, kChimePlateResistor);
    Curve chimeSecond = withFollower(kChimeSupply, 1500.0, true, 56e3, 100e3);
};

const Curves& curves()
{
    static const Curves all;
    return all;
}
}

void BritPreamp::Curve::at(double control, double& plateVolts, double& amps) const
{
    const double position = std::clamp((control - low) * scale, 0.0, static_cast<double>(kPoints - 1) - 1e-6);
    const auto index = static_cast<std::size_t>(position);
    // Em double: perto de 200 V, o arredondamento do float vira ruído depois do
    // ganho dos outros estágios, e sai diferente no WASM e no nativo.
    const double t = position - static_cast<double>(index);
    const auto between = [t](double from, double to) { return from + t * (to - from); };
    plateVolts = between(plate[index], plate[index + 1]);
    amps = between(current[index], current[index + 1]);
}

void BritPreamp::Stage::prepare(const Curve& shape, double resistance, double farads, double step)
{
    curve = &shape;
    cathodeResistance = resistance;
    cathodeStep = farads > 0.0 ? step / farads : 0.0;
    reset();
}

void BritPreamp::Stage::reset()
{
    // O repouso da própria tabela, para o silêncio continuar em zero.
    cathode = 0.0;
    double amps = 0.0;
    if (cathodeStep > 0.0)
        cathode = root(0.0, 20.0, [&](double vk) {
            curve->at(-vk, restPlate, amps);
            return vk - cathodeResistance * amps;
        });
    restCathode = cathode;
    curve->at(-cathode, restPlate, restAmps);
}

double BritPreamp::Stage::gridLimit() const
{
    return curve->gridLimit + cathode;
}

double BritPreamp::Stage::process(double grid)
{
    double plate = 0.0, amps = 0.0;
    curve->at(grid - cathode, plate, amps);
    // Em desvios do repouso: a sobra da busca acima não vira som no silêncio.
    if (cathodeStep > 0.0)
        cathode += cathodeStep * (amps - restAmps - (cathode - restCathode) / cathodeResistance);
    return plate - restPlate;
}

void BritPreamp::Network::prepare(const Values& circuit, double timeStep, double wiper)
{
    values = circuit;
    step = timeStep;
    sourceConductance = 1.0 / (values.source + step / values.coupling);
    setWiper(wiper);
    reset();
}

void BritPreamp::Network::reset()
{
    couplingVolts = 0.0;
    node.fill(0.0);
}

// Capacitores por Euler implícito: sempre estável, mesmo com a grade batendo.
void BritPreamp::Network::setWiper(double wiper)
{
    // 1 ohm liga dois nós que no circuito são um só.
    const auto link = [this](double resistance, double farads) {
        return (resistance > 0.0 ? 1.0 / resistance : 1.0) + farads / step;
    };
    const double ab = link(values.seriesR, values.seriesC);
    const double bw = values.pot > 0.0 ? link(std::max(1.0, values.pot * (1.0 - wiper)), values.bright) : 1.0;
    const double ground = values.pot > 0.0 ? 1.0 / std::max(1.0, values.pot * wiper) : 0.0;
    const double wg = link(values.mixR, values.mixC);
    // O volume do outro canal: um divisor com a resistência dele em série.
    const double leakResistance = values.leak + values.secondPot * wiper * (1.0 - wiper);
    const double leakConductance = values.leak > 0.0 ? 1.0 / leakResistance : 0.0;
    secondConductance = values.secondPot > 0.0 ? wiper * leakConductance : 0.0;
    const double leak = leakConductance + values.gridC / step;

    // Matriz tridiagonal; a inversa sai coluna por coluna.
    const std::array<double, 4> diagonal{sourceConductance + ab, ab + bw, bw + ground + wg, wg + leak};
    const std::array<double, 3> off{-ab, -bw, -wg};
    for (std::size_t column = 0; column < 4; ++column)
    {
        std::array<double, 4> d = diagonal, r{};
        r[column] = 1.0;
        for (std::size_t i = 1; i < 4; ++i)
        {
            const double factor = off[i - 1] / d[i - 1];
            d[i] -= factor * off[i - 1];
            r[i] -= factor * r[i - 1];
        }
        r[3] /= d[3];
        for (std::size_t i = 3; i-- > 0;) r[i] = (r[i] - off[i] * r[i + 1]) / d[i];
        for (std::size_t row = 0; row < 4; ++row) inverse[row][column] = r[row];
    }
}

double BritPreamp::Network::process(double sourceVolts, double gridLimit, double secondVolts)
{
    const double series = values.seriesC / step * (node[0] - node[1]);
    const double bright = values.bright / step * (node[1] - node[2]);
    const double mix = values.mixC / step * (node[2] - node[3]);
    const std::array<double, 4> source{sourceConductance * (sourceVolts - couplingVolts) + series,
                                       bright - series, mix - bright,
                                       values.gridC / step * node[3] - mix + secondConductance * secondVolts};
    for (std::size_t row = 0; row < 4; ++row)
        node[row] = inverse[row][0] * source[0] + inverse[row][1] * source[1]
            + inverse[row][2] * source[2] + inverse[row][3] * source[3];

    // Grade conduzindo: u + R*k*u^2 = excesso, com u = Vg - limite.
    const double excess = node[3] - gridLimit;
    if (excess > 0.0)
    {
        const double rk = inverse[3][3] * kGridSlope;
        const double u = 2.0 * excess / (1.0 + std::sqrt(1.0 + 4.0 * rk * excess));
        const double amps = kGridSlope * u * u;
        for (std::size_t row = 0; row < 4; ++row) node[row] -= inverse[row][3] * amps;
    }
    couplingVolts += step / values.coupling * sourceConductance * (sourceVolts - couplingVolts - node[0]);
    return node[3];
}

BritPreamp::BritPreamp()
{
    m_parameters.emplace_back("gain", "Gain", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("circuit", "Circuit", static_cast<float>(Plexi), static_cast<float>(Chime30),
                              static_cast<float>(Plexi));
    prepare(48000.0, 0);
}

const char* BritPreamp::name() const
{
    return "BritPreamp";
}

void BritPreamp::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0;
    m_wiper.prepare(m_sampleRate, kDefaultRampSeconds, Preamp::gainTaper(m_parameters[0].value()));
    reset();
}

int BritPreamp::circuitParameter() const
{
    return std::clamp(static_cast<int>(std::lround(m_parameters[1].value())),
                      static_cast<int>(Plexi), static_cast<int>(Chime30));
}

void BritPreamp::reset()
{
    m_circuit = circuitParameter();
    const double step = 1.0 / (m_sampleRate * m_oversampler.factor());
    const float wiper = Preamp::gainTaper(m_parameters[0].value());
    m_wiper.snapTo(wiper);
    m_currentWiper = wiper;

    const Curves& shape = curves();
    // Capacitâncias de grade: Miller com ~1,7 pF entre placa e grade. Na
    // entrada, os dois 68k ficam em paralelo; a High do 800 só tem um.
    m_inputStep = -std::expm1(-step / ((m_circuit == Lead800 ? 68e3 : 34e3) * 100e-12));
    if (m_circuit == Plexi)
    {
        m_first.prepare(shape.plexiFirst, 820.0, 0.68e-6, step);
        m_second.prepare(shape.plexiSecond, 820.0, 0.68e-6, step);
        m_gainNetwork.prepare({.source = 38e3, .coupling = 3.3e-9, .pot = kPot, .bright = 4.7e-9,
                               .mixR = 470e3, .mixC = 470e-12, .leak = 470e3, .gridC = 100e-12, .secondPot = kPot}, step, wiper);
        m_normal.prepare(shape.plexiFirst, 820.0, 330e-6, step);
        m_normalStep = step / (kPot * 22e-9);
    }
    else if (m_circuit == Major200)
    {
        m_first.prepare(shape.majorFirst, 2700.0, 0.68e-6, step);
        m_second.prepare(shape.majorSecond, 0.0, 0.0, step);
        m_gainNetwork.prepare({.source = 40e3, .coupling = 2.2e-9, .pot = kPot, .mixR = 470e3, .mixC = 500e-12,
                               .leak = 470e3, .gridC = 80e-12, .secondPot = kPot}, step, wiper);
        m_normal.prepare(shape.majorNormal, 820.0, 250e-6, step);
        m_normalStep = step / (kPot * 22e-9);
    }
    else if (m_circuit == Chime30)
    {
        m_first.prepare(shape.chimeFirst, 3000.0, 12.5e-6, step);
        m_second.prepare(shape.chimeSecond, 1500.0, 25e-6, step);
        m_gainNetwork.prepare({.source = 52e3, .coupling = 500e-12, .pot = 500e3, .bright = 100e-12,
                               .gridC = 100e-12}, step, wiper);
    }
    else
    {
        m_first.prepare(shape.leadFirst, 2700.0, 0.68e-6, step);
        m_cold.prepare(shape.leadCold, 10e3, 0.0, step);
        m_second.prepare(shape.leadSecond, 820.0, 0.0, step);
        m_gainNetwork.prepare({.source = 40e3, .coupling = 22e-9, .seriesR = 470e3, .seriesC = 470e-12,
                               .pot = kPot, .bright = 1e-9, .gridC = 20e-12}, step, wiper);
        m_coldNetwork.prepare({.source = 92e3, .coupling = 22e-9, .mixR = 470e3, .mixC = 470e-12,
                               .leak = 470e3, .gridC = 70e-12}, step, 1.0);
    }
    m_input = m_normalVolts = 0.0;
    m_oversampler.reset();
}

double BritPreamp::processSample(double input)
{
    m_input += m_inputStep * (input - m_input);
    // Grade de V1: o resistor de entrada segura o excesso.
    double grid = m_input;
    if (const double excess = grid - m_first.gridLimit(); excess > 0.0)
        grid -= excess - 2.0 * excess / (1.0 + std::sqrt(1.0 + 4.0 * 68e3 * kGridSlope * excess));
    double signal = m_first.process(grid);
    if (m_circuit == Lead800)
    {
        signal = m_cold.process(m_gainNetwork.process(signal, m_cold.gridLimit()));
        signal = m_second.process(m_coldNetwork.process(signal, m_second.gridLimit()));
    }
    else if (m_circuit == Chime30)
        signal = m_second.process(m_gainNetwork.process(signal, m_second.gridLimit()));
    else
    {
        const double normal = m_normal.process(grid) - m_normalVolts;
        m_normalVolts += m_normalStep * normal;
        signal = m_second.process(m_gainNetwork.process(signal, m_second.gridLimit(), normal));
    }
    return signal / kOutputVolts;
}

void BritPreamp::process(std::vector<float>& buffer)
{
    // Trocar de amp numa cadeia de mesma forma só muda o parâmetro. As curvas
    // já estão prontas, então isto não aloca.
    if (circuitParameter() != m_circuit) reset();
    m_wiper.setTarget(Preamp::gainTaper(m_parameters[0].value()));
    for (float& sample : buffer)
    {
        if (const float wiper = m_wiper.nextValue(); wiper != m_currentWiper)
        {
            m_currentWiper = wiper;
            m_gainNetwork.setWiper(wiper);
        }
        const float input = std::isfinite(sample) ? std::clamp(sample, -20.0f, 20.0f) : 0.0f;
        sample = m_oversampler.process(input, [this](float x) { return static_cast<float>(processSample(x)); });
    }
}
