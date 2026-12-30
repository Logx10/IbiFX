#include "LiveEngine.h"

#include "AudioSample.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

LiveEngine::~LiveEngine()
{
    // A thread do dispositivo ainda pode estar usando os demais membros.
    // Pare antes que os destrutores dos buffers e da cadeia sejam chamados.
    stop();
}

ModuleChain& LiveEngine::chain()
{
    return m_rigs.chain();
}

const ModuleChain& LiveEngine::chain() const
{
    return m_rigs.chain();
}

void LiveEngine::requestRig(RigTransition::Request request)
{
    if (!isRunning()) throw std::logic_error("o dispositivo de audio esta parado");
    m_rigs.request(std::move(request));
}

bool LiveEngine::start(AudioDevice::Mode mode, double sampleRate, int blockSize)
{
    // O teste em AudioDevice::start seria tarde demais. O prepare abaixo
    // já estaria substituindo buffers que o callback anterior ainda usa.
    m_startError.clear();
    if (isRunning())
    {
        m_startError = "o motor ja esta rodando";
        return false;
    }
    if (!std::isfinite(sampleRate) || sampleRate <= 0 || blockSize <= 0)
    {
        m_startError = "sample rate ou tamanho de bloco invalido";
        return false;
    }

    reserveBuffers(blockSize);
    m_offlineFrames = 0;

    // PREPARA ANTES DE LIGAR
    // Assim que o dispositivo liga, a thread de áudio começa a chamar
    // processBlock() — e prepare() aloca (o Delay o buffer, o Cabinet a IR
    // convertida). Preparar com o motor já rodando seria realocar um vetor
    // que a outra thread pode estar lendo naquele instante. Então prepara
    // com a taxa PEDIDA, e só depois liga.
    prepareAll(sampleRate, blockSize);

    const auto callback = [this](float* output, const float* input, std::size_t frames, std::size_t channels)
    {
        processBlock(output, input, frames, channels);
    };

    if (!m_device.start(callback, mode, sampleRate, blockSize))
    {
        return false;
    }

    // O sample rate que vale é o negociado com o driver, não o pedido. No
    // caso raro de o driver ter imposto outro, desliga, prepara de novo com
    // o negociado e religa já nele — pelo mesmo motivo acima.
    const double negotiated = m_device.sampleRate();

    if (negotiated != sampleRate)
    {
        m_device.stop();
        prepareAll(negotiated, blockSize);

        if (!m_device.start(callback, mode, negotiated, blockSize))
        {
            return false;
        }
    }

    chain().setRealtimeActive(true);
    return true;
}

void LiveEngine::reserveBuffers(int blockSize)
{
    // O buffer é dimensionado com folga porque o driver pode entregar blocos
    // maiores que o pedido. Reservar mais do que o esperado custa alguns
    // kilobytes e evita a única coisa que não podemos fazer no callback.
    const std::size_t reserve = static_cast<std::size_t>(blockSize) * 8;
    m_maxFrames = reserve;
    m_monoBuffer.reserve(reserve);
    m_monoBuffer.assign(reserve, 0.0f);
    m_stereoBuffer.reserve(reserve);
    m_stereoBuffer.assign(reserve, 0.0f);
    m_dryBuffer.reserve(reserve);
    m_dryBuffer.assign(reserve, 0.0f);
}

bool LiveEngine::prepareOffline(double sampleRate, int blockSize)
{
    m_startError.clear();
    if (isRunning())
    {
        m_startError = "o motor ja esta rodando";
        return false;
    }
    if (!std::isfinite(sampleRate) || sampleRate <= 0 || blockSize <= 0)
    {
        m_startError = "sample rate ou tamanho de bloco invalido";
        return false;
    }
    reserveBuffers(blockSize);
    prepareAll(sampleRate, blockSize);
    m_offlineFrames = static_cast<std::size_t>(blockSize);
    // Como no callback: edições estruturais diretas passam a ser recusadas.
    chain().setRealtimeActive(true);
    return true;
}

