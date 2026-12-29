# Efeitos estéreo

Marco 15 do [plano](plano-evolucao-dsp.md). Três efeitos de rack que deixam
o canal esquerdo diferente do direito, sem sumir quando alguém escuta em mono.

| Equipamento | Módulo | O que faz | Controles |
|---|---|---|---|
| Stereo Chorus (`rack.stereo-chorus`) | `StereoChorus` | Um chorus por lado, com os LFOs em oposição: quando um atraso cresce, o outro diminui. | Rate, Depth, Mix, Width |
| Ping-Pong Delay (`rack.ping-pong`) | `PingPongDelay` | Ecos alternados: o primeiro à esquerda, o segundo à direita, e assim por diante. | Time, Feedback, Mix |
| Stereo Hall (`rack.stereo-hall`) | `StereoHall` | Salão do `SpaceReverb`: reflexões e linhas diferentes em cada lado. Presets salvos antes usam os dois reverbs de combs, com linhas 23 amostras mais longas no lado direito. | Decay, Damping, Mix, Width |
| Room e Hall (`rack.room`, `rack.hall`) | `Reverb`, vozes 1 e 2 | Sala e salão do `SpaceReverb`. Presets salvos antes continuam mono, na voz 0. | Decay, Damping, Mix |

O código fica em `src/StereoEffects.h/.cpp`. A biblioteca mostra os três na
aba Rack, com a etiqueta **L·R**.

## Por que não cancelam em mono

Um efeito pode parecer largo invertendo a fase de um lado. Somado em mono
(uma caixa só, um PA, um celular), esse som some. Aqui a largura vem só de
diferenças de tempo entre os lados: LFOs opostos, ecos alternados e caudas
com comprimentos diferentes. Nenhum lado é invertido.

**Width** mistura os dois lados processados. Com 0, L e R ficam iguais; com
1, ficam separados. A soma mono não muda com o width.

## Onde colocar na cadeia

Depois do amp e do gabinete. Um efeito estéreo abre os dois canais, e cada
módulo que vem depois dele passa a rodar duas vezes, uma por lado. Um amp
depois de um chorus estéreo custa o dobro.

Regras da cadeia (`ModuleChain`):

- Fora de um caminho paralelo, o efeito estéreo abre L e R daqui em diante,
  como faz o Merge. Os módulos seguintes ganham uma cópia para o canal
  direito.
- Dentro de um caminho paralelo, o efeito usa a sua versão mono, porque os
  caminhos são mono até o Merge.
- Desligado (bypass), o efeito deixa L e R iguais ao sinal seco.
- A saída mono (`process()`) é a mesma conta: no chorus e no hall, a média
  de L e R; no ping-pong, os ecos dos dois lados juntos, cada um no volume
  cheio.

## Medições

Teste `tests/test_stereo_effects.cpp` (CTest `stereo_effects`). O sinal é
ruído filtrado. Ruído atrasado não se parece com o original, então dois
lados independentes perdem exatamente 3 dB somados em mono. Perder mais que
isso indicaria cancelamento.

| Efeito | Correlação L/R | Soma mono | Só molhado: correlação | Só molhado: soma mono |
|---|---|---|---|---|
| Chorus | 0,55 | −1,1 dB | 0,04 | −2,8 dB |
| Ping-pong, `voice` 0 | 0,85 | −0,4 dB | −0,02 | −3,1 dB |
| Hall | 0,79 | −0,5 dB | 0,07 | −2,7 dB |

O limite do teste é −3,5 dB. Com um acorde parado (sol, si, ré), nos ajustes
de fábrica: chorus −0,4 dB, hall −0,8 dB, ping-pong −0,1 dB.

Um acorde parado num efeito 100% molhado pode perder mais em mono: até 8 dB
no hall e 3,7 dB no chorus com Depth no máximo. As notas chegam em fases
diferentes nos dois lados. Isso acontece em qualquer reverb ou chorus
estéreo. Na mistura normal, o som seco segura o centro.

O chorus de cada lado tem um LFO triangular, e o direito começa meia volta à
frente. O pedal novo usa a voz 1: atraso de 12 ms, com até 4 ms para cada
lado, e mistura que mantém o volume. Presets antigos ficam na voz 0, o modelo
de BBD do Blue Chorus (3,7 a 6,2 ms). A tabela acima é da voz 0. Na voz 1, a
correlação é 0,52 e a soma mono perde 1,2 dB; só molhado, 0,02 e 2,9 dB. Veja a
[comparação](plano-revisao-pedais.md#stereo-chorus-com-o-atraso-de-rack).

O teste também confere:

- com width 0, L é igual a R, amostra por amostra;
- com mix 0, os dois lados devolvem o seco;
- os ecos do ping-pong: esquerda em T, direita em 2T com o feedback,
  esquerda em 3T;
- dentro da cadeia, o efeito soa igual ao módulo avulso, e um delay comum
  depois dele mantém L e R diferentes;
- a rota da cauda na troca de rig começa no lugar certo, já em estéreo.

A paridade WASM × nativo (`tests/engine-parity.test.mjs`) tem um rig com os
três efeitos e um slapback depois deles. O erro fica abaixo de −110 dB, e L−R
fica perto de 12 dB do RMS.

Custo no M4 (Release, blocos de 128 a 48 kHz): chorus 2,4 µs, hall 1,2 µs,
ping-pong 0,4 µs por bloco. O prazo do bloco é de 2666 µs.

## O que falta

Escutar com guitarra de verdade, em fone e em caixa mono.
