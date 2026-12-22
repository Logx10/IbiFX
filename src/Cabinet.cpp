#include "Cabinet.h"

#include <cmath>
#include <utility>

#include "IRLoader.h"
#include "Resampler.h"

namespace
{
enum Param : std::size_t { kMix, kBlend, kOffset, kInvert };

ImpulseResponse readNormalized(const std::string& path)
{
    ImpulseResponse ir = readImpulseResponse(path);
    // Na taxa original, antes de qualquer conversão: a conversão já
    // preserva a resposta em frequência, volume incluído.
    normalizeImpulseResponseLevel(ir.samples, ir.sampleRate);
    return ir;
}
}

Cabinet::Cabinet()
{
    m_parameters.emplace_back("mix", "Mix", 0.0f, 1.0f, 1.0f);
    m_parameters.emplace_back("blend", "Mic B", 0.0f, 1.0f, 0.5f);
    m_parameters.emplace_back("offset", "Atraso B", -micblend::kMaxOffsetMs, micblend::kMaxOffsetMs, 0.0f);
    m_parameters.emplace_back("invert", "Fase B", 0.0f, 1.0f, 0.0f);
}

void Cabinet::loadImpulseResponseFile(const std::string& path)
{
    ImpulseResponse ir = readNormalized(path);
    m_originalIr = std::move(ir.samples);
    m_irSampleRate = ir.sampleRate;
    m_irPath = path;
    m_irMissing = false;

    applyImpulseResponse();
}

void Cabinet::markImpulseResponseMissing(const std::string& path)
{
    m_originalIr.clear();
    m_irSampleRate = 0.0;
    m_engine.setImpulseResponse({});
    m_irPath = path;
    m_irMissing = true;
}

void Cabinet::loadSecondImpulseResponseFile(const std::string& path)
{
    ImpulseResponse ir = readNormalized(path);
    m_originalSecondIr = std::move(ir.samples);
    m_secondIrSampleRate = ir.sampleRate;
    m_secondIrPath = path;
    m_secondIrMissing = false;

    applyImpulseResponse();
}

void Cabinet::markSecondImpulseResponseMissing(const std::string& path)
{
    clearSecondImpulseResponse();
    m_secondIrPath = path;
    m_secondIrMissing = true;
}

void Cabinet::clearSecondImpulseResponse()
{
    m_originalSecondIr.clear();
    m_secondIrSampleRate = 0.0;
    m_secondEngine.setImpulseResponse({});
    m_secondIrPath.clear();
    m_secondIrMissing = false;
    m_hasSecond = false;
}

std::vector<float> Cabinet::atEngineRate(const std::vector<float>& ir, double irRate) const
{
    const bool needsConversion = m_sampleRate > 0.0 && irRate > 0.0 && m_sampleRate != irRate;
    if (!needsConversion)
        return ir;

    std::vector<float> converted = resample(ir, irRate, m_sampleRate);

    // resample() preserva a AMPLITUDE de cada amostra, mas uma IR com mais
    // amostras (subindo a taxa) somaria mais contribuições por amostra de
    // saída na convolução — o cabinet ficaria toRate/fromRate mais alto
    // (+0,7 dB de 44,1 para 48 kHz). Escalar por fromRate/toRate mantém a
    // mesma resposta em frequência, volume incluído.
    const float gain = static_cast<float>(irRate / m_sampleRate);
    for (float& tap : converted)
        tap *= gain;
    return converted;
}

void Cabinet::applyImpulseResponse()
{
    if (!m_originalIr.empty())
        m_engine.setImpulseResponse(atEngineRate(m_originalIr, m_irSampleRate));
    if (!m_originalSecondIr.empty())
        m_secondEngine.setImpulseResponse(atEngineRate(m_originalSecondIr, m_secondIrSampleRate));
    // B só soma quando há um A: sem IR principal, o Cabinet é passthrough.
    m_hasSecond = !m_originalIr.empty() && !m_originalSecondIr.empty();
}

