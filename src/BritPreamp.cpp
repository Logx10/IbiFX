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

// Tweed: 150 V na placa e 2,5 V no cátodo anotados no desenho; V2 a 325 V.
constexpr double kTweedFirst = 302.0, kTweedSecond = 325.0;

// Saída dos canais Normal e Brilliant do Chime 30. Sem o Top Boost, a potência
// recebe direto o volume; os filtros descontam o ToneStack no meio do curso e
// foram ajustados por medição (docs/canais-amps.md).
constexpr double kNormalLevel = 36.0, kNormalLowHz = 300.0, kNormalLowDb = -3.6, kNormalMidHz = 330.0;
constexpr double kNormalMidDb = -6.2, kNormalMidQ = 0.52, kNormalHighHz = 5500.0, kNormalHighDb = 6.9;
constexpr double kBrilliantLevel = 25.0, kBrilliantLowHz = 150.0, kBrilliantLowDb = -1.0, kBrilliantMidHz = 850.0;
constexpr double kBrilliantMidDb = 2.0, kBrilliantMidQ = 0.5, kBrilliantHighHz = 3000.0, kBrilliantHighDb = 1.0;

// Voz do 200: menos grave e mais agudo antes de distorcer, e mais ganho. Voz do
// Tweed: médio-agudo na frente e menos médio-grave. Ajustadas por medição.
constexpr double kMajorInput = 2.6, kMajorOutput = 1.0;
constexpr double kMajorLowHz = 300.0, kMajorLowDb = -6.0, kMajorHighHz = 1500.0, kMajorHighDb = 8.5;
constexpr double kMajorBodyHz = 100.0, kMajorBodyDb = -4.0, kMajorAirHz = 6000.0, kMajorAirDb = 0.0;
constexpr double kTweedOutput = 1.0;
constexpr double kTweedMidHz = 1800.0, kTweedMidDb = 6.0, kTweedMidQ = 0.7;
constexpr double kTweedBodyHz = 400.0, kTweedBodyDb = -4.0, kTweedBodyQ = 0.5, kTweedAirHz = 5000.0, kTweedAirDb = -2.0;

