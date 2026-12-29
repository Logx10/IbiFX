#include "GuitarLane.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
constexpr double kFadeSeconds = 0.005;
// Troca entre a guitarra ao vivo e a tomada.
constexpr double kMixSeconds = 0.003;
}

void GuitarLane::prepare(double sampleRate)
{
    m_fade = std::max<std::int64_t>(1, std::llround(kFadeSeconds * sampleRate));
    m_mixStep = static_cast<float>(1.0 / std::max(1.0, kMixSeconds * sampleRate));
    m_mix = 0.0f;
}

void GuitarLane::play(std::vector<Clip> clips)
{
    auto placed = std::make_shared<std::vector<Placed>>();
    for (auto& clip : clips)
        if (clip.samples && clip.end > clip.start) placed->push_back({std::move(clip)});
    for (std::size_t i = 1; i < placed->size(); ++i)
        (*placed)[i].joinsBefore = (*placed)[i - 1].joinsAfter = (*placed)[i].clip.start == (*placed)[i - 1].clip.end;
    if (placed->empty()) placed.reset();
    m_clips.swap(std::move(placed));
}

void GuitarLane::setAdvance(std::int64_t samples)
{
    m_advance.store(samples, std::memory_order_relaxed);
}

void GuitarLane::startRecording(std::size_t capacity)
{
    auto capture = std::make_shared<Capture>();
    capture->samples.assign(std::max<std::size_t>(capacity, 1), 0.0f);
    m_capture.swap(std::move(capture));
}

GuitarLane::Recording GuitarLane::stopRecording()
{
    const auto capture = m_capture.swap(nullptr);
    if (!capture) return {};
    capture->samples.resize(capture->count.load(std::memory_order_acquire));
    // A sobra pode ter o tamanho da música inteira.
    capture->samples.shrink_to_fit();
    return {std::move(capture->samples), capture->start};
}

bool GuitarLane::isRecording() const
{
    return m_capture.get() != nullptr;
}

bool GuitarLane::isFull() const
{
    const auto& capture = m_capture.get();
    return capture && capture->count.load(std::memory_order_acquire) == capture->samples.size();
}

std::size_t GuitarLane::recordedSamples() const
{
    const auto& capture = m_capture.get();
    return capture ? capture->count.load(std::memory_order_acquire) : 0;
}

float GuitarLane::sampleOf(const Placed& placed, std::int64_t position) const
{
    const Clip& clip = placed.clip;
    const std::int64_t index = position + m_advance.load(std::memory_order_relaxed) - clip.origin;
    if (index < 0 || index >= static_cast<std::int64_t>(clip.samples->size())) return 0.0f;
    // Borda solta: fade dentro do pedaço. Borda encostada: um cruzamento
    // centrado no corte. O pedaço vale a rampa do começo menos a do fim, então
    // numa fila de pedaços encostados tudo se cancela e a soma é 1, mesmo se
    // um deles for menor que o cruzamento.
    const auto fade = static_cast<float>(m_fade);
    const auto cross = [fade](std::int64_t past) { return std::clamp((static_cast<float>(past) + 0.5f) / fade + 0.5f, 0.0f, 1.0f); };
    const std::int64_t past = position - clip.start, left = clip.end - position;
    const float rise = placed.joinsBefore ? cross(past) : std::clamp(static_cast<float>(past + 1) / fade, 0.0f, past < 0 ? 0.0f : 1.0f);
    const float fall = placed.joinsAfter ? cross(-left) : 1.0f - std::clamp(static_cast<float>(left) / fade, 0.0f, 1.0f);
    const float gain = std::max(rise - fall, 0.0f);
    return gain * (*clip.samples)[static_cast<std::size_t>(index)];
}

float GuitarLane::sampleAt(const std::vector<Placed>& clips, std::int64_t position) const
{
    // O primeiro pedaço que ainda não acabou, contando o cruzamento, e o
    // seguinte, que pode já estar entrando.
    const auto first = std::partition_point(clips.begin(), clips.end(),
                                            [&](const Placed& placed) { return placed.clip.end + m_fade <= position; });
    float sum = 0.0f;
    for (auto placed = first; placed != clips.end() && placed->clip.start - m_fade <= position; ++placed)
        sum += sampleOf(*placed, position);
    return sum;
}

void GuitarLane::process(float* mono, std::size_t frames, const Block& block)
{
    Capture* const capture = m_capture.acquire();
    const bool recording = capture != nullptr;
    if (recording && block.rolling)
    {
        const std::size_t count = capture->count.load(std::memory_order_relaxed);
        if (count == 0) capture->start = block.position;
        const std::size_t room = std::min(frames, capture->samples.size() - count);
        std::copy_n(mono, room, capture->samples.begin() + static_cast<std::ptrdiff_t>(count));
        capture->count.store(count + room, std::memory_order_release);
    }
    m_capture.release();

    // Quem grava ouve a própria guitarra, nunca a tomada anterior.
    const std::vector<Placed>* const clips = m_clips.acquire();
    const bool wanted = clips != nullptr && block.rolling && !recording;
    if (!clips)
    {
        m_mix = 0.0f;
    }
    else if (wanted || m_mix > 0.0f)
    {
        const std::int64_t loop = block.loopEnd - block.loopStart;
        for (std::size_t i = 0; i < frames; ++i)
        {
            bool sounding = false;
            if (wanted)
            {
                // A posição da música quando esta amostra sair da cadeia.
                std::int64_t heard = block.position + static_cast<std::int64_t>(i + block.chainLatency);
                sounding = heard >= block.entry;
                if (loop > 0 && block.position < block.loopEnd && heard >= block.loopEnd)
                    heard = block.loopStart + (heard - block.loopEnd) % loop;
                m_read = heard;
            }
            m_mix = std::clamp(m_mix + (sounding ? m_mixStep : -m_mixStep), 0.0f, 1.0f);
            if (m_mix > 0.0f) mono[i] = (1.0f - m_mix) * mono[i] + m_mix * sampleAt(*clips, m_read);
            // Ao parar, a tomada segue andando só enquanto some.
            ++m_read;
        }
    }
    m_clips.release();
}