bool LiveEngine::renderOffline(const float* input, float* output, std::size_t frames, std::size_t channels)
{
    if (isRunning() || m_offlineFrames == 0 || frames == 0 || frames > m_offlineFrames || channels == 0)
        return false;
    processBlock(output, input, frames, channels);
    return true;
}

void LiveEngine::prepareAll(double sampleRate, int blockSize)
{
    m_pickupSimulator.prepare(sampleRate);
    m_rigs.prepare(sampleRate, blockSize, m_maxFrames);
    m_reampRecorder.prepare(sampleRate);
    m_practiceSession.prepare(sampleRate);
    m_diLooper.prepare(sampleRate);
    m_tuner.prepare(sampleRate, blockSize);
    m_analyzer.prepare(sampleRate);
}

void LiveEngine::setTunerEnabled(bool enabled)
{
    m_tunerEnabled.store(enabled, std::memory_order_relaxed);
}

bool LiveEngine::isTunerEnabled() const
{
    return m_tunerEnabled.load(std::memory_order_relaxed);
}

void LiveEngine::setTunerMuted(bool muted)
{
    m_tunerMuted.store(muted, std::memory_order_relaxed);
}

bool LiveEngine::isTunerMuted() const
{
    return m_tunerMuted.load(std::memory_order_relaxed);
}

const Tuner& LiveEngine::tuner() const
{
    return m_tuner;
}

void LiveEngine::setPickupMode(PickupSimulator::Mode mode)
{
    m_pickupSimulator.setMode(mode);
}

PickupSimulator::Mode LiveEngine::pickupMode() const
{
    return m_pickupSimulator.mode();
}

void LiveEngine::setPickupTrim(double toneDb, double levelDb)
{
    m_pickupSimulator.setTrim(toneDb, levelDb);
}

double LiveEngine::pickupToneDb() const { return m_pickupSimulator.toneDb(); }
double LiveEngine::pickupLevelDb() const { return m_pickupSimulator.levelDb(); }

ReampRecorder& LiveEngine::reampRecorder()
{
    return m_reampRecorder;
}

PracticeSession& LiveEngine::practiceSession()
{
    return m_practiceSession;
}

DiLooper& LiveEngine::diLooper()
{
    return m_diLooper;
}

void LiveEngine::stop()
{
    m_device.stop();
    m_rigs.stop();
}

bool LiveEngine::isRunning() const
{
    return m_device.isRunning();
}

bool LiveEngine::setParameter(std::size_t moduleIndex, std::size_t parameterIndex, float value)
{
    Command command;
    command.type = Command::Type::SetParameter;
    command.moduleIndex = moduleIndex;
    command.parameterIndex = parameterIndex;
    command.value = value;

    return chain().pushCommand(command);
}

bool LiveEngine::setBypassed(std::size_t moduleIndex, bool bypassed)
{
    Command command;
    command.type = Command::Type::SetBypass;
    command.moduleIndex = moduleIndex;
    command.value = bypassed ? 1.0f : 0.0f;

    return chain().pushCommand(command);
}

bool LiveEngine::toggleBypass(std::size_t firstModule, std::size_t moduleCount)
{
    if (firstModule >= chain().size() || !moduleCount || moduleCount > chain().size() - firstModule)
        return false;
    Command command;
    command.type = Command::Type::ToggleBypass;
    command.moduleIndex = firstModule;
    command.moduleCount = moduleCount;
    return chain().pushCommand(command);
}

bool LiveEngine::resetModule(std::size_t moduleIndex)
{
    Command command;
    command.type = Command::Type::Reset;
    command.moduleIndex = moduleIndex;

    return chain().pushCommand(command);
}

float LiveEngine::inputPeak() const
{
    return m_inputPeak.load(std::memory_order_relaxed);
}

float LiveEngine::outputPeak() const
{
    return m_outputPeak.load(std::memory_order_relaxed);
}

double LiveEngine::sampleRate() const
{
    return m_device.sampleRate();
}

std::size_t LiveEngine::channelCount() const
{
    return m_device.channelCount();
}

std::string LiveEngine::deviceName() const
{
    return m_device.deviceName();
}

std::string LiveEngine::captureDeviceName() const
{
    return m_device.captureDeviceName();
}

