#include "ParallelMarker.h"

ParallelMarker::ParallelMarker(Kind kind)
    : m_kind(kind)
{
    if (m_kind != Kind::Merge)
    {
        m_parameters.emplace_back("level", "Level", 0.0f, 2.0f, 1.0f);
        m_parameters.emplace_back("invert", "Polaridade", 0.0f, 1.0f, 0.0f);
        m_parameters.emplace_back("pan", "Pan L/R", -1.0f, 1.0f, 0.0f);
    }

    m_smoothedGain.snapTo(targetGain());
    m_smoothedLeft.snapTo(targetGain());
    m_smoothedRight.snapTo(targetGain());
}

ParallelMarker::Kind ParallelMarker::kind() const
{
    return m_kind;
}

void ParallelMarker::setLevel(float level)
{
    if (m_kind != Kind::Merge)
        m_parameters[0].setValue(level);
}

float ParallelMarker::level() const
{
    return m_kind != Kind::Merge ? m_parameters[0].value() : 1.0f;
}

void ParallelMarker::setInvert(bool invert)
{
    if (m_kind != Kind::Merge)
        m_parameters[1].setValue(invert ? 1.0f : 0.0f);
}

bool ParallelMarker::invert() const
{
    return m_kind != Kind::Merge && m_parameters[1].value() >= 0.5f;
}

void ParallelMarker::setPan(float panValue)
{
    if (m_kind != Kind::Merge)
        m_parameters[2].setValue(panValue);
}

float ParallelMarker::pan() const
{
    return m_kind != Kind::Merge ? m_parameters[2].value() : 0.0f;
}

float ParallelMarker::targetGain() const
{
    return invert() ? -level() : level();
}

void ParallelMarker::addLaneTo(const std::vector<float>& lane, std::vector<float>& sum)
{
    m_smoothedGain.setTarget(targetGain());

    for (std::size_t i = 0; i < lane.size() && i < sum.size(); ++i)
        sum[i] += m_smoothedGain.nextValue() * lane[i];
}

void ParallelMarker::addLaneToStereo(const std::vector<float>& lane, std::vector<float>& mono,
                                      std::vector<float>& left, std::vector<float>& right)
{
    const float gain = targetGain();
    const float position = pan();
    m_smoothedGain.setTarget(gain);
    m_smoothedLeft.setTarget(gain * (position > 0.0f ? 1.0f - position : 1.0f));
    m_smoothedRight.setTarget(gain * (position < 0.0f ? 1.0f + position : 1.0f));

    for (std::size_t i = 0; i < lane.size(); ++i)
    {
        mono[i] += m_smoothedGain.nextValue() * lane[i];
        left[i] += m_smoothedLeft.nextValue() * lane[i];
        right[i] += m_smoothedRight.nextValue() * lane[i];
    }
}

const char* ParallelMarker::name() const
{
    switch (m_kind)
    {
        case Kind::Split: return "Split";
        case Kind::Branch: return "Branch";
        case Kind::Merge: return "Merge";
    }
    return "Split";
}

void ParallelMarker::prepare(double sampleRate, int /*blockSize*/)
{
    m_smoothedGain.prepare(sampleRate, kDefaultRampSeconds, targetGain());
    m_smoothedLeft.prepare(sampleRate, kDefaultRampSeconds,
                           targetGain() * (pan() > 0.0f ? 1.0f - pan() : 1.0f));
    m_smoothedRight.prepare(sampleRate, kDefaultRampSeconds,
                            targetGain() * (pan() < 0.0f ? 1.0f + pan() : 1.0f));
}

void ParallelMarker::startSceneRamp(int samples)
{
    const float gain = targetGain();
    m_smoothedGain.setTarget(gain, samples);
    m_smoothedLeft.setTarget(gain * (pan() > 0 ? 1 - pan() : 1), samples);
    m_smoothedRight.setTarget(gain * (pan() < 0 ? 1 + pan() : 1), samples);
}

void ParallelMarker::reset()
{
    m_smoothedGain.snapTo(targetGain());
    m_smoothedLeft.snapTo(targetGain() * (pan() > 0.0f ? 1.0f - pan() : 1.0f));
    m_smoothedRight.snapTo(targetGain() * (pan() < 0.0f ? 1.0f + pan() : 1.0f));
}

void ParallelMarker::process(std::vector<float>& /*buffer*/)
{
}
