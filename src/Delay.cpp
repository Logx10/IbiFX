#include "Delay.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace
{
// Índices do buffer circular são calculados com sinal e só depois convertidos.
// Com std::size_t, a subtração writePosition - delaySamples não fica negativa:
// ela dá a volta e vira um número gigantesco, o teste `< 0` nunca dispara e o
// acesso estoura o buffer. É a armadilha clássica do circular buffer.
using Index = std::ptrdiff_t;

constexpr double kTwoPi = 2.0 * std::numbers::pi;
enum Voice { Classic = 0, Digital = 1, Tape = 2, Filtered = 3 };

constexpr double kFadeSeconds = 0.03;
constexpr double kGlideSeconds = 0.12;
// Variação máxima da velocidade da fita ao girar o Time: sem o limite, um
// giro grande leria o eco de trás para a frente.
constexpr double kGlideSpeed = 0.5;
// Oscilação da fita: 4 cents a 0,9 Hz e 3 cents a 5,7 Hz, em segundos de
// atraso. Desvio em cents = 1731 · 2π · Hz · profundidade.
constexpr double kWowHz = 0.9, kWowSeconds = 0.00041;
constexpr double kFlutterHz = 5.7, kFlutterSeconds = 0.000048;
// A volta da fita é normalizada para o pico valer 1.
constexpr double kTapeLoopGain = 1.2526;

double flush(double x)
{
    return std::abs(x) > 1e-20 && std::isfinite(x) ? x : 0.0;
}
}

void Delay::Biquad::lowPass(double hz, double q, double rate)
{
    const double w = kTwoPi * std::min(hz, 0.45 * rate) / rate, c = std::cos(w), alpha = std::sin(w) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    b0 = b2 = 0.5 * (1.0 - c) / a0;
    b1 = (1.0 - c) / a0;
    a1 = -2.0 * c / a0;
    a2 = (1.0 - alpha) / a0;
}

void Delay::Biquad::highPass(double hz, double q, double rate)
{
    const double w = kTwoPi * std::min(hz, 0.45 * rate) / rate, c = std::cos(w), alpha = std::sin(w) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    b0 = b2 = 0.5 * (1.0 + c) / a0;
    b1 = -(1.0 + c) / a0;
    a1 = -2.0 * c / a0;
    a2 = (1.0 - alpha) / a0;
}

double Delay::Biquad::process(double x)
{
    const double y = b0 * x + z1;
    z1 = flush(b1 * x - a1 * y + z2);
    z2 = flush(b2 * x - a2 * y);
    return y;
}

Delay::Delay()
{
    m_parameters.emplace_back("time", "Time", 0.0f, 2.0f, 0.25f);
    m_parameters.emplace_back("feedback", "Feedback", 0.0f, 0.95f, 0.3f);
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 3.0f, 0.0f);  // ausente em presets antigos: o eco de antes
}

const char* Delay::name() const
{
    return "Delay";
}

double Delay::tailSilenceSeconds() const
{
    // A leitura antes da escrita em atraso zero lê a volta anterior.
    const double seconds = time();
    if (m_voice != Classic) return seconds + 0.08;
    return (std::lround(seconds * m_sampleRate) > 0 ? seconds : 2.0) + 0.05;
}

void Delay::prepare(double sampleRate, int /*blockSize*/)
{
    // Sample rate inválido cairia num buffer de tamanho zero, deixando o
    // módulo mudo sem explicação. 44100 é o palpite menos surpreendente.
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    // O buffer precisa comportar o MAIOR atraso que o parâmetro permite —
    // não o atraso atual, que pode mudar a qualquer momento sem passar por
    // aqui. A folga de uma amostra evita que a leitura no atraso máximo caia
    // exatamente sobre a posição de escrita.
    const double maxSeconds = static_cast<double>(m_parameters[0].maxValue());
    const std::size_t samples = static_cast<std::size_t>(std::ceil(maxSeconds * m_sampleRate)) + 1;

    // assign redimensiona E zera. Alocar aqui, e nunca no process(), é a
    // regra crítica do domínio de tempo real.
    m_circular.assign(samples, 0.0f);
    m_writePosition = 0;
    m_validSamples = 0;

    m_smoothedFeedback.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[1].value());
    m_smoothedMix.prepare(m_sampleRate, kDefaultRampSeconds, m_parameters[2].value());

    m_voice = static_cast<int>(std::lround(m_parameters[3].value()));
    m_fadeLength = std::max(1, static_cast<int>(std::lround(kFadeSeconds * m_sampleRate)));
    m_glideStep = 1.0 - std::exp(-1.0 / (kGlideSeconds * m_sampleRate));
    if (m_voice == Tape)
    {
        // Cabeça de leitura e volta da fita, ajustadas ao eco medido: a até
        // 1 dB dele de 90 Hz a 5,6 kHz.
        m_head[0].highPass(255.4, 0.689, m_sampleRate);
        m_head[1].lowPass(1949.0, 0.749, m_sampleRate);
        m_head[2].lowPass(4431.5, 1.518, m_sampleRate);
        m_loop[0].highPass(199.2, 0.781, m_sampleRate);
        m_loop[1].lowPass(3474.2, 0.834, m_sampleRate);
        m_loopPole = std::exp(-kTwoPi * 453.7 / m_sampleRate);
    }
    else if (m_voice == Filtered)
        m_loop[0].lowPass(1830.0, 1.0, m_sampleRate);
    resetVoice();
}