// Voz do Chime 30: entrada mais baixa nos três canais e, no Top Boost, o médio
// cavado antes de V2. Voz do 45: o que sobra depois do circuito.
constexpr double kChimeInput = 0.65;
constexpr double kTopBoostMidHz = 900.0, kTopBoostMidDb = -8.0, kTopBoostMidQ = 0.4;
constexpr double kTopBoostHighHz = 3500.0, kTopBoostHighDb = 4.0;
// Voz 2 do Chime 30, para a potência com a carga do falante (PowerAmp, "load").
// O que a voz 1 fazia antes da distorção para imitar o falante saiu daqui, e o
// grave do Brilliant chega fraco à potência, como manda o capacitor de 500 pF.
constexpr double kLoadedTopBoostBright = 180e-12;  // 100 no desenho; medido, age como 180
constexpr double kLoadedTopBoostLevel = 0.769, kLoadedTopBoostMidHz = 1130.0, kLoadedTopBoostMidDb = -8.0;
constexpr double kLoadedTopBoostMidQ = 0.25, kLoadedTopBoostHighHz = 3600.0, kLoadedTopBoostHighDb = -6.5;
constexpr double kLoadedNormalLevel = 23.0, kLoadedNormalLowHz = 498.0, kLoadedNormalLowDb = -7.8, kLoadedNormalMidHz = 336.0;
constexpr double kLoadedNormalMidDb = 1.7, kLoadedNormalMidQ = 0.93, kLoadedNormalHighHz = 2790.0, kLoadedNormalHighDb = -4.2;
constexpr double kLoadedMix = 99e3;  // 220k em paralelo com 220k e 1M
constexpr double kLoadedBrilliantLevel = 53.5, kLoadedBrilliantLowHz = 500.0, kLoadedBrilliantLowDb = -4.5, kLoadedBrilliantMidHz = 618.0;
constexpr double kLoadedBrilliantMidDb = 1.7, kLoadedBrilliantMidQ = 0.58, kLoadedBrilliantHighHz = 2980.0, kLoadedBrilliantHighDb = -3.7;
// Voz 2 do Tweed e do 45, com a carga do falante. Realimentação negativa segura
// essa curva: aqui ela é um quinto da do Chime 30.
constexpr double kLoadedTweedInput = 0.435, kLoadedTweedOutput = 2.0, kLoadedTweedMidHz = 1730.0, kLoadedTweedMidDb = 6.0, kLoadedTweedMidQ = 0.4;
constexpr double kLoadedTweedLowHz = 90.0, kLoadedTweedLowDb = 4.8, kLoadedTweedBodyHz = 410.0, kLoadedTweedBodyDb = -4.1;
constexpr double kLoadedTweedBodyQ = 0.71, kLoadedTweedAirHz = 6800.0, kLoadedTweedAirDb = -10.0;
constexpr double kLoaded45Input = 0.5, kLoaded45Output = 6.0, kLoaded45MidHz = 1060.0, kLoaded45MidDb = 6.5, kLoaded45MidQ = 0.44;
constexpr double kLoaded45LowHz = 250.0, kLoaded45LowDb = 1.4, kLoaded45BodyHz = 400.0, kLoaded45BodyDb = 0.0, kLoaded45BodyQ = 0.6;
constexpr double kLoaded45AirHz = 6300.0, kLoaded45AirDb = -3.5;
constexpr double kLoaded45Bright = 0.0, kLoaded45BrightHz = 2000.0, kLoaded45BrightDb = 4.0, kLoaded45Normal = 2.0;
// Voz 2 do 200. Aqui a potência não leva a carga do falante: medida, a saída
// saturada da referência é plana. O Normal tem filtros só dele. No Bright, o
// agudo recua conforme o volume passa de kFirmOpenFrom: na referência, até o 3 o
// timbre não muda, e dali para cima o grave cresce mais que o agudo.
constexpr double kFirmInput = 1.1, kFirmOutput = 2.0;
constexpr double kFirmLowHz = 300.0, kFirmLowDb = -6.0, kFirmHighHz = 1500.0, kFirmHighDb = 8.5;
constexpr double kFirmBassHz = 80.0, kFirmBassDb = -9.5, kFirmMidHz = 970.0, kFirmMidDb = 4.3, kFirmMidQ = 0.83;
constexpr double kFirmAirHz = 6800.0, kFirmAirDb = 3.0;
constexpr double kFirmOpenFrom = 0.37, kFirmOpenHz = 700.0, kFirmOpenDb = -9.0, kFirmOpenGain = 1.9;
constexpr double kFirmNormalLowHz = 195.0, kFirmNormalLowDb = 5.8, kFirmNormalHighHz = 1290.0, kFirmNormalHighDb = 6.9;
constexpr double kBrit45Input = 1.2, kBrit45Output = 3.0;
constexpr double kBrit45MidHz = 1100.0, kBrit45MidDb = 3.5, kBrit45MidQ = 0.6, kBrit45AirHz = 3000.0, kBrit45AirDb = 0.0;

double anode(double plateCathode, double gridCathode)
{
    return IronheartTriodeStage::evaluate(plateCathode, gridCathode).amps;
}

// 12AY7: a mesma lei (Koren) com os parâmetros dela, mu de 44.
double lowMuAnode(double plateCathode, double gridCathode)
{
    if (plateCathode <= 0.0) return 0.0;
    const double x = 409.96 * (1.0 / 44.16 + gridCathode / std::sqrt(300.0 + plateCathode * plateCathode));
    const double effective = plateCathode / 409.96 * (std::max(x, 0.0) + std::log1p(std::exp(-std::fabs(x))));
    return 2.0 / 1192.4 * std::pow(effective, 1.113);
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

constexpr auto commonCathode = [](double supply, double resistor, bool bypassed,
                                  double plateResistor = kPlateResistor, double tail = 0.0) {
    return BritPreamp::commonCathode(supply, resistor, bypassed, plateResistor, tail);
};

constexpr auto withFollower = [](double supply, double resistor, bool bypassed,
                                 double followerResistor = 100e3, double toneLoad = 56e3) {
    return BritPreamp::withFollower(supply, resistor, bypassed, followerResistor, toneLoad);
};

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
    // Os dois triodos da 12AY7 dividem 820 ohms e 250 uF.
    Curve tweedFirst = BritPreamp::commonCathode(kTweedFirst, 1640.0, true, kPlateResistor, 0.0, true);
    Curve tweedSecond = withFollower(kTweedSecond, 820.0, false);
    Curve brit45First = commonCathode(kTweedFirst, 1640.0, true);
};

