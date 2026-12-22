#pragma once

#include <atomic>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// ParallelMarker — os marcadores que abrem, dividem e fecham um trecho de
// caminhos paralelos dentro da fila do ModuleChain (vários amps, cada um
// com a sua caixa, como no AmpliTube).
//
// POR QUE MARCADORES NUMA FILA, E NÃO UM GRAFO
// O AudioGraph faz qualquer roteamento, mas o motor ao vivo, os presets, o
// MIDI e a GUI endereçam tudo por posição numa lista plana de módulos.
// Trocar isso tudo seria reescrever o projeto. Com marcadores, a lista
// continua plana — o trecho paralelo é só uma faixa dela:
//
//     stomps  Split  AmpA CabA  Branch  AmpB CabB  Branch  AmpC CabC  Merge  rack
//             |--- caminho A ---|------ caminho B ---|--- caminho C ---|
//
// e quem sabe rotear é o ModuleChain (ver process() lá): no Split ele
// guarda uma cópia do sinal; em cada Branch soma o caminho que terminou
// num acumulador e devolve a cópia para o próximo; no Merge entrega a soma.
// O próprio process() do marcador não faz nada.
//
// O MIXER DE CADA CAMINHO MORA NO MARCADOR QUE O ABRE
// Split e Branch têm level (0 a 2), pan (-1 L a +1 R) e invert
// (inversão de polaridade). Inverter importa de verdade: dois amps
// com caixas e microfones diferentes chegam com fases diferentes, e somá-
// los pode cancelar o grave — num rig real, o técnico inverte um deles.
// Merge não tem parâmetros.
// O centro mantém ganho unitário em L e R, preservando presets antigos;
// nas pontas, o lado oposto vai a zero. process() mono ignora o panorama.
//
// Desligar (bypass) o Split ou um Branch silencia aquele caminho — e o
// ModuleChain nem processa os módulos dele, o que economiza CPU.
class ParallelMarker : public AudioModule
{
public:
    enum class Kind
    {
        Split,
        Branch,
        Merge
    };

    explicit ParallelMarker(Kind kind);

    bool solo() const { return m_solo.load(std::memory_order_relaxed); }
    void setSolo(bool on) { m_solo.store(on && m_kind != Kind::Merge, std::memory_order_relaxed); }

    Kind kind() const;

    // Split e Branch: volume, inversão de polaridade e panorama L/R.
    void setLevel(float level);
    float level() const;
    void setInvert(bool invert);
    bool invert() const;
    void setPan(float pan);
    float pan() const;

    // Soma lane, com o volume (suavizado) e a fase deste caminho, em sum.
    // Chamada pelo ModuleChain quando o caminho termina. Não aloca.
    void addLaneTo(const std::vector<float>& lane, std::vector<float>& sum);
    void addLaneToStereo(const std::vector<float>& lane, std::vector<float>& mono,
                         std::vector<float>& left, std::vector<float>& right);

    const char* name() const override;

    void prepare(double sampleRate, int blockSize) override;
    void startSceneRamp(int samples) override;
    void reset() override;

    // Não faz nada: o roteamento é do ModuleChain.
    void process(std::vector<float>& buffer) override;

private:
    float targetGain() const;

    std::atomic<bool> m_solo{false};
    Kind m_kind;

    // Ganho com sinal: level, negativo se invert. Suavizado para girar o
    // volume ou inverter a fase sem estalo.
    SmoothedValue m_smoothedGain;
    SmoothedValue m_smoothedLeft;
    SmoothedValue m_smoothedRight;
};
