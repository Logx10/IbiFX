#pragma once

#include <cstddef>
#include <vector>

// TempoDetector — descobre o BPM de uma música e onde cai a batida.
//
// ORIGEM
// A primeira etapa (achar os ataques) é um porte do detect_transients do
// SoundCraft (soundcraft-dsp/src/offline.rs, licença MIT, ver
// third_party/SOUNDCRAFT_DSP_LICENSE-MIT). O BPM não vem de lá: o
// beat_detective do original usa a distância mediana entre ataques vizinhos,
// que numa levada com chimbal em colcheias mede a colcheia, e não a batida.
//
// COMO FUNCIONA
// 1. ATAQUES. O espectro é medido a cada ~5 ms em bandas de 1/24 de oitava,
//    em escala log. Quanto ele SOBE de uma medida para a outra (spectral
//    flux) forma uma curva que dá um pico a cada nota ou batida. Cada banda é
//    comparada com a maior das vizinhas, para um vibrato não contar como nota.
// 2. PERIODICIDADE. A curva é comparada com ela mesma atrasada
//    (autocorrelação). Se a música repete a cada 0,5 s, o atraso de 0,5 s
//    casa bem, e os de 1, 1,5 e 2 s também: um andamento ganha pontos pela
//    soma desses múltiplos. Metade e dobro casam quase igual, então um peso
//    suave favorece andamentos médios (perto de 112), como uma pessoa faz ao bater o pé.
// 3. BATIDAS. Com o período aproximado, uma programação dinâmica (Ellis,
//    "Beat Tracking by Dynamic Programming", 2007) escolhe a sequência de
//    batidas que cai nos ataques fortes sem se afastar do período. Ela
//    acompanha uma banda que acelera ou atrasa.
// 4. BPM FINAL. Uma reta pelas batidas dá o BPM com precisão bem maior que a
//    da etapa 2, porque o erro se dilui na música inteira.
//
// O QUE ELE NÃO SABE
// - Metade ou dobro: 75 e 150 BPM podem ser a mesma música. Por isso a tela
//   precisa dos botões de metade e dobro.
// - Qual batida é o "1" do compasso: firstBeatSeconds é uma batida, não
//   necessariamente a primeira do compasso.
//
// Roda fora da thread de áudio: aloca e percorre a faixa inteira.
struct TempoEstimate
{
    // 0 quando não deu para achar um andamento (silêncio, ruído, áudio curto).
    double bpm = 0.0;

    // Primeira batida da grade regular, em segundos a partir do início.
    double firstBeatSeconds = 0.0;

    // De 0 a 1: quanto a curva de ataques se repete no período achado.
    double confidence = 0.0;

    // true: uma grade fixa de BPM acompanha a faixa inteira. false: a banda
    // varia (gravação ao vivo), e bpm é a média.
    bool steady = false;

    // As batidas achadas, em segundos, seguindo as variações da música.
    std::vector<double> beats;

    bool found() const { return bpm > 0.0; }
};

TempoEstimate detectTempo(const std::vector<float>& mono, double sampleRate);

// Início de cada ataque, em amostras, em ordem. sensitivity de 0 a 1: mais
// alto acha mais.
std::vector<std::size_t> detectOnsets(const std::vector<float>& mono, double sampleRate, float sensitivity = 0.5f);
