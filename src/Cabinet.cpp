#include "Cabinet.h"

#include <algorithm>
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

// Uma IR de microfone costuma vir com meio segundo de arquivo e poucos ms de
// conteúdo. Corta onde a energia chega a 99,99%, com 2 ms de folga e um
// fade de 2 ms, até 50 ms: assim ela não alonga a IR do gabinete à toa.
void trimMicResponse(std::vector<float>& ir, double sampleRate)
{
    if (ir.empty() || sampleRate <= 0.0) return;
    double total = 0.0;
    for (float tap : ir) total += static_cast<double>(tap) * tap;
    if (total <= 0.0) return;
    std::size_t end = ir.size();
    double sum = 0.0;
    for (std::size_t n = 0; n < ir.size(); ++n)
    {
        sum += static_cast<double>(ir[n]) * ir[n];
        if (sum >= 0.9999 * total) { end = n + 1; break; }
    }
    const auto ms = [&](double value) { return static_cast<std::size_t>(std::ceil(value * 1e-3 * sampleRate)); };
    end = std::min({ir.size(), end + ms(2.0), ms(50.0)});
    ir.resize(std::max<std::size_t>(end, 1));
    const std::size_t fade = std::min(ir.size(), ms(2.0));
    constexpr double kPi = 3.14159265358979323846;
    for (std::size_t k = 0; k < fade; ++k)
        ir[ir.size() - 1 - k] *= static_cast<float>(0.5 - 0.5 * std::cos(kPi * static_cast<double>(k) / fade));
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

void Cabinet::loadMicImpulseResponseFile(const std::string& path)
{
    ImpulseResponse ir = readNormalized(path);
    trimMicResponse(ir.samples, ir.sampleRate);
    m_originalMicIr = std::move(ir.samples);
    m_micIrSampleRate = ir.sampleRate;
    m_micIrPath = path;
    m_micIrMissing = false;

    applyImpulseResponse();
}

void Cabinet::markMicImpulseResponseMissing(const std::string& path)
{
    clearMicImpulseResponse();
    m_micIrPath = path;
    m_micIrMissing = true;
}

void Cabinet::clearMicImpulseResponse()
{
    m_originalMicIr.clear();
    m_micIrSampleRate = 0.0;
    m_micIrPath.clear();
    m_micIrMissing = false;
    applyImpulseResponse();
}

std::vector<float> Cabinet::withMicColor(const std::vector<float>& ir, double irRate) const
{
    std::vector<float> cabinet = atEngineRate(ir, irRate);
    if (m_originalMicIr.empty() || cabinet.empty())
        return cabinet;

    // Antes do prepare() a taxa do motor não existe: a do gabinete manda.
    const double rate = m_sampleRate > 0.0 ? m_sampleRate : irRate;
    std::vector<float> mic = m_originalMicIr;
    if (m_micIrSampleRate > 0.0 && rate > 0.0 && m_micIrSampleRate != rate)
    {
        mic = resample(mic, m_micIrSampleRate, rate);
        for (float& tap : mic) tap *= static_cast<float>(m_micIrSampleRate / rate);
    }

    // Convolução direta: a do microfone tem no máximo 50 ms, e isto roda
    // uma vez, no controle.
    std::vector<double> sum(cabinet.size() + mic.size() - 1, 0.0);
    for (std::size_t i = 0; i < cabinet.size(); ++i)
    {
        const double tap = cabinet[i];
        if (tap == 0.0) continue;
        for (std::size_t j = 0; j < mic.size(); ++j)
            sum[i + j] += tap * mic[j];
    }
    std::vector<float> colored(sum.begin(), sum.end());
    if (rate > 0.0)
        normalizeImpulseResponseLevel(colored, rate);
    return colored;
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
        m_engine.setImpulseResponse(withMicColor(m_originalIr, m_irSampleRate));
    if (!m_originalSecondIr.empty())
        m_secondEngine.setImpulseResponse(withMicColor(m_originalSecondIr, m_secondIrSampleRate));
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
