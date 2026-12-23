#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "AudioModule.h"
#include "SmoothedValue.h"

// Auto Pan: leva o sinal de um lado ao outro com um LFO ou com o envelope.
//
// ORIGEM
// Portado do SoundCraft (soundcraft-guitar/crates/dsp/src/plugins/
// auto_pan.rs, AutoPan; licença MIT, ver
// third_party/SOUNDCRAFT_DSP_LICENSE-MIT). O original segue o andamento do
// host (rate em BPM, duração em notas, gatilho Beat Clock). Aqui não há
// andamento: rate é livre, em Hz, e o Beat Clock saiu. O padrão (0,5 Hz) é
// o do original: 120 BPM, um ciclo por compasso.
//
// COMO FUNCIONA
// A posição é position·(1 − depth) + modulador·depth, com o modulador em
// −1..1 (LFO ou envelope acima do threshold). Lei de potência constante:
//
//     θ = (posição + 1)·π/4      L = l·√2·cos θ      R = r·√2·sen θ
//
// No centro os dois ganhos valem 1, então um sinal estéreo passa intacto;
// um sinal igual nos dois lados atravessa o campo com potência constante
// (L² + R² não muda). Uma rampa de 2 ms na posição tira o clique da onda
// quadrada.
//
// A SOMA MONO
// Com a mesma entrada x nos dois lados, (L + R)/2 = x·(cos θ + sen θ)/√2:
// 0 dB no centro e −3 dB num extremo. Com depth 1, a soma mono oscila no
// máximo 3 dB, no dobro do rate, e nunca cancela. process() (saída mono e
// trechos paralelos) entrega exatamente essa soma, o que uma caixa só
// tocaria. O original, num canal só, aplicaria apenas o ganho de saída;
// aqui vale o contrato do AudioModule (ver isStereo()).
//
// GATILHOS (trigger)
//   0 Free      o LFO gira sem parar.
//   1 Single    um ciclo a partir do reset() e para no fim do caminho.
//   2 Envelope  um ciclo cada vez que o envelope cruza o threshold; rearma
//               depois de release ms abaixo dele.
//   3 Manual    um ciclo a cada mudança do parâmetro retrigger.
class AutoPan : public AudioModule
{
public:
    AutoPan();

    const char* name() const override;
    bool isStereo() const override { return true; }
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

    // Forma do LFO em t (0..1 do ciclo), de −1 (início do caminho) a 1.
    static float waveAt(int shape, float t);

private:
    void restart();
    // right nulo: entrada mono, sai a soma (L + R)/2 em left.
    void run(float* left, float* right, std::size_t frames);

    double m_sampleRate = 48000.0;
    // Fase em double: nas taxas mais lentas um passo em float se perde.
    double m_phase = 0.0;
    bool m_holding = false;
    float m_envelope = 0.0f;
    bool m_armed = true;
    std::uint64_t m_below = 0;
    int m_lastTrigger = 0;
    bool m_lastRetrigger = false;
    float m_position = 0.0f, m_positionCoef = 0.0f;
    bool m_snapPosition = true;
    SmoothedValue m_output, m_depth, m_offset;
};
