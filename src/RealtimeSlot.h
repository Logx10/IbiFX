#pragma once

#include <atomic>
#include <memory>
#include <thread>
#include <utility>

// RealtimeSlot — um objeto que a thread de controle troca enquanto a thread de
// áudio o usa, sem parar o som e sem trava no callback.
//
// A thread de áudio avisa qual objeto está usando (m_inUse) e confere se ele
// ainda é o atual. Quem troca publica o novo e espera o aviso sumir: no pior
// caso, o resto de um trecho de um bloco. Só a thread de controle libera
// memória. Uma thread de controle e uma de áudio, não mais que isso.
template <class T>
class RealtimeSlot
{
public:
    RealtimeSlot() = default;
    RealtimeSlot(const RealtimeSlot&) = delete;
    RealtimeSlot& operator=(const RealtimeSlot&) = delete;

    // Controle: publica `next` (ou nada) e devolve o anterior, que a thread de
    // áudio já não toca mais.
    std::shared_ptr<T> swap(std::shared_ptr<T> next)
    {
        std::shared_ptr<T> previous = std::exchange(m_owned, std::move(next));
        m_current.store(m_owned.get());
        while (previous && m_inUse.load() == previous.get()) std::this_thread::yield();
        return previous;
    }

    // Controle: o objeto publicado.
    const std::shared_ptr<T>& get() const { return m_owned; }

    // Áudio: o objeto atual, válido até release().
    T* acquire()
    {
        T* current = m_current.load();
        for (;;)
        {
            m_inUse.store(current);
            T* const again = m_current.load();
            if (again == current) return current;
            current = again;
        }
    }
    void release() { m_inUse.store(nullptr); }

private:
    std::shared_ptr<T> m_owned;
    std::atomic<T*> m_current{nullptr};
    std::atomic<T*> m_inUse{nullptr};
};
