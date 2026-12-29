#include "BackingTrackPlayer.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "Resampler.h"
#include "TimeStretch.h"
#include "WavFile.h"

void BackingTrackPlayer::prepare(double sampleRate)
{
    if (sampleRate <= 0.0)
        throw std::invalid_argument("sample rate da backing track precisa ser positivo");

    if (sampleRate == m_sampleRate)
        return;

    m_sampleRate = sampleRate;
    m_rendered = renderAtSpeed(m_speed);
}

double BackingTrackPlayer::clampSpeed(double speed)
{
    if (!std::isfinite(speed))
        throw std::invalid_argument("velocidade da faixa inválida");
    return std::clamp(speed, 0.5, 1.25);
}

BackingTrackPlayer::Rendered BackingTrackPlayer::renderAtSpeed(double speed) const
{
    return render(m_original, clampSpeed(speed));
}

BackingTrackPlayer::Rendered BackingTrackPlayer::render(const Source& source, double speed) const
{
    if (source.samples.empty())
        return {};
    Rendered rendered{resampleLong(source.samples, source.sampleRate, m_sampleRate),
                      resampleLong(source.difference, source.sampleRate, m_sampleRate)};
    if (speed == 1.0)
        return rendered;
    if (rendered.difference.empty())
        rendered.samples = timeStretch(rendered.samples, 1.0 / speed, m_sampleRate);
    else
        timeStretchPair(rendered.samples, rendered.difference, 1.0 / speed, m_sampleRate);
    return rendered;
}

void BackingTrackPlayer::adoptSpeed(double speed, Rendered rendered)
{
    m_speed = clampSpeed(speed);
    m_rendered = std::move(rendered);
}

void BackingTrackPlayer::setSpeed(double speed)
{
    speed = clampSpeed(speed);
    if (speed == m_speed)
        return;
    adoptSpeed(speed, renderAtSpeed(speed));
}

double BackingTrackPlayer::speed() const
{
    return m_speed;
}

void BackingTrackPlayer::load(const std::string& path)
{
    // wav::read já lança com mensagem clara se o arquivo não existir, não
    // for um .wav válido, ou usar um formato de amostra fora do suportado.
    const WavFile file = wav::read(path);
    adopt(prepareTrack({wav::toMono(file), wav::stereoDifference(file), file.sampleRate}));
}

BackingTrackPlayer::Prepared BackingTrackPlayer::prepareTrack(Source source) const
{
    if (!std::isfinite(source.sampleRate) || source.sampleRate <= 0.0)
        throw std::invalid_argument("sample rate da faixa inválido");
    if (!source.difference.empty() && source.difference.size() != source.samples.size())
        throw std::invalid_argument("os dois lados da faixa precisam ter o mesmo tamanho");
    Rendered rendered = render(source, m_speed);
    return {std::move(source), std::move(rendered)};
}

void BackingTrackPlayer::adopt(Prepared track)
{
    m_original = std::move(track.source);
    m_rendered = std::move(track.rendered);
}

const BackingTrackPlayer::Source& BackingTrackPlayer::source() const
{
    return m_original;
}

const BackingTrackPlayer::Rendered& BackingTrackPlayer::rendered() const
{
    return m_rendered;
}

bool BackingTrackPlayer::isLoaded() const
{
    return !m_rendered.samples.empty();
}

std::uint64_t BackingTrackPlayer::lengthSamples() const
{
    return m_rendered.samples.size();
}

double BackingTrackPlayer::lengthSeconds() const
{
    if (m_sampleRate <= 0.0)
        return 0.0;

    return static_cast<double>(m_rendered.samples.size()) / m_sampleRate;
}

void BackingTrackPlayer::setVolume(float volume)
{
    m_volume = volume;
}

float BackingTrackPlayer::volume() const
{
    return m_volume;
}

void BackingTrackPlayer::process(std::vector<float>& buffer, std::uint64_t startPositionSamples, std::vector<float>* difference,
                                 std::size_t silentFrames)
{
    const std::vector<float>& samples = m_rendered.samples;
    const std::vector<float>* sides = difference && !m_rendered.difference.empty() ? &m_rendered.difference : nullptr;
    const float volume = m_volume;

    // Fora do arquivo: silêncio, a amostra do buffer fica intocada.
    for (std::size_t i = silentFrames; i < buffer.size() && startPositionSamples + i < samples.size(); ++i)
    {
        const auto position = static_cast<std::size_t>(startPositionSamples + i);
        buffer[i] += samples[position] * volume;
        if (sides)
            (*difference)[i] += (*sides)[position] * volume;
    }
}
