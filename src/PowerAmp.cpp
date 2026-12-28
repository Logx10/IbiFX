#include "PowerAmp.h"

#include <algorithm>
#include <cmath>

#include "OnePole.h"

namespace
{
// O tempo do nó lento da fonte — ver "DOIS CAPACITORES" no .h. O do
// reservatório é de cada receita (sagTime).
constexpr float kScreenSeconds = 0.12f;

// Presence: realce de agudos a partir de ~2,5 kHz, até 2x o agudo original
// somado de volta (~+9,5 dB lá em cima) com o knob no máximo. Ver o
// comentário no .h.
constexpr float kPresenceFrequency = 2500.0f;
constexpr float kPresenceMaxBoost = 2.0f;
constexpr float kPi = 3.14159265f;

// Quanto a tensão pode cair com Sag no máximo e a potência a pleno — ver
// "QUANTO CAI" no .h.
constexpr float kMaxSupplyDrop = 0.75f;

// Ver "CARGA DO FALANTE" no .h. A subida dos agudos inclui o que o High Cut de
// fábrica do Chime 30 (9 kHz) tira.
constexpr double kResonanceHz = 107.0, kResonanceDb = 9.3, kResonanceQ = 2.4;
constexpr double kCoilHz = 1550.0, kCoilDb = 4.9, kCoilTopHz = 5000.0, kCoilTopDb = 7.4;
}

PowerAmp::PowerAmp()
{
    m_parameters.emplace_back("drive", "Drive", 0.1f, 5.0f, 1.0f);
    m_parameters.emplace_back("sag", "Sag", 0.0f, 1.0f, 0.3f);

    // 0 = neutro: um PowerAmp sem presence soa exatamente como antes de ela
    // existir. Só os amplis que têm o knob de verdade (os Brit) ligam.
    m_parameters.emplace_back("presence", "Presence", 0.0f, 1.0f, 0.0f);
    // Zero mantém presets anteriores idênticos. Receitas novas podem
    // representar o acoplamento final que impede DC de chegar ao falante.
    m_parameters.emplace_back("coupling", "Output Coupling", 0.0f, 40.0f, 0.0f);
    m_parameters.emplace_back("sagLoad", "Sag Load", 0.5f, 10.0f, 1.4f);
    // Em ms. Não desce de 8: mais rápido que isso a fonte acompanharia cada
    // ciclo do grave e o sag viraria distorção.
    m_parameters.emplace_back("sagTime", "Sag Time", 8.0f, 200.0f, 25.0f);
    m_parameters.emplace_back("load", "Speaker Load", 0.0f, 1.0f, 0.0f);
}

void PowerAmp::prepareLoad()
{
    m_load = m_parameters[6].value();
    const double step = 1.0 / m_sampleRate;
    m_loadFilters[0].bell(kResonanceHz, m_load * kResonanceDb, kResonanceQ, step);
    m_loadFilters[1].shelf(1, kCoilHz, m_load * kCoilDb, step);
    m_loadFilters[2].shelf(1, kCoilTopHz, m_load * kCoilTopDb, step);
}

void PowerAmp::setPresence(float amount)
{
    m_parameters[2].setValue(amount);
}

float PowerAmp::presence() const
{
    return m_parameters[2].value();
}

void PowerAmp::setDrive(float newDrive)
{
    m_parameters[0].setValue(newDrive);
}

float PowerAmp::drive() const
{
    return m_parameters[0].value();
}

void PowerAmp::setSag(float amount)
{
    m_parameters[1].setValue(amount);
}

float PowerAmp::sag() const
{
    return m_parameters[1].value();
}

const char* PowerAmp::name() const
{
    return "PowerAmp";
}

void PowerAmp::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    m_driveRamp.prepare(m_sampleRate, kDefaultRampSeconds, drive());
    m_sagRamp.prepare(m_sampleRate, kDefaultRampSeconds, sag());
    m_presenceRamp.prepare(m_sampleRate, kDefaultRampSeconds, presence());
    prepareLoad();
}

void PowerAmp::reset()
{
    m_reservoirDemand = m_screenDemand = 0.0f;
    m_presenceLow = 0.0f;
    m_oversampler.reset();
    m_driveRamp.snapTo(drive());
    m_sagRamp.snapTo(sag());
    m_presenceRamp.snapTo(presence());
    m_dcX = m_dcY = 0.0f;
    prepareLoad();
}

void PowerAmp::process(std::vector<float>& buffer)
{
    if (m_parameters[6].value() != m_load) prepareLoad();
    m_driveRamp.setTarget(drive());
    m_sagRamp.setTarget(sag());
    m_presenceRamp.setTarget(presence());

    const float reservoirCoeff = onePoleCoefficient(m_parameters[5].value() / 1000.0f, m_sampleRate);
    const float screenCoeff = onePoleCoefficient(kScreenSeconds, m_sampleRate);
    const float sagLoad = m_parameters[4].value();

    const float presenceCoeff = onePoleCoefficient(1.0f / (2.0f * kPi * kPresenceFrequency), m_sampleRate);
    const float coupling = m_parameters[3].value();
    const float dcR = std::exp(-2.0f * kPi * coupling / static_cast<float>(m_sampleRate));
    const float dcG = 0.5f * (1.0f + dcR);

    for (float& sample : buffer)
    {
        const float driveValue = m_driveRamp.nextValue();
        const float sagValue = m_sagRamp.nextValue();
        const float presenceGain = m_presenceRamp.nextValue() * kPresenceMaxBoost;
        // Presence ANTES da curva: o agudo realçado também satura mais, como
        // num ampli em que a realimentação negativa foi aliviada nos agudos.
        // agudo = sinal - grave (passa-alta de um polo pela diferença).
        m_presenceLow += presenceCoeff * (sample - m_presenceLow);
        sample += presenceGain * (sample - m_presenceLow);

        // A tensão que a demanda das amostras anteriores deixou. 1 = repouso.
        // As duas demandas ficam entre 0 e 1, então supply nunca sai de
        // [1 - kMaxSupplyDrop, 1]: não há como a realimentação divergir.
        const float demand = 0.5f * (m_reservoirDemand + m_screenDemand);
        const float supply = 1.0f - kMaxSupplyDrop * sagValue * std::sqrt(sagValue) * demand;

        // Teto proporcional à tensão; ganho de sinal pequeno proporcional à
        // raiz dela (ver "COMO MODELAMOS ISSO" no .h).
        const float curveDrive = driveValue / std::sqrt(supply);

        // A tensão é lenta e fica na taxa do motor; só a curva roda
        // sobreamostrada.
        const auto curve = [curveDrive, supply](float x)
        { return supply * std::tanh(curveDrive * x); };

        sample = m_oversampler.process(sample, curve);

        // A corrente segue o que a potência ENTREGA, não o que recebe: um
        // amp tocando limpo e baixo quase não puxa a fonte.
        const float current = std::min(1.0f, sagLoad * std::fabs(sample));
        m_reservoirDemand += reservoirCoeff * (current - m_reservoirDemand);
        m_screenDemand += screenCoeff * (current - m_screenDemand);

        if (m_load > 0.0f)
        {
            double loaded = sample;
            for (auto& filter : m_loadFilters) loaded = filter.process(loaded);
            sample = static_cast<float>(loaded);
        }

        if (coupling > 0.0f)
        {
            const float blocked = dcG * (sample - m_dcX) + dcR * m_dcY;
            m_dcX = sample;
            m_dcY = blocked;
            sample = blocked;
        }
    }
}