const Curves& curves()
{
    static const Curves all;
    return all;
}
}

// Segundo estágio ligado direto ao seguidor de cátodo. Varre a tensão de
// placa: o seguidor limita em cima (puxa corrente de grade) e embaixo (o
// EQ pede mais corrente do que o resistor do cátodo deixa passar). toneLoad é
// a carga do EQ em AC.
BritPreamp::Curve BritPreamp::withFollower(double supply, double cathodeResistor, bool bypassed,
                                           double followerResistor, double toneLoad, double plateResistor)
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
            const double amps = (supply - plate) / plateResistor - gridAmps(plate - vk);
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

// Estágio comum. Varre Vgk e resolve a corrente. Com capacitor de cátodo, Vk
// fica no repouso dentro da curva; sem ele, Vk segue a corrente e o controle
// vira a tensão da grade. tail é a parte do resistor de cátodo que fica fora
// do capacitor.
BritPreamp::Curve BritPreamp::commonCathode(double supply, double cathodeResistor, bool bypassed,
                                            double plateResistor, double tail, bool lowMu)
{
    const auto amps = [&](double gridCathode, double fixedCathode, double resistor) {
        return root(0.0, supply / plateResistor, [&](double i) {
            const double plate = supply - fixedCathode - i * (plateResistor + resistor);
            return i - (lowMu ? lowMuAnode(plate, gridCathode) : anode(plate, gridCathode));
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

void BritPreamp::Network::prepare(const Values& circuit, double timeStep, double wiper, double second)
{
    values = circuit;
    step = timeStep;
    sourceConductance = 1.0 / (values.source + step / values.coupling);
    setWiper(wiper, second);
    reset();
}

void BritPreamp::Network::reset()
{
    couplingVolts = 0.0;
    node.fill(0.0);
}

// Capacitores por Euler implícito: sempre estável, mesmo com a grade batendo.
void BritPreamp::Network::setWiper(double wiper, double second)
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
    const double leakResistance = values.leak + values.secondPot * second * (1.0 - second);
    const double leakConductance = values.leak > 0.0 ? 1.0 / leakResistance : 0.0;
    secondConductance = values.secondPot > 0.0 ? second * leakConductance : 0.0;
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
    m_parameters.emplace_back("circuit", "Circuit", static_cast<float>(Plexi), static_cast<float>(Brit45),
                              static_cast<float>(Plexi));
    m_parameters.emplace_back("channel", "Channel", static_cast<float>(Both), static_cast<float>(Normal),
                              static_cast<float>(Both));
    m_parameters.emplace_back("voice", "Voice", 0.0f, 2.0f, 0.0f);  // ausente em presets antigos: a voz de antes
    prepare(48000.0, 0);
}

const char* BritPreamp::name() const
{
    return "BritPreamp";
}

void BritPreamp::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0;
    for (SmoothedValue* wiper : {&m_wiper, &m_secondWiper})
        wiper->prepare(m_sampleRate, kDefaultRampSeconds, Preamp::gainTaper(m_parameters[0].value()));
    for (SmoothedValue& weight : m_weights) weight.prepare(m_sampleRate, kDefaultRampSeconds, 0.0f);
    m_normalLevel.prepare(m_sampleRate, kDefaultRampSeconds, 1.0f);
    reset();
}

int BritPreamp::circuitParameter() const
{
    return std::clamp(static_cast<int>(std::lround(m_parameters[1].value())),
                      static_cast<int>(Plexi), static_cast<int>(Brit45));
}

int BritPreamp::channelParameter() const
{
    return std::clamp(static_cast<int>(std::lround(m_parameters[2].value())), 0, 2);
}

int BritPreamp::voiceParameter() const
{
    // O 45 nasceu com a voz dele: não há preset antigo para preservar.
    const int voice = std::clamp(static_cast<int>(std::lround(m_parameters[3].value())), 0, 2);
    if (m_circuit == Brit45) return std::max(voice, 1);
    if (m_circuit == Chime30 || m_circuit == Tweed59) return voice;
    return m_circuit == Major200 ? voice : 0;
}

void BritPreamp::prepareVoice()
{
    m_voiceRevision = voiceParameter();
    m_voice = {};
    if (m_voiceRevision == 0) return;
    const double step = 1.0 / m_sampleRate;
    if (m_circuit == Major200 && m_voiceRevision == 2)
    {
        m_voice.input = kFirmInput;
        m_voice.output = kFirmOutput;
        m_voice.before[0].shelf(-1, kFirmLowHz, kFirmLowDb, step);
        m_voice.before[1].shelf(1, kFirmHighHz, kFirmHighDb, step);
        m_voice.after[0].shelf(-1, kFirmBassHz, kFirmBassDb, step);
        m_voice.after[1].bell(kFirmMidHz, kFirmMidDb, kFirmMidQ, step);
        m_voice.after[2].shelf(1, kFirmAirHz, kFirmAirDb, step);
        return;
    }
    if (m_circuit == Major200)
    {
        m_voice.input = kMajorInput;
        m_voice.output = kMajorOutput;
        m_voice.before[0].shelf(-1, kMajorLowHz, kMajorLowDb, step);
        m_voice.before[1].shelf(1, kMajorHighHz, kMajorHighDb, step);
        m_voice.after[0].shelf(-1, kMajorBodyHz, kMajorBodyDb, step);
        m_voice.after[1].shelf(1, kMajorAirHz, kMajorAirDb, step);
        return;
    }
    if (m_circuit == Chime30)
    {
        m_voice.input = kChimeInput;
        return;
    }
    if (m_voiceRevision == 2)
    {
        const bool tweed = m_circuit == Tweed59;
        m_voice.input = tweed ? kLoadedTweedInput : kLoaded45Input;
        m_voice.output = tweed ? kLoadedTweedOutput : kLoaded45Output;
        if (tweed)
        {
            m_voice.before[0].bell(kLoadedTweedMidHz, kLoadedTweedMidDb, kLoadedTweedMidQ, step);
            m_voice.after[0].shelf(-1, kLoadedTweedLowHz, kLoadedTweedLowDb, step);
            m_voice.after[1].bell(kLoadedTweedBodyHz, kLoadedTweedBodyDb, kLoadedTweedBodyQ, step);
            m_voice.after[2].shelf(1, kLoadedTweedAirHz, kLoadedTweedAirDb, step);
            return;
        }
        m_voice.before[0].bell(kLoaded45MidHz, kLoaded45MidDb, kLoaded45MidQ, step);
        m_voice.after[0].shelf(-1, kLoaded45LowHz, kLoaded45LowDb, step);
        m_voice.after[1].bell(kLoaded45BodyHz, kLoaded45BodyDb, kLoaded45BodyQ, step);
        m_voice.after[2].shelf(1, kLoaded45AirHz, kLoaded45AirDb, step);
        return;
    }
    if (m_circuit == Brit45)
    {
        m_voice.input = kBrit45Input;
        m_voice.output = kBrit45Output;
        m_voice.before[0].bell(kBrit45MidHz, kBrit45MidDb, kBrit45MidQ, step);
        m_voice.before[1].shelf(1, kBrit45AirHz, kBrit45AirDb, step);
        return;
    }
    m_voice.output = kTweedOutput;
    m_voice.before[0].bell(kTweedMidHz, kTweedMidDb, kTweedMidQ, step);
    m_voice.after[0].bell(kTweedBodyHz, kTweedBodyDb, kTweedBodyQ, step);
    m_voice.after[1].shelf(1, kTweedAirHz, kTweedAirDb, step);
}

// Os destinos dos dois volumes e dos canais do Chime 30. No Plexi, no 200 e no
// Tweed, trocar de canal é girar um volume até o zero: não precisa de fade.
void BritPreamp::setWipers()
{
    const float wiper = Preamp::gainTaper(m_parameters[0].value());
    const int channel = channelParameter();
    const bool two = m_circuit == Plexi || m_circuit == Major200 || m_circuit == Tweed59 || m_circuit == Brit45;
    m_wiper.setTarget(two && channel == Normal ? 0.0f : wiper);
    m_secondWiper.setTarget(two && channel == Bright ? 0.0f : wiper);
    m_normalLevel.setTarget(m_circuit == Brit45 && m_voiceRevision == 2 && channel == Normal ? static_cast<float>(kLoaded45Normal) : 1.0f);
    for (std::size_t k = 0; k < m_weights.size(); ++k)
        m_weights[k].setTarget(static_cast<int>(k) == (m_circuit == Chime30 ? channel : 0) ? 1.0f : 0.0f);
}

void BritPreamp::reset()
{
    m_circuit = circuitParameter();
    const double step = 1.0 / (m_sampleRate * m_oversampler.factor());
    prepareVoice();
    setWipers();
    m_wiper.snapTo(m_wiper.target());
    m_secondWiper.snapTo(m_secondWiper.target());
    m_normalLevel.snapTo(m_normalLevel.target());
    m_currentNormalLevel = m_normalLevel.target();
    m_brightShaped = m_openShaped = false;
    const float wiper = m_currentWiper = m_wiper.target();
    const float second = m_currentSecond = m_secondWiper.target();
    for (std::size_t k = 0; k < m_weights.size(); ++k)
    {
        m_currentWeights[k] = m_weights[k].target();
        m_weights[k].snapTo(m_currentWeights[k]);
    }

    const Curves& shape = curves();
    // Capacitâncias de grade: Miller com ~1,7 pF entre placa e grade. Na
    // entrada, os dois 68k ficam em paralelo; a High do 800 só tem um.
    m_inputStep = -std::expm1(-step / ((m_circuit == Lead800 ? 68e3 : 34e3) * 100e-12));
    if (m_circuit == Plexi)
    {
        m_first.prepare(shape.plexiFirst, 820.0, 0.68e-6, step);
        m_second.prepare(shape.plexiSecond, 820.0, 0.68e-6, step);
        m_gainNetwork.prepare({.source = 38e3, .coupling = 3.3e-9, .pot = kPot, .bright = 4.7e-9,
                               .mixR = 470e3, .mixC = 470e-12, .leak = 470e3, .gridC = 100e-12, .secondPot = kPot}, step, wiper, second);
        m_normal.prepare(shape.plexiFirst, 820.0, 330e-6, step);
        m_normalStep = step / (kPot * 22e-9);
    }
    else if (m_circuit == Major200)
    {
        m_first.prepare(shape.majorFirst, 2700.0, 0.68e-6, step);
        m_second.prepare(shape.majorSecond, 0.0, 0.0, step);
        m_gainNetwork.prepare({.source = 40e3, .coupling = 2.2e-9, .pot = kPot, .mixR = 470e3, .mixC = 500e-12,
                               .leak = 470e3, .gridC = 80e-12, .secondPot = kPot}, step, wiper, second);
        m_normal.prepare(shape.majorNormal, 820.0, 250e-6, step);
        m_openShaped = m_voiceRevision == 2;
        if (m_openShaped)
        {
            m_brightVoice.shelf(1, kFirmOpenHz, kFirmOpenDb, step);
            m_normalVoice[0].shelf(-1, kFirmNormalLowHz, kFirmNormalLowDb, step);
            m_normalVoice[1].shelf(1, kFirmNormalHighHz, kFirmNormalHighDb, step);
        }
        m_normalStep = step / (kPot * 22e-9);
    }
    else if (m_circuit == Chime30)
    {
        m_first.prepare(shape.chimeFirst, 3000.0, 12.5e-6, step);
        m_second.prepare(shape.chimeSecond, 1500.0, 25e-6, step);
        m_gainNetwork.prepare({.source = 52e3, .coupling = 500e-12, .pot = 500e3, .bright = 100e-12,
                               .gridC = 100e-12}, step, wiper);
        // 220k somam os canais na entrada do inversor.
        m_plain[0].volume.prepare({.source = 52e3, .coupling = 47e-9, .pot = 500e3, .mixR = 220e3, .leak = 1e6,
                                   .gridC = 30e-12}, step, wiper);
        m_plain[1].volume.prepare({.source = 52e3, .coupling = 500e-12, .pot = 500e3, .bright = 100e-12,
                                   .mixR = 220e3, .leak = 1e6, .gridC = 30e-12}, step, wiper);
        m_topBoostVoice = {};
        m_topBoostLevel = m_voiceRevision == 2 ? kLoadedTopBoostLevel : 1.0;
        if (m_voiceRevision == 2)
        {
            m_gainNetwork.prepare({.source = 52e3, .coupling = 500e-12, .pot = 500e3, .bright = kLoadedTopBoostBright,
                                   .gridC = 100e-12}, step, wiper);
            m_topBoostVoice[0].bell(kLoadedTopBoostMidHz, kLoadedTopBoostMidDb, kLoadedTopBoostMidQ, step);
            m_topBoostVoice[1].shelf(1, kLoadedTopBoostHighHz, kLoadedTopBoostHighDb, step);
            m_plain[0].level = kLoadedNormalLevel;
            m_plain[0].voice[0].shelf(-1, kLoadedNormalLowHz, kLoadedNormalLowDb, step);
            m_plain[0].voice[1].bell(kLoadedNormalMidHz, kLoadedNormalMidDb, kLoadedNormalMidQ, step);
            m_plain[0].voice[2].shelf(1, kLoadedNormalHighHz, kLoadedNormalHighDb, step);
            // Sem o Top Boost não há capacitor de brilho no volume, e os 220k dos
            // outros dois canais vão a terra pelos volumes fechados: com o Gain
            // aberto, essa carga corta mais o grave.
            m_plain[1].volume.prepare({.source = 52e3, .coupling = 500e-12, .pot = 500e3, .mixR = 220e3, .leak = kLoadedMix,
                                       .gridC = 30e-12}, step, wiper);
            m_plain[1].level = kLoadedBrilliantLevel;
            m_plain[1].voice[0].shelf(-1, kLoadedBrilliantLowHz, kLoadedBrilliantLowDb, step);
            m_plain[1].voice[1].bell(kLoadedBrilliantMidHz, kLoadedBrilliantMidDb, kLoadedBrilliantMidQ, step);
            m_plain[1].voice[2].shelf(1, kLoadedBrilliantHighHz, kLoadedBrilliantHighDb, step);
        }
        else
        {
            if (m_voiceRevision == 1)
            {
                m_topBoostVoice[0].bell(kTopBoostMidHz, kTopBoostMidDb, kTopBoostMidQ, step);
                m_topBoostVoice[1].shelf(1, kTopBoostHighHz, kTopBoostHighDb, step);
            }
            m_plain[0].level = kNormalLevel;
            m_plain[0].voice[0].shelf(-1, kNormalLowHz, kNormalLowDb, step);
            m_plain[0].voice[1].bell(kNormalMidHz, kNormalMidDb, kNormalMidQ, step);
            m_plain[0].voice[2].shelf(1, kNormalHighHz, kNormalHighDb, step);
            m_plain[1].level = kBrilliantLevel;
            m_plain[1].voice[0].shelf(-1, kBrilliantLowHz, kBrilliantLowDb, step);
            m_plain[1].voice[1].bell(kBrilliantMidHz, kBrilliantMidDb, kBrilliantMidQ, step);
            m_plain[1].voice[2].shelf(1, kBrilliantHighHz, kBrilliantHighDb, step);
        }
    }
    else if (m_circuit == Tweed59 || m_circuit == Brit45)
    {
        const Curve& first = m_circuit == Brit45 ? shape.brit45First : shape.tweedFirst;
        const double source = m_circuit == Brit45 ? 38e3 : 20e3;
        m_first.prepare(first, 1640.0, 125e-6, step);
        m_second.prepare(shape.tweedSecond, 820.0, 0.0, step);
        m_brightShaped = m_circuit == Brit45 && m_voiceRevision == 2;
        if (m_brightShaped) m_brightVoice.shelf(1, kLoaded45BrightHz, kLoaded45BrightDb, step);
        m_gainNetwork.prepare({.source = source, .coupling = 20e-9, .pot = kPot, .bright = m_brightShaped ? kLoaded45Bright : 100e-12, .mixR = 270e3,
                               .leak = 270e3, .gridC = 70e-12, .secondPot = kPot}, step, wiper, second);
        m_normal.prepare(first, 1640.0, 125e-6, step);
        m_normalStep = step / (kPot * 20e-9);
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

// Um canal parado guarda as tensões de quando foi desligado: volta do repouso.
void BritPreamp::wakeChannel(std::size_t index)
{
    if (index == 0)
    {
        m_gainNetwork.reset();
        m_second.reset();
        for (auto& filter : m_topBoostVoice) filter.reset();
        return;
    }
    m_plain[index - 1].volume.reset();
    for (auto& filter : m_plain[index - 1].voice) filter.reset();
}

// Só o canal escolhido é calculado; na troca, os dois por 20 ms.
double BritPreamp::chimeSample(double plate)
{
    double mix = 0.0;
    if (m_currentWeights[0] > 0.0f)
    {
        const double shaped = m_voiceRevision > 0 ? m_topBoostLevel * m_topBoostVoice[1].process(m_topBoostVoice[0].process(plate)) : plate;
        mix = m_currentWeights[0] * m_second.process(m_gainNetwork.process(shaped, m_second.gridLimit()));
    }
    for (std::size_t k = 0; k < m_plain.size(); ++k)
    {
        if (m_currentWeights[k + 1] <= 0.0f) continue;
        PlainChannel& channel = m_plain[k];
        // Sinal trocado: sem V2, a fase sairia ao contrário do Top Boost.
        // A grade do inversor fica dezenas de volts abaixo do cátodo: não conduz aqui.
        double signal = -channel.level * channel.volume.process(plate, 1e6);
        for (auto& filter : channel.voice) signal = filter.process(signal);
        mix += m_currentWeights[k + 1] * signal;
    }
    return mix;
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
        signal = chimeSample(signal);
    else
    {
        double normal = m_normal.process(grid) - m_normalVolts;
        m_normalVolts += m_normalStep * normal;
        if (m_openShaped)
        {
            const double open = std::max(0.0, (m_currentWiper - kFirmOpenFrom) / (1.0 - kFirmOpenFrom));
            signal += open * (kFirmOpenGain * m_brightVoice.process(signal) - signal);
            normal = m_normalVoice[1].process(m_normalVoice[0].process(normal));
        }
        if (m_brightShaped) signal = m_brightVoice.process(signal);
        signal = m_second.process(m_gainNetwork.process(signal, m_second.gridLimit(), m_currentNormalLevel * normal));
    }
    return signal / kOutputVolts;
}

void BritPreamp::process(std::vector<float>& buffer)
{
    // Trocar de amp numa cadeia de mesma forma só muda o parâmetro. As curvas
    // já estão prontas, então isto não aloca.
    if (circuitParameter() != m_circuit || voiceParameter() != m_voiceRevision) reset();
    setWipers();
    for (float& sample : buffer)
    {
        const float wiper = m_wiper.nextValue(), second = m_secondWiper.nextValue();
        m_currentNormalLevel = m_normalLevel.nextValue();
        if (wiper != m_currentWiper || second != m_currentSecond)
        {
            m_currentWiper = wiper;
            m_currentSecond = second;
            m_gainNetwork.setWiper(wiper, second);
            if (m_circuit == Chime30)
                for (auto& channel : m_plain) channel.volume.setWiper(wiper);
        }
        for (std::size_t k = 0; k < m_weights.size(); ++k)
        {
            const float before = m_currentWeights[k];
            m_currentWeights[k] = m_weights[k].nextValue();
            if (before <= 0.0f && m_currentWeights[k] > 0.0f) wakeChannel(k);
        }
        float input = std::isfinite(sample) ? std::clamp(sample, -20.0f, 20.0f) : 0.0f;
        if (m_voiceRevision > 0)
            input = static_cast<float>(m_voice.input * m_voice.before[1].process(m_voice.before[0].process(input)));
        sample = m_oversampler.process(input, [this](float x) { return static_cast<float>(processSample(x)); });
        if (m_voiceRevision > 0)
        {
            double shaped = m_voice.after[1].process(m_voice.after[0].process(sample));
            if (m_voiceRevision == 2) shaped = m_voice.after[2].process(shaped);
            sample = static_cast<float>(m_voice.output * shaped);
        }
    }
}
