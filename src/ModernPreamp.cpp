#include "ModernPreamp.h"

#include <algorithm>
#include <cmath>

#include "Preamp.h"

namespace
{
using Curve = BritPreamp::Curve;

// Volts da entrada em 1,0 e volts do último estágio que valem 1,0 na saída.
constexpr double kInputVolts = 0.5, kOutputVolts = 40.0;

// Tensões anotadas no esquema.
constexpr double kFirstSupply = 413.0, kSecondSupply = 394.0, kLastSupply = 435.0;

constexpr double kGainPot = 250e3, kCleanToneLoss = 0.1, kGainBright = 500e-12, kCleanBright = 120e-12;
constexpr double kGridSlope = 2.5e-4;  // corrente de grade, como no BritPreamp
// Grave tirado antes da distorção de Vintage e Modern; os filtros de saída já
// contam com ele. Sem isso a nota grave segue saturada enquanto morre, e o fim
// soa rasgado. Ajustado por medição (docs/canais-amps.md).
constexpr double kBassHz = 180.0, kBassDb = -4.0;
constexpr double kPi = 3.14159265358979323846;
constexpr double kFadeSeconds = 0.01;

// O que vem depois do pré e muda com o canal: EQ, filtro de agudo e
// realimentação da potência com a caixa. Ajustado por medição.
struct Voice
{
    double level, topHz;
    double lowHz, lowDb;    // prateleira de graves
    double midHz, midDb, midQ;
    double highHz, highDb;  // prateleira de agudos
};
const std::array<Voice, 3> kVoices{{
    {3.4, 8900.0, 250.0, -1.1, 806.0, -9.0, 0.43, 6000.0, -9.7},
    {1.98, 5800.0, 82.0, -9.0, 484.0, -12.0, 0.58, 1500.0, -3.3},
    {3.2, 7000.0, 98.0, -9.0, 417.0, -12.0, 0.65, 6000.0, -11.3}}};  // Clean, Vintage, Modern

struct Curves
{
    Curve first = BritPreamp::commonCathode(kFirstSupply, 1800.0, true, 220e3);
    Curve second = BritPreamp::commonCathode(kSecondSupply, 1800.0, true, 100e3);
    Curve cold = BritPreamp::commonCathode(kSecondSupply, 39e3, false, 100e3);
    Curve last = BritPreamp::withFollower(kLastSupply, 1800.0, true, 100e3, 56e3, 220e3);
    Curve clean = BritPreamp::commonCathode(kSecondSupply, 1500.0, false, 100e3);
};

const Curves& curves()
{
    static const Curves all;
    return all;
}

}

void ModernPreamp::Path::prepare(Channel selected, double step, double wiper)
{
    channel = selected;
    const Curves& shape = curves();
    first.prepare(shape.first, 1800.0, 1e-6, step);
    // gridC: capacitor do esquema mais Miller, com ~1,7 pF entre placa e grade.
    if (channel == Clean)
    {
        second.prepare(shape.second, 1800.0, 16e-6, step);
        last.prepare(shape.clean, 1500.0, 0.0, step);
        gain.prepare({.source = 100e3, .coupling = 100e-9, .pot = 1e6, .bright = kCleanBright, .gridC = 120e-12},
                     step, wiper);
        lastInput.prepare({.source = 38e3, .coupling = 47e-9, .seriesR = 3.3e6, .seriesC = 39e-12, .pot = 330e3,
                           .gridC = 107e-12}, step, 1.0);
    }
    else
    {
        second.prepare(shape.second, 1800.0, 1e-6, step);
        cold.prepare(shape.cold, 39e3, 0.0, step);
        last.prepare(shape.last, 1800.0, 1e-6, step);
        gain.prepare({.source = 52e3, .coupling = 20e-9, .seriesR = 519e3, .seriesC = 2.082e-9, .pot = kGainPot,
                      .bright = kGainBright, .mixR = 475e3, .gridC = 120e-12}, step, wiper);
        coldInput.prepare({.source = 38e3, .coupling = 20e-9, .mixR = 475e3, .leak = 1e6, .gridC = 15e-12}, step, 1.0);
        lastInput.prepare({.source = 97e3, .coupling = 20e-9, .pot = 330e3, .mixR = 220e3, .gridC = 120e-12},
                          step, 1.0);
    }
    inputStep = -std::expm1(-step / (68e3 * 100e-12));
    coldStep = -std::expm1(-step / (75e3 * 1e-9));  // 1 nF na placa de V2B

    const Voice& tone = kVoices[static_cast<std::size_t>(channel)];
    level = tone.level / kOutputVolts;
    topStep = -std::expm1(-2.0 * kPi * tone.topHz * step);
    bass.shelf(-1, kBassHz, kBassDb, step);
    voice = {};
    voice[0].shelf(-1, tone.lowHz, tone.lowDb, step);
    voice[1].bell(tone.midHz, tone.midDb, tone.midQ, step);
    voice[2].shelf(1, tone.highHz, tone.highDb, step);
    input = coldPlate = top = 0.0;
}

