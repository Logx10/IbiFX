#include "ToneStack.h"

#include <cmath>

namespace
{
// Um jogo de componentes do circuito — R1 é o potenciômetro de treble, R2 o
// de bass, R3 o de mid, R4 é fixo (não é um controle).
struct CircuitComponents
{
    double c1, c2, c3;
    double r1, r2, r3, r4;
};

// Os três circuitos do parâmetro "circuit", na ordem do índice — valores de
// esquemático publicado, os mesmos do Duncan Tone Stack Calculator. Ver
// "OS COMPONENTES SÃO UM PARÂMETRO" em ToneStack.h para o caráter de cada
// um.
constexpr CircuitComponents kCircuits[] = {
    // 0: Fender '59 Bassman 5F6-A — os valores do artigo de Yeh & Smith.
    {0.25e-9, 20e-9, 20e-9, 250e3, 1e6, 25e3, 56e3},

    // 1: Marshall JCM800/plexi.
    {0.47e-9, 22e-9, 22e-9, 220e3, 1e6, 25e3, 33e3},

    // 2: Fender Blackface AB763 (Twin/Deluxe).
    {0.25e-9, 100e-9, 47e-9, 250e3, 250e3, 10e3, 100e3},
};

static_assert(AmpToneNetwork::Major == sizeof(kCircuits) / sizeof(kCircuits[0]));

// Curva de um pot logarítmico tipo "A": (b^x - 1)/(b - 1) com b = 81 dá 0
// no início, 1 no fim e 10% da resistência no meio do curso (81^0,5 = 9,
// 8/80 = 0,1) — a aproximação usual do audio taper. Ver o header.
constexpr double kAudioTaperBase = 81.0;

double bassTaper(double knobPosition)
{
    return (std::pow(kAudioTaperBase, knobPosition) - 1.0) / (kAudioTaperBase - 1.0);
}
}

