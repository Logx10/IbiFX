#include "SpringReverb.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
// Frequência de transição típica de um tanque de duas molas, onde termina o
// chirp de baixa frequência. K = fs / (2 fc) põe o primeiro pico do atraso
// de grupo da cascata nela.
constexpr double kTransitionHz = 4400.0;
// Coeficiente dos all-pass: positivo deixa o atraso de grupo crescer de DC
// até a transição (graves antes, agudos depois).
constexpr float kAllpass = 0.4f;
// Tempos de trânsito das duas molas, diferentes para não somar em fase.
constexpr std::array<double, 2> kTransitSeconds{0.0367, 0.0431};
// O transdutor de entrada de um tanque passa pouco grave.
constexpr double kInputHighPassHz = 120.0;
// Aproxima a energia do molhado à do Reverb anterior na frase DI.
constexpr float kWetGain = 0.275f;
}

SpringReverb::SpringReverb()
{
    m_parameters.emplace_back("decay", "Decay", 0.0f, 1.0f, 0.45f);
    m_parameters.emplace_back("damping", "Damping", 0.0f, 1.0f, 0.72f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.22f);
    prepare(48000.0, 0);
}

const char* SpringReverb::name() const
{
    return "SpringReverb";
}

double SpringReverb::rt60ForDecay(float decay)
{
    return 0.4 * std::pow(10.0, static_cast<double>(std::clamp(decay, 0.0f, 1.0f)));
}

void SpringReverb::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    m_stretch = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(m_sampleRate / (2.0 * kTransitionHz))));

    // Atraso de grupo médio de um estágio esticado: K amostras.
    const double cascadeSeconds = static_cast<double>(kStages * m_stretch) / m_sampleRate;
    for (std::size_t s = 0; s < m_springs.size(); ++s)
    {
        Spring& spring = m_springs[s];
        spring.delay.assign(static_cast<std::size_t>(kTransitSeconds[s] * m_sampleRate), 0.0f);
        for (Stage& stage : spring.stages) stage.buffer.assign(m_stretch, 0.0f);
        spring.loopSeconds = kTransitSeconds[s] + cascadeSeconds;
    }

    // Passa-baixa RBJ (Q = 0,707) um pouco abaixo da transição efetiva.
    const double fc = 0.9 * m_sampleRate / (2.0 * static_cast<double>(m_stretch));
    const double w0 = 2.0 * std::numbers::pi * fc / m_sampleRate;
    const double alpha = std::sin(w0) / std::numbers::sqrt2;
    const double cosine = std::cos(w0);
    const double a0 = 1.0 + alpha;
    m_b0 = (1.0 - cosine) / 2.0 / a0;
    m_b1 = (1.0 - cosine) / a0;
    m_b2 = m_b0;
    m_a1 = -2.0 * cosine / a0;
    m_a2 = (1.0 - alpha) / a0;

    m_inputHighPass = static_cast<float>(std::exp(-2.0 * std::numbers::pi * kInputHighPassHz / m_sampleRate));
    m_lastDecay = m_lastDamping = -1.0f;
    reset();
}

void SpringReverb::reset()
{
    for (Spring& spring : m_springs)
    {
        std::fill(spring.delay.begin(), spring.delay.end(), 0.0f);
        spring.position = 0;
        for (Stage& stage : spring.stages)
        {
            std::fill(stage.buffer.begin(), stage.buffer.end(), 0.0f);
            stage.position = 0;
        }
        spring.x1 = spring.x2 = spring.y1 = spring.y2 = 0.0;
        spring.damped = 0.0f;
    }
    m_highPassState = 0.0f;
    updateCoefficients();
}

void SpringReverb::updateCoefficients()
{
    const float decay = m_parameters[0].value();
    const float damping = m_parameters[1].value();
    if (decay == m_lastDecay && damping == m_lastDamping) return;
    m_lastDecay = decay;
    m_lastDamping = damping;

    const double rt60 = rt60ForDecay(decay);
    for (Spring& spring : m_springs)
        spring.feedback = static_cast<float>(std::pow(10.0, -3.0 * spring.loopSeconds / rt60));
    const double cutoff = 8000.0 * std::pow(0.15, static_cast<double>(std::clamp(damping, 0.0f, 1.0f)));
    m_dampingPole = static_cast<float>(std::exp(-2.0 * std::numbers::pi * cutoff / m_sampleRate));
}

void SpringReverb::process(std::vector<float>& buffer)
{
    updateCoefficients();
    const float mix = m_parameters[2].value();

    for (float& sample : buffer)
    {
        const float dry = sample;
        // Passa-alta de um polo: entrada menos o seu passa-baixa.
        m_highPassState = dry + m_inputHighPass * (m_highPassState - dry);
        const float input = dry - m_highPassState;

        float wet = 0.0f;
        for (std::size_t s = 0; s < m_springs.size(); ++s)
        {
            Spring& spring = m_springs[s];
            float v = spring.delay[spring.position];

            // All-pass esticado na forma canônica:
            //   w[n] = x[n] - a w[n-K];  y[n] = a w[n] + w[n-K].
            for (Stage& stage : spring.stages)
            {
                const float old = stage.buffer[stage.position];
                const float w = v - kAllpass * old;
                stage.buffer[stage.position] = w;
                if (++stage.position == stage.buffer.size()) stage.position = 0;
                v = kAllpass * w + old;
            }

            const double low = m_b0 * v + m_b1 * spring.x1 + m_b2 * spring.x2 - m_a1 * spring.y1 - m_a2 * spring.y2;
            spring.x2 = spring.x1;
            spring.x1 = v;
            spring.y2 = spring.y1;
            spring.y1 = low;
            const auto out = static_cast<float>(low);
            spring.damped = out + m_dampingPole * (spring.damped - out);

            spring.delay[spring.position] = input + spring.feedback * spring.damped;
            if (++spring.position == spring.delay.size()) spring.position = 0;
            wet += s == 0 ? out : -out;
        }
        sample = dry * (1.0f - mix) + kWetGain * wet * mix;
    }
}