void Delay::startSceneRamp(int samples)
{
    m_smoothedFeedback.setTarget(m_parameters[1].value(), samples);
    m_smoothedMix.setTarget(m_parameters[2].value(), samples);
}

void Delay::reset()
{
    // Invalide o histórico em tempo constante. A leitura só volta a
    // considerar amostras escritas após o reset, mesmo se Time mudar.
    m_writePosition = 0;
    m_validSamples = 0;

    m_smoothedFeedback.snapTo(m_parameters[1].value());
    m_smoothedMix.snapTo(m_parameters[2].value());
    resetVoice();
}

void Delay::resetVoice()
{
    for (Biquad& filter : m_head) filter.z1 = filter.z2 = 0.0;
    for (Biquad& filter : m_loop) filter.z1 = filter.z2 = 0.0;
    m_loopState = m_wowPhase = m_flutterPhase = 0.0;
    m_glide = targetDistance();
    m_distance = m_nextDistance = static_cast<std::size_t>(std::lround(m_glide));
    m_fadeLeft = 0;
    m_appliedMix = -1.0f;
}

float Delay::targetDistance() const
{
    // Folga para a oscilação e a interpolação da fita nas duas pontas.
    const double margin = m_voice == Tape ? std::ceil((kWowSeconds + kFlutterSeconds) * m_sampleRate) + 3.0 : 1.0;
    const double longest = std::max(margin, static_cast<double>(m_circular.size()) - margin - 1.0);
    return static_cast<float>(std::clamp(static_cast<double>(time()) * m_sampleRate, margin, longest));
}

float Delay::tap(std::size_t distance) const
{
    if (distance > m_validSamples) return 0.0f;
    const std::size_t position = m_writePosition >= distance ? m_writePosition - distance
                                                             : m_writePosition + m_circular.size() - distance;
    return m_circular[position];
}

