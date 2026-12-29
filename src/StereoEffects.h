#pragma once

#include <cstddef>
#include <vector>

#include "AudioModule.h"
#include "Chorus.h"
#include "Reverb.h"
#include "SmoothedValue.h"

// Efeitos estéreo (Marco 15): três módulos que recebem L e R e devolvem
// canais diferentes. Ver AudioModule::isStereo() e docs/efeitos-estereo.md.
//
// A REGRA DE OURO: SOMAR EM MONO SEM CANCELAR
// Muita gente ouve por uma caixa só, ou por um PA somado em mono. Um efeito
// que fica "largo" invertendo a fase de um lado some nessa soma. Os três
// aqui ganham largura só com DIFERENÇAS DE TEMPO entre canais (LFOs
// opostos, ecos alternados, caudas com comprimentos diferentes), nunca com
// inversão de polaridade. Por isso a média L+R mantém o som inteiro; os
// testes medem isso.
//
// O CONTROLE WIDTH
// Os dois com width (chorus e hall) misturam os dois "lados" processados:
//
//     L = seco·(1 − mix) + mix·(A·(1 + width)/2 + B·(1 − width)/2)
//     R = seco·(1 − mix) + mix·(B·(1 + width)/2 + A·(1 − width)/2)
//
// width 0 deixa L igual a R (a média dos dois lados); width 1 separa.

// Chorus com o LFO do canal direito meia volta à frente: quando o atraso de
// um lado cresce, o do outro diminui. Somados em mono, os dois desafinados
// opostos se compensam e sobra um chorus suave, sem buraco.
//
// O parâmetro interno voice escolhe a cópia. Zero, o padrão, é a do CE-2, com
// atraso curto, que tira corpo das cordas graves. Um é a de um rack digital:
// 12 ms de atraso, e uma mistura que mantém o volume (seco e molhado pela raiz
// da proporção).
class StereoChorus : public AudioModule
{
public:
    StereoChorus();

    const char* name() const override;
    bool isStereo() const override { return true; }
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

private:
    void render(const float* inLeft, const float* inRight, float* outLeft, float* outRight, std::size_t frames);

    Chorus m_left, m_right;
    std::vector<float> m_wetLeft, m_wetRight, m_mono;
    SmoothedValue m_mix, m_width;
};

// Delay pingue-pongue: o primeiro eco sai à esquerda, o segundo à direita,
// e assim por diante, cada volta multiplicada pelo feedback. Em mono, os ecos
// se intercalam numa linha só, nenhum some.
//
// A voz 0 é a dos presets salvos: Mix linear, que baixa a guitarra ao ligar, e
// Time que salta. A voz 1 usa o Mix de potência igual e cruza do tempo antigo
// para o novo em 30 ms, como os outros ecos (ver Delay.h). A troca de voz vale
// no próximo prepare().
class PingPongDelay : public AudioModule
{
public:
    PingPongDelay();

    const char* name() const override;
    bool isStereo() const override { return true; }
    double tailSilenceSeconds() const override;
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

private:
    void updateTargets();
    void tick(float inLeft, float inRight, float& outLeft, float& outRight);

    double m_sampleRate = 48000.0;
    std::vector<float> m_left, m_right;
    std::size_t m_write = 0;
    std::size_t m_delay = 1, m_next = 1, m_wanted = 1;
    SmoothedValue m_feedback, m_mix;
    bool m_equalPower = false;
    int m_fadeLength = 1, m_fadeLeft = 0;
    float m_appliedMix = -1.0f, m_dryGain = 1.0f, m_wetGain = 0.0f;
};

// Reverb de sala grande com duas caudas: o canal direito usa combs e
// allpasses 23 amostras mais longos (o stereospread do Freeverb), então as
// reflexões dos dois lados não coincidem e o espaço se abre. A voz 1 usa o
// salão do SpaceReverb no lugar dos combs; a voz 0 é a dos presets salvos.
class StereoHall : public AudioModule
{
public:
    StereoHall();

    const char* name() const override;
    bool isStereo() const override { return true; }
    double tailSilenceSeconds() const override { return SpaceReverb::kSilenceSeconds; }
    void prepare(double sampleRate, int blockSize) override;
    void reset() override;
    void process(std::vector<float>& buffer) override;
    void processStereo(std::vector<float>& left, std::vector<float>& right) override;

private:
    void tick(float inLeft, float inRight, float& outLeft, float& outRight);
    SpaceReverb::Controls spaceControls() const;

    int m_voice = 0;
    SpaceReverb m_space;

    Reverb m_left, m_right;
    SmoothedValue m_mix, m_width;
};
