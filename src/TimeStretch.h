#pragma once

#include <vector>

// Muda a duração de um áudio sem mudar o tom: é o que deixa a faixa de
// prática mais lenta para estudar um trecho difícil.
//
// ORIGEM
// Portado do SoundCraft (soundcraft-dsp/src/offline.rs, time_stretch, licença
// MIT, ver third_party/SOUNDCRAFT_DSP_LICENSE-MIT).
//
// COMO FUNCIONA: WSOLA
// Tocar mais devagar só esticando as amostras abaixaria o tom, como um disco
// em rotação menor. O WSOLA (waveform-similarity overlap-add) recorta o
// original em janelas de 40 ms com sobreposição de metade e as recola num
// espaçamento diferente. Copiar janelas no lugar exato de cada uma faria a
// forma de onda emendar fora de fase e "chiar"; por isso cada janela nova
// procura, numa vizinhança de ±10 ms do lugar nominal, o trecho que melhor
// continua a janela anterior (maior correlação normalizada). As janelas são
// Hann, e no fim o resultado é dividido pela soma das janelas.
//
// Roda fora da thread de áudio: uma faixa de 4 minutos leva da ordem de um
// segundo.
//
// ratio = duração nova / duração original, limitado a 0,1..10. ratio 2 toca
// na metade da velocidade.
std::vector<float> timeStretch(const std::vector<float>& input, double ratio, double sampleRate);

// O mesmo para dois sinais que andam juntos, como o centro e a diferença de
// uma faixa estéreo. O primeiro escolhe os recortes e o segundo usa os mesmos:
// esticar cada um por conta própria deixaria os lados fora de fase. Os dois
// precisam ter o mesmo tamanho; são trocados pelo resultado.
void timeStretchPair(std::vector<float>& guide, std::vector<float>& follower, double ratio, double sampleRate);