std::optional<micblend::Report> Cabinet::micBlendReport() const
{
    if (m_originalIr.empty() || m_originalSecondIr.empty())
        return std::nullopt;

    // Na taxa do motor; antes do prepare(), na taxa do mic A.
    const double rate = m_sampleRate > 0.0 ? m_sampleRate : m_irSampleRate;
    const auto convert = [&](const std::vector<float>& ir, double irRate) {
        if (irRate <= 0.0 || irRate == rate) return ir;
        auto converted = resample(ir, irRate, rate);
        for (float& tap : converted) tap *= static_cast<float>(irRate / rate);
        return converted;
    };
    const auto a = convert(m_originalIr, m_irSampleRate);
    const auto b = convert(m_originalSecondIr, m_secondIrSampleRate);
    return micblend::analyze(a, b, rate, m_parameters[kBlend].value(), m_parameters[kOffset].value(),
                             m_parameters[kInvert].value() >= 0.5f);
}

const std::string& Cabinet::irPath() const
{
    return m_irPath;
}

void Cabinet::setMix(float amount)
{
    m_parameters[kMix].setValue(amount);
}

float Cabinet::mix() const
{
    return m_parameters[kMix].value();
}

const char* Cabinet::name() const
{
    return "Cabinet";
}

void Cabinet::prepare(double sampleRate, int /*blockSize*/)
{
    // Só reconverte se a taxa mudou — prepare() é chamado a cada religada
    // do motor (troca de preset, de equipamento), e refazer a conversão e a
    // alocação toda vez à toa seria desperdício.
    if (sampleRate == m_sampleRate)
        return;

    m_sampleRate = sampleRate;
    const auto maxDelay = static_cast<std::size_t>(std::ceil(micblend::kMaxOffsetMs * 1e-3 * sampleRate));
    m_delayA.prepare(maxDelay);
    m_delayB.prepare(maxDelay);
    m_blend.prepare(sampleRate, kDefaultRampSeconds, m_parameters[kBlend].value());
    m_offset.prepare(sampleRate, kDefaultRampSeconds,
                     static_cast<float>(m_parameters[kOffset].value() * 1e-3 * sampleRate));
    m_polarity.prepare(sampleRate, kDefaultRampSeconds, m_parameters[kInvert].value() >= 0.5f ? -1.0f : 1.0f);
    applyImpulseResponse();
}

void Cabinet::reset()
{
    m_engine.reset();
    m_secondEngine.reset();
    m_delayA.reset();
    m_delayB.reset();
    m_blend.snapTo(m_parameters[kBlend].value());
    m_offset.snapTo(static_cast<float>(m_parameters[kOffset].value() * 1e-3 * m_sampleRate));
    m_polarity.snapTo(m_parameters[kInvert].value() >= 0.5f ? -1.0f : 1.0f);
}

void Cabinet::process(std::vector<float>& buffer)
{
    const float mixValue = m_parameters[kMix].value();

    if (!m_hasSecond)
    {
        for (float& sample : buffer)
        {
            const float dry = sample;
            const float wet = m_engine.processSample(dry);
            sample = dry * (1.0f - mixValue) + wet * mixValue;
        }
        return;
    }

    // Os alvos mudam por bloco; as rampas evitam clique ao girar os
    // controles. A polaridade passa por zero: B some e volta invertido.
    m_blend.setTarget(m_parameters[kBlend].value());
    m_offset.setTarget(static_cast<float>(m_parameters[kOffset].value() * 1e-3 * m_sampleRate));
    m_polarity.setTarget(m_parameters[kInvert].value() >= 0.5f ? -1.0f : 1.0f);

    for (float& sample : buffer)
    {
        const float dry = sample;
        const float blend = m_blend.nextValue();
        const float offset = m_offset.nextValue();
        const float a = m_delayA.process(m_engine.processSample(dry), -offset);
        const float b = m_delayB.process(m_secondEngine.processSample(dry), offset);
        const float wet = (1.0f - blend) * a + blend * m_polarity.nextValue() * b;
        sample = dry * (1.0f - mixValue) + wet * mixValue;
    }
}
