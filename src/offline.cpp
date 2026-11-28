#include "offline.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace offline
{
WavFile processFile(const WavFile& input, ModuleChain& chain, int blockSize,
                    ModuleChain::Observer* observer)
{
    if (blockSize <= 0)
    {
        throw std::invalid_argument("blockSize precisa ser positivo");
    }

    WavFile output;
    output.sampleRate = input.sampleRate;
    const bool renderStereo = input.channelCount() == 1 && chain.hasParallelRouting();
    output.channels.reserve(renderStereo ? 2 : input.channelCount());

    chain.prepare(input.sampleRate, blockSize);

    const std::size_t block = static_cast<std::size_t>(blockSize);

    // Um buffer reaproveitado por todos os blocos e canais. Alocar aqui, e
    // não dentro do laço, é o mesmo hábito exigido pelo tempo real — mesmo
    // que aqui não fosse obrigatório.
    std::vector<float> scratch;
    scratch.reserve(block);
    std::vector<float> scratchRight;
    if (renderStereo)
        scratchRight.reserve(block);

    for (std::size_t channelIndex = 0; channelIndex < input.channels.size(); ++channelIndex)
    {
        const std::vector<float>& channel = input.channels[channelIndex];
        // Alguns módulos (NAM) só podem reinicializar seu DSP em prepare(),
        // que pode alocar e portanto não é chamado pelo reset() de áudio.
        // Offline estamos no domínio de controle: prepare() evita que o
        // histórico do canal anterior vaze para o seguinte.
        if (channelIndex != 0)
            chain.prepare(input.sampleRate, blockSize);
        // Sem este reset, o eco do canal anterior continuaria dentro do
        // delay e vazaria para o próximo.
        chain.reset();

        std::vector<float> processed;
        processed.reserve(channel.size());
        std::vector<float> processedRight;
        if (renderStereo)
            processedRight.reserve(channel.size());

        for (std::size_t start = 0; start < channel.size(); start += block)
        {
            const std::size_t count = std::min(block, channel.size() - start);

            scratch.assign(channel.begin() + static_cast<std::ptrdiff_t>(start),
                           channel.begin() + static_cast<std::ptrdiff_t>(start + count));

            if (renderStereo)
                chain.processStereo(scratch, scratchRight, observer);
            else
                chain.process(scratch, observer);

            processed.insert(processed.end(), scratch.begin(), scratch.end());
            if (renderStereo)
                processedRight.insert(processedRight.end(), scratchRight.begin(), scratchRight.end());
        }

        output.channels.push_back(std::move(processed));
        if (renderStereo)
            output.channels.push_back(std::move(processedRight));
    }

    return output;
}

WavFile generateTestSignal(double sampleRate, double seconds)
{
    if (sampleRate <= 0.0 || seconds <= 0.0)
    {
        throw std::invalid_argument("sample rate e duracao precisam ser positivos");
    }

    const std::size_t frameCount = static_cast<std::size_t>(sampleRate * seconds);

    WavFile file;
    file.sampleRate = sampleRate;
    file.channels.assign(1, std::vector<float>(frameCount, 0.0f));

    // Quatro notas, uma por vez, subindo — dá para ouvir se o efeito trata
    // graves e agudos de forma diferente.
    const double frequencies[] = {110.0, 146.83, 196.0, 246.94};
    const std::size_t notes = sizeof(frequencies) / sizeof(frequencies[0]);
    const std::size_t framesPerNote = frameCount / notes;

    const double twoPi = 6.283185307179586;

    for (std::size_t frame = 0; frame < frameCount; ++frame)
    {
        const std::size_t note = std::min(frame / framesPerNote, notes - 1);
        const std::size_t frameInNote = frame - note * framesPerNote;

        const double t = static_cast<double>(frameInNote) / sampleRate;

        // Envelope de decaimento exponencial: ataque instantâneo e queda
        // gradual, como uma corda pinçada. É o que dá dinâmica ao sinal e
        // permite ouvir a saturação mudar conforme o volume cai.
        const double envelope = std::exp(-3.0 * t);

        const double fundamental = frequencies[note];

        // Fundamental mais dois harmônicos, cada um mais fraco. Uma senoide
        // pura soaria artificial demais e não mostraria bem o que a distorção
        // faz com o conteúdo harmônico.
        double value = std::sin(twoPi * fundamental * t)
                     + 0.5 * std::sin(twoPi * fundamental * 2.0 * t)
                     + 0.25 * std::sin(twoPi * fundamental * 3.0 * t);

        // Normaliza para não chegar perto do limite: o sinal precisa de
        // espaço para ser amplificado pelos efeitos sem estourar sozinho.
        value *= 0.4 * envelope;

        file.channels[0][frame] = static_cast<float>(value);
    }

    return file;
}
}
