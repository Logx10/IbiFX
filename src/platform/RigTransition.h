#pragma once

#include "ModuleProfiler.h"
#include "Preset.h"

#include <atomic>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Um produtor de controle (a interface) e um consumidor de áudio.
// Só process() roda no callback. Cada montagem possui as próprias filas,
// buffers de roteamento, estados estéreo e medições.
class RigTransition
{
public:
    struct Request
    {
        Preset preset;
        std::string path; // se preenchido, o preparador lê o preset do disco
        int fadeMs = 20;
    };

    struct Result
    {
        Preset preset;
        std::string path;
        std::string error;
        // IRs e modelos que não existem. O rig toca com esses módulos em
        // passagem direta e guarda os caminhos.
        std::vector<std::string> missing;
    };

    // Referências do controle expiram quando poll() confirma a troca.
    ModuleChain& chain() { return m_current->chain; }
    const ModuleChain& chain() const { return m_current->chain; }
    ModuleProfiler& profiler() { return m_current->profiler; }
    const ModuleProfiler& profiler() const { return m_current->profiler; }

    // prepare e stop exigem o dispositivo parado.
    void prepare(double rate, int blockSize, std::size_t maxFrames);
    void stop();
    void request(Request request);
    bool busy() const { return m_next || m_worker.valid() || m_queued.has_value(); }
    bool tailActive() const { return m_tail.load(std::memory_order_acquire) != nullptr; }
    bool awaitingAudio() const { return m_next.has_value(); }
    std::optional<Result> poll();

    // A entrada é mono. Quando right está presente, ambos os canais
    // recebem exatamente a mesma rampa, inclusive com blocos variáveis.
    void process(std::vector<float>& left, std::vector<float>* right);

private:
    struct Config
    {
        double rate = 0;
        int blockSize = 0;
        std::size_t maxFrames = 0;
    };

    struct PreparedRig
    {
        ModuleChain chain;
        ModuleProfiler profiler;
        std::size_t fadeFrames = 0;
        void prepare(Config config);
        void render(std::vector<float>& left, std::vector<float>* right);
    };

    struct Candidate
    {
        Result result;
        std::unique_ptr<PreparedRig> rig;
    };

    void launch(Request request);
    static Candidate build(Request request, Config config);

    // Controle. O trabalhador só recebe cópias de dados e configuração.
    Config m_config;
    std::unique_ptr<PreparedRig> m_current = std::make_unique<PreparedRig>();
    std::unique_ptr<PreparedRig> m_retired;
    std::optional<Candidate> m_next;
    std::future<Candidate> m_worker;
    std::optional<Request> m_queued;

    // Publicação e confirmação. A posse nunca passa pelo callback.
    static_assert(std::atomic<PreparedRig*>::is_always_lock_free);
    static_assert(std::atomic<bool>::is_always_lock_free);
    std::atomic<PreparedRig*> m_published{nullptr};
    std::atomic<PreparedRig*> m_tail{nullptr};
    std::atomic<bool> m_finished{false};

    // Exclusivos do áudio durante a reprodução.
    PreparedRig* m_audio = m_current.get();
    PreparedRig* m_incoming = nullptr;
    std::size_t m_position = 0;
    ModuleChain::TailRoute m_route;
    TailDecay m_decay;
    std::vector<float> m_gains;
    void mixTail(PreparedRig& old, std::vector<float>& left, std::vector<float>* right);
    std::vector<float> m_left, m_right;
};
