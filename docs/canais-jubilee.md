# Canais do Brit Silver

O Brit Silver tinha só o canal Lead. Agora o painel traz os três modos do
2555, na chave **Channel**, e o **Lead Master**. O módulo é o `JubileePreamp`.

| Canal | Como é feito |
|---|---|
| Lead | o relé aterra o ponto S; V1B amplifica tudo e bate nos LEDs |
| Rhythm | o relé aterra os LEDs e solta S, que realimenta V1B |
| Rhythm Clip | o Rhythm, com os dois diodos ligados |

## Circuito

| Trecho | Valores |
|---|---|
| V1A | placa de 100k, cátodo de 2,7k com 680 nF |
| Até o Gain | 22 nF |
| Gain | 1M log, bright de 1 nF |
| V1B | 100k na grade, placa de 100k com 470 pF, cátodo de 1,5k com 10 µF |
| Realimentação de V1B | 22 nF, 220k até o ponto S, 220k até a grade |
| De S a V2A | 110k; na grade, 47k em série com 2,2 nF e dois 1N4007 |
| V2A | placa de 100k, cátodo de 1,5k sem capacitor, 1M de realimentação |
| Loop | 100k e 10k, 100 nF, 1M |
| V2B | placa de 220k, cátodo de 470 Ω sem capacitor, direto no EQ |

No Lead, a placa de V1B passa por 47k até os LEDs (1 nF ao terra) e daí ao Lead
Master de 220k, com 47k do cursor à grade de V2A. No Rhythm, o relé solta S e
aterra os LEDs: V1B passa a ter realimentação e amplifica umas 4 vezes. Rhythm
Clip liga S aos 1N4007.

Fonte: [Marshall 2555 STD, rev. 3, 6/6/1988](https://www.drtube.com/schematics/marshall/2555amp.gif).

Escolhas nossas:

- **Tensões do pré** calculadas (336 e 355 V); o desenho não traz.
- **Lead Master** só age no Lead. No amp ele também carrega um pouco o Rhythm.
- **Gain de fábrica em 0,35**: distorce perto do que distorcia em 0,5.
- **Escala da entrada e da saída, corte de 20 Hz, reforço de 2 dB em 120 Hz e
  queda de agudo em 5,5 kHz** (8 kHz no Lead), ajustados pela medição abaixo. Os
  filtros ficam no lugar do acoplamento e do transformador de saída, que o
  `PowerAmp` não modela. O reforço e a queda mais cedo vieram da primeira
  escuta, que achou o Rhythm mais anasalado que a referência.
- **Entrada do Rhythm 43% mais baixa** que a do Rhythm Clip, com o mesmo volume
  na saída. Na segunda escuta, o fim das notas soava rasgado: o pré sujava antes
  do original e sobravam até 3 dB acima de 7 kHz. Agora sobra 1 dB.

## Conferência com outro simulador

Só o amp, sem caixa, com a mesma guitarra e os botões de tom no meio. O Gain
foi comparado com o cursor na mesma resistência, porque a curva do botão de lá
é outra. Diferença de timbre em dB:

| Gain da referência | 3 | 5 | 7 | 10 |
|---|---:|---:|---:|---:|
| Rhythm | 0,8 | 0,8 | 0,8 | 0,8 |
| Rhythm Clip | 1,1 | 1,2 | 1,3 | 1,1 |
| Lead | 0,8 | 0,5 | 0,7 | 1,1 |
| Lead anterior, sem o esquema | 6,6 | 3,2 | 2,0 | 2,6 |

- **Distorção no Rhythm**, senoide de 196 Hz a −12 dBFS: 2,5% contra 0,9% com o
  Gain em 5, e 23% contra 21% em 10.
- **Bass, Middle e Treble** de 0 a 10 ficam quase sempre a menos de 1 dB da
  referência por faixa. O **Presence** de lá reforça mais: +10 dB contra +3 no
  topo da faixa medida, em 10.
- **Lead Master** em 10 sobe 8,4 dB sobre o meio do curso, contra 9,9 da
  referência.
- **Fim das notas no Lead:** a receita anterior guardava uns 25% de distorção
  quase até o silêncio. Pelo esquema, a nota limpa enquanto morre.

## Presets e custo

Presets antigos abrem no Lead novo, com o Gain convertido para uma quantidade de
distorção parecida e o volume compensado, também nas cenas. O timbre muda. Se
alguém mexeu à mão num valor sem botão, a cadeia antiga fica como está.

Channel e Lead Master não existem na arte do amp e aparecem só no painel de
controles.

O amp inteiro usa 6,2% de um núcleo no Lead e 4,2% no Rhythm (antes, 2,1% com a
receita). A troca entre canais leva 10 ms.