std::string LiveEngine::lastError() const
{
    return m_startError.empty() ? m_device.lastError() : m_startError;
}

std::size_t LiveEngine::processedBlocks() const
{
    return m_device.processedBlocks();
}

std::uint64_t LiveEngine::lastCallbackMicros() const
{
    return m_device.lastCallbackMicros();
}

std::uint64_t LiveEngine::maxCallbackMicros() const
{
    return m_device.maxCallbackMicros();
}

std::size_t LiveEngine::overBudgetBlocks() const
{
    return m_device.overBudgetBlocks();
}

std::size_t LiveEngine::rerouteCount() const
{
    return m_device.rerouteCount();
}

std::size_t LiveEngine::interruptionCount() const
{
    return m_device.interruptionCount();
}

void LiveEngine::processBlock(float* output,
                              const float* input,
                              std::size_t frameCount,
                              std::size_t channelCount)
{
    if (output == nullptr || channelCount == 0)
    {
        return;
    }

    // Se o driver pedir mais do que reservamos, processamos o que cabe e
    // silenciamos o resto. Redimensionar aqui seria alocar na thread de
    // áudio — o remédio seria pior que a doença.
    const std::size_t frames = std::min(frameCount, m_maxFrames);

    m_monoBuffer.resize(frames);

    // Só copia o sinal seco se alguém for de fato usá-lo — o reamp ou o
    // afinador. Uma checagem atômica por bloco é mais barata que copiar
    // `frames` amostras à toa no caso comum, em que nenhum dos dois está
    // ligado.
    const bool recordingDry = m_reampRecorder.isRecording();
    const bool tuning = m_tunerEnabled.load(std::memory_order_relaxed);
    const bool capturingDry = recordingDry || tuning;

    if (capturingDry)
    {
        m_dryBuffer.resize(frames);
    }

    // Desintercala: pega o primeiro canal de entrada. Uma guitarra entrega um
    // sinal só, e é dele que a cadeia mono precisa.
    if (input != nullptr)
    {
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            m_monoBuffer[frame] = cleanAudioSample(input[frame * channelCount]);
        }
    }
    else
    {
        // Sem entrada, alimentamos silêncio. Um delay com eco pendente ainda
        // devolve som, e é assim que se ouve a cauda de um efeito.
        std::fill(m_monoBuffer.begin(), m_monoBuffer.end(), 0.0f);
    }

    // O loop de DI grava a entrada ou a SUBSTITUI pelo take, antes de
    // qualquer outra coisa: daqui em diante, "a entrada" é o que ele deixou
    // em m_monoBuffer — inclusive para o afinador, o reamp e o medidor.
    m_diLooper.process(m_monoBuffer.data(), frames);

    // A pista da guitarra grava esta mesma entrada ou, com a música tocando, a
    // troca pela tomada escolhida.
    m_practiceSession.processInput(m_monoBuffer.data(), frames, chain().latencySamples());

    float entrada = 0.0f;
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        entrada = std::max(entrada, std::fabs(m_monoBuffer[frame]));
    }

    if (capturingDry)
    {
        std::copy(m_monoBuffer.begin(), m_monoBuffer.end(), m_dryBuffer.begin());
    }

    // O afinador lê o sinal seco e não o altera (process() é passthrough).
    // Na borda de "acabou de ligar", descarta a janela antiga para não
    // mostrar uma nota de minutos atrás.
    if (tuning)
    {
        if (!m_tunerWasEnabled)
        {
            m_tuner.reset();
        }

        m_tuner.process(m_dryBuffer);
    }

    m_tunerWasEnabled = tuning;

    // Molda a captacao antes do primeiro pedal/ampli. A copia seca para o
    // afinador e o reamp ja foi feita, portanto continua sendo a DI real.
    // O loop de DI tambem fica antes daqui: o take e gravado sem a
    // simulacao e, ao tocar, passa por ela — da para comparar single e
    // humbucker sobre o mesmo riff.
    m_pickupSimulator.process(m_monoBuffer);

    // A cadeia modifica m_monoBuffer NO LUGAR — é por isso que o sinal seco
    // precisa ter sido copiado ANTES desta linha. Depois dela, m_monoBuffer
    // já é o sinal processado, não existe mais uma cópia do original.
    const bool stereoOutput = channelCount >= 2;
    if (stereoOutput)
    {
        m_stereoBuffer.resize(frames);
        m_rigs.process(m_monoBuffer, &m_stereoBuffer);
        // O reamp continua mono. Daqui em diante o estéreo é centro
        // (m_monoBuffer) e diferença (m_stereoBuffer): a prática soma a faixa
        // nos dois, e o clique só no centro.
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            const float left = cleanAudioSample(m_monoBuffer[frame]);
            const float right = cleanAudioSample(m_stereoBuffer[frame]);
            m_monoBuffer[frame] = 0.5f * (left + right);
            m_stereoBuffer[frame] = right - left;
        }
    }
    else
    {
        m_rigs.process(m_monoBuffer, nullptr);
        for (float& sample : m_monoBuffer)
            sample = cleanAudioSample(sample);
    }

    // Fase 18: alimenta as duas tracks (seca e processada) do reamp, se
    // alguém estiver gravando. pushBlock() não faz nada e não bloqueia se
    // não houver gravação em andamento.
    if (recordingDry)
    {
        m_reampRecorder.pushBlock(m_dryBuffer.data(), m_monoBuffer.data(), frames);
    }

    // Fase 19: mistura a backing track e o clique do metrônomo por cima do
    // sinal já processado, e grava a sessão se isRecording(). Roda DEPOIS
    // do ReampRecorder de propósito — ver o comentário em
    // LiveEngine::practiceSession().
    m_practiceSession.process(m_monoBuffer, stereoOutput ? &m_stereoBuffer : nullptr);

    // Afinando em mudo: silencia a saída, mas só DEPOIS de tudo acima —
    // uma gravação em andamento continua recebendo o sinal normalmente.
    if (tuning && m_tunerMuted.load(std::memory_order_relaxed))
    {
        std::fill(m_monoBuffer.begin(), m_monoBuffer.end(), 0.0f);
        if (stereoOutput)
            std::fill(m_stereoBuffer.begin(), m_stereoBuffer.end(), 0.0f);
    }

    float saida = 0.0f;
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        const float mid = m_monoBuffer[frame];
        const float side = stereoOutput ? 0.5f * m_stereoBuffer[frame] : 0.0f;
        saida = std::max(saida, std::max(std::fabs(mid - side), std::fabs(mid + side)));
    }

    // Decaimento: o pico antigo cai um pouco a cada bloco, e o novo só o
    // substitui se for maior. Sem isso o medidor travaria no maior pico de
    // sempre; com decaimento rápido demais, ele piscaria e não daria para ler.
    constexpr float kDecay = 0.85f;

    const float picoEntrada = std::max(entrada, m_inputPeak.load(std::memory_order_relaxed) * kDecay);
    const float picoSaida = std::max(saida, m_outputPeak.load(std::memory_order_relaxed) * kDecay);

    m_inputPeak.store(picoEntrada, std::memory_order_relaxed);
    m_outputPeak.store(picoSaida, std::memory_order_relaxed);

    // Reintercala: pares L/R.
    for (std::size_t frame = 0; frame < frames; ++frame)
    {
        const float mid = m_monoBuffer[frame];
        const float side = stereoOutput ? 0.5f * m_stereoBuffer[frame] : 0.0f;

        for (std::size_t channel = 0; channel < channelCount; ++channel)
        {
            output[frame * channelCount + channel] = cleanAudioSample(mid + (channel % 2 == 0 ? -side : side));
        }
    }

    // Loudness, true peak e espectro do que sai de fato (L e R do driver).
    m_analyzer.process(output, channelCount > 1 ? output + 1 : nullptr, frames, channelCount);

    // Zera o que sobrou, se o driver pediu mais do que conseguimos processar.
    for (std::size_t frame = frames; frame < frameCount; ++frame)
    {
        for (std::size_t channel = 0; channel < channelCount; ++channel)
        {
            output[frame * channelCount + channel] = 0.0f;
        }
    }
}