double ModernPreamp::Path::process(double volts)
{
    input += inputStep * (volts * kInputVolts - input);
    double grid = input;
    if (const double excess = grid - first.gridLimit(); excess > 0.0)
        grid -= excess - 2.0 * excess / (1.0 + std::sqrt(1.0 + 4.0 * 68e3 * kGridSlope * excess));
    double signal = first.process(grid);
    if (channel == Clean)
    {
        // O EQ do Clean fica entre V1A e o Gain: os filtros também.
        for (auto& filter : voice) signal = filter.process(signal);
        signal *= kCleanToneLoss;
        signal = second.process(gain.process(signal, second.gridLimit()));
        signal = last.process(lastInput.process(signal, last.gridLimit())) * level;
        top += topStep * (signal - top);
        return top;
    }
    signal = second.process(gain.process(bass.process(signal), second.gridLimit()));
    signal = cold.process(coldInput.process(signal, cold.gridLimit()));
    coldPlate += coldStep * (signal - coldPlate);
    // Sinal trocado: com uma válvula a mais que o Clean, a fase sairia ao
    // contrário dele e do Brit 800, e cancelaria na troca de canal e na mistura
    // de dois amps.
    signal = -last.process(lastInput.process(coldPlate, last.gridLimit())) * level;
    top += topStep * (signal - top);
    signal = top;
    for (auto& filter : voice) signal = filter.process(signal);
    return signal;
}

ModernPreamp::ModernPreamp()
{
    m_parameters.emplace_back("gain", "Gain", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("channel", "Channel", static_cast<float>(Clean), static_cast<float>(Modern),
                              static_cast<float>(Modern));
    prepare(48000.0, 0);
}

const char* ModernPreamp::name() const
{
    return "ModernPreamp";
}

ModernPreamp::Channel ModernPreamp::channelParameter() const
{
    return static_cast<Channel>(std::clamp(static_cast<int>(std::lround(m_parameters[1].value())),
                                           static_cast<int>(Clean), static_cast<int>(Modern)));
}

void ModernPreamp::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0;
    m_wiper.prepare(m_sampleRate, kDefaultRampSeconds, Preamp::gainTaper(m_parameters[0].value()));
    m_fadeLength = std::max(1, static_cast<int>(kFadeSeconds * m_sampleRate));
    reset();
}

void ModernPreamp::reset()
{
    m_currentWiper = Preamp::gainTaper(m_parameters[0].value());
    m_wiper.snapTo(m_currentWiper);
    m_active = 0;
    m_fadeLeft = 0;
    m_paths[0].prepare(channelParameter(), 1.0 / (m_sampleRate * m_oversampler.factor()), m_currentWiper);
    m_oversampler.reset();
}

void ModernPreamp::process(std::vector<float>& buffer)
{
    // Uma troca durante a transição espera ela acabar.
    if (const Channel channel = channelParameter(); m_fadeLeft == 0 && channel != m_paths[m_active].channel)
    {
        m_active = 1 - m_active;
        m_paths[m_active].prepare(channel, 1.0 / (m_sampleRate * m_oversampler.factor()), m_currentWiper);
        m_fadeLeft = m_fadeLength;
    }
    m_wiper.setTarget(Preamp::gainTaper(m_parameters[0].value()));
    for (float& sample : buffer)
    {
        if (const float wiper = m_wiper.nextValue(); wiper != m_currentWiper)
        {
            m_currentWiper = wiper;
            m_paths[m_active].gain.setWiper(wiper);
            if (m_fadeLeft > 0) m_paths[1 - m_active].gain.setWiper(wiper);
        }
        const float input = std::isfinite(sample) ? std::clamp(sample, -20.0f, 20.0f) : 0.0f;
        const double old = m_fadeLeft > 0 ? static_cast<double>(m_fadeLeft) / m_fadeLength : 0.0;
        sample = m_oversampler.process(input, [this, old](float x) {
            const double now = m_paths[m_active].process(x);
            return static_cast<float>(old > 0.0 ? now + old * (m_paths[1 - m_active].process(x) - now) : now);
        });
        if (m_fadeLeft > 0) --m_fadeLeft;
    }
}