ToneStack::ToneStack()
{
    m_parameters.emplace_back("bass", "Bass", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("mid", "Mid", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("treble", "Treble", 0.0f, 1.0f, 0.5f);

    // Guardado como float porque todo parâmetro é float (é o que o sistema
    // de presets serializa); updateCoefficients arredonda para o índice.
    // 0 = Bassman, o circuito que o módulo sempre teve — preset antigo soa
    // igual.
    m_parameters.emplace_back("circuit", "Circuit", 0.0f, AmpToneNetwork::Rectifier, 0.0f);
}

void ToneStack::setVoicing(bool deep, bool midShift, bool trebleShift)
{
    m_deep = deep;
    m_midShift = midShift;
    m_trebleShift = trebleShift;
}

void ToneStack::setCircuit(int circuitIndex)
{
    m_parameters[3].setValue(static_cast<float>(circuitIndex));
}

int ToneStack::circuit() const
{
    const float value = m_parameters[3].value();
    return std::isfinite(value) ? static_cast<int>(value + 0.5f) : 0;
}

void ToneStack::setBass(float amount)
{
    m_parameters[0].setValue(amount);
}

float ToneStack::bass() const
{
    return m_parameters[0].value();
}

void ToneStack::setMid(float amount)
{
    m_parameters[1].setValue(amount);
}

float ToneStack::mid() const
{
    return m_parameters[1].value();
}

void ToneStack::setTreble(float amount)
{
    m_parameters[2].setValue(amount);
}

float ToneStack::treble() const
{
    return m_parameters[2].value();
}

const char* ToneStack::name() const
{
    return "ToneStack";
}

void ToneStack::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 44100.0;
    m_activeCircuit = -1;
    selectCircuit();
}

void ToneStack::reset()
{
    m_activeCircuit = -1;
    selectCircuit();
}

void ToneStack::selectCircuit()
{
    const int selected = circuit();
    if (selected == m_activeCircuit) return;
    m_activeCircuit = selected;
    m_x1 = m_x2 = m_x3 = 0.0;
    m_y1 = m_y2 = m_y3 = 0.0;
    if (selected >= AmpToneNetwork::Major)
        m_ampNetwork.reset(m_sampleRate, selected, bass(), mid(), treble());
    else
        updateCoefficients();
}

// Reproduz a Eqn. 1 de Yeh & Smith, DAFx-06: análise nodal simbólica do
// circuito da Fig. 1, verificada pelos autores contra simulação SPICE.
// l = bass, m = mid, t = treble — os mesmos nomes do artigo, cada um de 0 a
// 1. Depois disso, a transformada bilinear (Eqn. 2, §2.3) converte de tempo
// contínuo (b1..b3, a1..a3) para os coeficientes digitais B0..B3, A0..A3.
void ToneStack::updateCoefficients()
{
    const std::array<double, 8> settings = {
        m_parameters[0].value(), m_parameters[1].value(), m_parameters[2].value(),
        static_cast<double>(m_activeCircuit), m_sampleRate,
        m_deep ? 1.0 : 0.0, m_midShift ? 1.0 : 0.0, m_trebleShift ? 1.0 : 0.0};
    if (m_coefficientsValid && settings == m_coefficientSettings)
        return;
    m_coefficientSettings = settings;
    m_coefficientsValid = true;

    // Bass passa pela curva do pot; mid e treble são lineares (header).
    const double l = bassTaper(settings[0]);
    const double m = settings[1];
    const double t = settings[2];

    // O jogo de componentes escolhido — arredondado e preso à faixa, porque
    // o parâmetro é um float que veio de preset ou de automação.
    CircuitComponents k = kCircuits[m_activeCircuit];
    // Aumentar C desloca a resposta para baixo. São aproximações dos pull
    // switches, sem valores de componentes medidos no hardware Laney.
    if (m_deep) k.c2 *= 2.0;
    if (m_midShift) k.c3 *= 2.0;
    if (m_trebleShift) k.c1 *= 2.0;

    // Produtos reaproveitados nas somas abaixo — nomeados como aparecem no
    // artigo (C1C2 = C1*C2, e assim por diante), para que cada linha de
    // b1..a3 abaixo possa ser comparada direto com a Eqn. 1 do artigo.
    const double c1c2 = k.c1 * k.c2;
    const double c1c3 = k.c1 * k.c3;
    const double c2c3 = k.c2 * k.c3;
    const double c1c2c3 = k.c1 * k.c2 * k.c3;
    const double r3sq = k.r3 * k.r3;

    const double b1 = t * k.c1 * k.r1
                     + m * k.c3 * k.r3
                     + l * (k.c1 * k.r2 + k.c2 * k.r2)
                     + (k.c1 * k.r3 + k.c2 * k.r3);

    const double b2 = t * (c1c2 * k.r1 * k.r4 + c1c3 * k.r1 * k.r4)
                     - m * m * (c1c3 * r3sq + c2c3 * r3sq)
                     + m * (c1c3 * k.r1 * k.r3 + c1c3 * r3sq + c2c3 * r3sq)
                     + l * (c1c2 * k.r1 * k.r2 + c1c2 * k.r2 * k.r4 + c1c3 * k.r2 * k.r4)
                     + l * m * (c1c3 * k.r2 * k.r3 + c2c3 * k.r2 * k.r3)
                     + (c1c2 * k.r1 * k.r3 + c1c2 * k.r3 * k.r4 + c1c3 * k.r3 * k.r4);

    const double b3 = l * m * (c1c2c3 * k.r1 * k.r2 * k.r3 + c1c2c3 * k.r2 * k.r3 * k.r4)
                     - m * m * (c1c2c3 * k.r1 * r3sq + c1c2c3 * r3sq * k.r4)
                     + m * (c1c2c3 * k.r1 * r3sq + c1c2c3 * r3sq * k.r4)
                     + t * c1c2c3 * k.r1 * k.r3 * k.r4
                     - t * m * c1c2c3 * k.r1 * k.r3 * k.r4
                     + t * l * c1c2c3 * k.r1 * k.r2 * k.r4;

    // a0 é sempre 1 — não depende de nenhum controle nem de componente.
    constexpr double a0 = 1.0;

    const double a1 = (k.c1 * k.r1 + k.c1 * k.r3 + k.c2 * k.r3 + k.c2 * k.r4 + k.c3 * k.r4)
                     + m * k.c3 * k.r3
                     + l * (k.c1 * k.r2 + k.c2 * k.r2);

    // Repare: nenhum termo de a1, a2, a3 tem "t" sozinho fora de m/l — é
    // exatamente a propriedade que o artigo aponta (treble não afeta os
    // polos do sistema, só os zeros no numerador b1..b3).
    const double a2 = m * (c1c3 * k.r1 * k.r3 - c2c3 * k.r3 * k.r4 + c1c3 * r3sq + c2c3 * r3sq)
                     + l * m * (c1c3 * k.r2 * k.r3 + c2c3 * k.r2 * k.r3)
                     - m * m * (c1c3 * r3sq + c2c3 * r3sq)
                     + l * (c1c2 * k.r2 * k.r4 + c1c2 * k.r1 * k.r2 + c1c3 * k.r2 * k.r4 + c2c3 * k.r2 * k.r4)
                     + (c1c2 * k.r1 * k.r4 + c1c3 * k.r1 * k.r4 + c1c2 * k.r3 * k.r4
                        + c1c2 * k.r1 * k.r3 + c1c3 * k.r3 * k.r4 + c2c3 * k.r3 * k.r4);

    const double a3 = l * m * (c1c2c3 * k.r1 * k.r2 * k.r3 + c1c2c3 * k.r2 * k.r3 * k.r4)
                     - m * m * (c1c2c3 * k.r1 * r3sq + c1c2c3 * r3sq * k.r4)
                     + m * (c1c2c3 * r3sq * k.r4 + c1c2c3 * k.r1 * r3sq - c1c2c3 * k.r1 * k.r3 * k.r4)
                     + l * c1c2c3 * k.r1 * k.r2 * k.r4
                     + c1c2c3 * k.r1 * k.r3 * k.r4;

    // Transformada bilinear: s = c(1 - z⁻¹)/(1 + z⁻¹), com c = 2/T.
    const double c = 2.0 * m_sampleRate;
    const double cSquared = c * c;
    const double cCubed = cSquared * c;

    m_b0 = -b1 * c - b2 * cSquared - b3 * cCubed;
    m_b1 = -b1 * c + b2 * cSquared + 3.0 * b3 * cCubed;
    m_b2 = b1 * c + b2 * cSquared - 3.0 * b3 * cCubed;
    m_b3 = b1 * c - b2 * cSquared + b3 * cCubed;

    m_a0 = -a0 - a1 * c - a2 * cSquared - a3 * cCubed;
    m_a1 = -3.0 * a0 - a1 * c + a2 * cSquared + 3.0 * a3 * cCubed;
    m_a2 = -3.0 * a0 + a1 * c + a2 * cSquared - 3.0 * a3 * cCubed;
    m_a3 = -a0 + a1 * c - a2 * cSquared + a3 * cCubed;
}

void ToneStack::process(std::vector<float>& buffer)
{
    selectCircuit();
    if (m_activeCircuit >= AmpToneNetwork::Major)
    {
        m_ampNetwork.setTargets(bass(), mid(), treble());
        for (float& sample : buffer) sample = m_ampNetwork.processSample(sample);
        return;
    }

    // Uma vez por bloco, não por amostra — ver a LIMITAÇÃO no comentário
    // do header.
    updateCoefficients();

    for (float& sample : buffer)
    {
        const double x0 = static_cast<double>(sample);

        const double y0 = (m_b0 * x0 + m_b1 * m_x1 + m_b2 * m_x2 + m_b3 * m_x3
                          - m_a1 * m_y1 - m_a2 * m_y2 - m_a3 * m_y3) / m_a0;

        m_x3 = m_x2;
        m_x2 = m_x1;
        m_x1 = x0;

        m_y3 = m_y2;
        m_y2 = m_y1;
        m_y1 = y0;

        sample = static_cast<float>(y0);
    }
}