void Delay::processVoiced(std::vector<float>& buffer)
{
    m_smoothedFeedback.setTarget(m_parameters[1].value());
    m_smoothedMix.setTarget(m_parameters[2].value());
    const double target = targetDistance();
    const auto wanted = static_cast<std::size_t>(std::lround(target));

    for (float& sample : buffer)
    {
        const float dry = std::isfinite(sample) ? sample : 0.0f;
        const double feedback = m_smoothedFeedback.nextValue();
        const float mix = m_smoothedMix.nextValue();
        if (mix != m_appliedMix)
        {
            m_appliedMix = mix;
            const double angle = 0.5 * std::numbers::pi * mix;
            m_dryGain = mix >= 1.0f ? 0.0f : static_cast<float>(std::cos(angle));
            m_wetGain = static_cast<float>(std::sin(angle));
        }

        double wet = 0.0, back = 0.0;
        if (m_voice == Tape)
        {
            m_glide += std::clamp((target - m_glide) * m_glideStep, -kGlideSpeed, kGlideSpeed);
            m_wowPhase += kWowHz / m_sampleRate;
            m_flutterPhase += kFlutterHz / m_sampleRate;
            if (m_wowPhase >= 1.0) m_wowPhase -= 1.0;
            if (m_flutterPhase >= 1.0) m_flutterPhase -= 1.0;
            const double read = m_glide + m_sampleRate * (kWowSeconds * std::sin(kTwoPi * m_wowPhase)
                                                          + kFlutterSeconds * std::sin(kTwoPi * m_flutterPhase));
            // Leitura cúbica (Hermite) entre as amostras vizinhas.
            const auto whole = static_cast<std::size_t>(read);
            const double f = read - static_cast<double>(whole);
            const double a = tap(whole - 1), b = tap(whole), c = tap(whole + 1), d = tap(whole + 2);
            const double c1 = 0.5 * (c - a), c2 = a - 2.5 * b + 2.0 * c - 0.5 * d, c3 = 0.5 * (d - a) + 1.5 * (b - c);
            const double raw = ((c3 * f + c2) * f + c1) * f + b;
            wet = m_head[2].process(m_head[1].process(m_head[0].process(raw)));
            const double looped = m_loop[1].process(m_loop[0].process(raw));
            m_loopState = flush(looped + (m_loopState - looped) * m_loopPole);
            back = feedback * kTapeLoopGain * m_loopState;
        }
        else
        {
            if (m_fadeLeft == 0 && wanted != m_distance)
            {
                m_nextDistance = wanted;
                m_fadeLeft = m_fadeLength;
            }
            wet = tap(m_distance);
            if (m_fadeLeft > 0)
            {
                const double done = 1.0 - static_cast<double>(m_fadeLeft) / m_fadeLength;
                wet += (tap(m_nextDistance) - wet) * done;
                if (--m_fadeLeft == 0) m_distance = m_nextDistance;
            }
            if (m_voice == Filtered)
            {
                wet = m_loop[0].process(wet);
                // A ressonância ganha 1,25 dB por volta. Perto do máximo o
                // Feedback cede para a repetição ainda morrer.
                const double square = feedback * feedback;
                back = feedback * (1.0 - 0.134 * square * square) * wet;
            }
            else
                back = feedback * wet;
        }

        m_circular[m_writePosition] = static_cast<float>(flush(dry + back));
        if (++m_writePosition >= m_circular.size()) m_writePosition = 0;
        if (m_validSamples < m_circular.size()) ++m_validSamples;
        sample = m_dryGain * dry + m_wetGain * static_cast<float>(wet);
    }
}

void Delay::process(std::vector<float>& buffer)
{
    if (m_circular.empty())
    {
        return;
    }
    if (m_voice != Classic)
    {
        processVoiced(buffer);
        return;
    }

    const float timeSeconds = m_parameters[0].value();

    m_smoothedFeedback.setTarget(m_parameters[1].value());
    m_smoothedMix.setTarget(m_parameters[2].value());

    const Index size = static_cast<Index>(m_circular.size());

    // Segundos viram amostras aqui, e não no setter: o sample rate pode mudar
    // depois que o tempo foi definido.
    Index delaySamples = static_cast<Index>(std::lround(static_cast<double>(timeSeconds) * m_sampleRate));
    delaySamples = std::clamp<Index>(delaySamples, 0, size - 1);

    const auto distance = static_cast<std::size_t>(delaySamples == 0 ? size : delaySamples);
    for (float& sample : buffer)
    {
        Index readPosition = static_cast<Index>(m_writePosition) - delaySamples;

        if (readPosition < 0)
        {
            readPosition += size;
        }

        const float delayed = m_validSamples >= distance
            ? m_circular[static_cast<std::size_t>(readPosition)] : 0.0f;
        if (m_validSamples < m_circular.size()) ++m_validSamples;

        const float feedbackAmount = m_smoothedFeedback.nextValue();
        const float mixAmount = m_smoothedMix.nextValue();

        // A leitura vem ANTES da escrita. Invertida, um atraso curto leria o
        // valor recém-gravado e a realimentação viraria instantânea.
        m_circular[m_writePosition] = sample + delayed * feedbackAmount;

        // Interpolação linear entre seco e molhado.
        sample = sample * (1.0f - mixAmount) + delayed * mixAmount;

        ++m_writePosition;

        if (m_writePosition >= m_circular.size())
        {
            m_writePosition = 0;
        }
    }
}

void Delay::setTime(float seconds)
{
    m_parameters[0].setValue(seconds);
}

float Delay::time() const
{
    return m_parameters[0].value();
}

void Delay::setFeedback(float amount)
{
    m_parameters[1].setValue(amount);
}

float Delay::feedback() const
{
    return m_parameters[1].value();
}

void Delay::setMix(float amount)
{
    m_parameters[2].setValue(amount);
}

float Delay::mix() const
{
    return m_parameters[2].value();
}

std::size_t Delay::bufferSize() const
{
    return m_circular.size();
}
