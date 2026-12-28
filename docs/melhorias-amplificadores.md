# Melhorias dos amps — 16/11/2026

Registro histórico da primeira rodada e da [revisão dos controles de EQ](#resposta-de-bass-mid-e-treble--07122026). Para o Ironheart, os fatores de
recuperação e Watts desta etapa foram substituídos pela
[implementação de volumes, buffers e master](ironheart-saida-master.md).

Implementação da primeira rodada de melhorias identificadas na
[revisão dos amplificadores](revisao-amplificadores.md). O objetivo foi
recuperar resposta à intensidade da entrada, melhorar os controles e
equilibrar canais, preservando o Brit Silver aprovado na escuta.

## O que mudou

- **Potência:** Drive, Sag e Presence usam rampas de 20 ms. O valor alvo
  continua no `Parameter`; cada `SmoothedValue` pertence ao módulo e avança
  por amostra. O estado é inicializado em `prepare()` e restaurado no reset.
- **Ganhos por estágio:** `Preamp` ganhou `stage2` e `stage3`, multiplicadores
  do drive nos estágios seguintes. Ambos valem 1 por padrão para manter a
  cascata de presets anteriores. Plexi/800/Modern usam distribuições próprias.
- **Plexi:** menos saturação acumulada no pré e mais recuperação de nível
  antes da potência. O padrão agora responde mais a entradas fracas.
- **800 e Modern:** menor ganho concentrado na entrada e nos estágios
  seguintes. Os ajustes iniciais seguem saturados, com maior variação de
  volume em resposta à entrada. O Gain ainda alcança saturação mais forte.
- **Power Master / Output:** nos sete amps tradicionais, o primeiro controla
  o ganho imediatamente antes da potência; o segundo regula o nível final.
  Isso permite saturar a potência e compensar o volume de escuta.
- **Acoplamento final:** `PowerAmp` aceita `coupling` em Hz. As receitas novas
  usam 5 Hz para bloquear DC, exceto o Silver. É um filtro de primeira ordem,
  não um modelo completo de transformador ou carga de falante.
- **Ironheart:** recuperação fixa de nível Clean passou de 2x para 16x,
  depois da cascata. Clean Volume continua antes da cascata para controlar
  volume/breakup. Watts passou de `0,5 * posição²` para `0,75 * posição`,
  oferecendo uma faixa mais útil e elevando o nível padrão dos três canais.

Essas mudanças não introduzem alocação, I/O nem bloqueios em `process()`.
Filtros, interpoladores e históricos são membros dos próprios módulos.

## Antes e depois

Mesma metodologia da revisão: seno de 220 Hz, 48 kHz, sem gabinete/limiter,
últimos 0,5 s de um segundo de sinal. A amplitude de entrada varia de 0,01
a 0,3, uma diferença de 29,54 dB. Controles nos padrões do catálogo.

| Medida | Antes | Depois |
| --- | ---: | ---: |
| Variação de saída Plexi | 2,46 dB | 14,18 dB |
| Variação de saída 800 | 0,73 dB | 5,91 dB |
| Variação de saída Modern | 0,10 dB | 5,09 dB |
| Variação de saída Silver | 6,81 dB | 6,81 dB |
| Diferença Clean/Rhythm no Ironheart, entrada 0,08 | 18,11 dB | 0,05 dB |
| DC médio na saída do Plexi | 0,005087 | abaixo de 0,000001 |
| DC médio na saída do Tweed | 0,002813 | abaixo de 0,000001 |

O RMS de saída com entrada média ficou em -13,17 dBFS (Plexi), -14,27 (800),
-14,75 (Modern), -14,86 (Silver), -16,33 (Ironheart Clean), -16,28 (Rhythm)
e -16,18 (Lead). São medições deste estímulo; não representam uma regra de
normalização para guitarras e músicas diferentes.

No Ironheart, a melhora de equilíbrio é no ponto de referência. Ao aumentar
a entrada, Clean continua crescendo mais que Rhythm/Lead; esse comportamento
é esperado para um canal com mais headroom. Não há nivelamento automático
da palhetada. O pré isolado pode ultrapassar amplitude 1 com entradas fortes;
a cadeia em ponto flutuante admite esse headroom, e o limite final depende
do Output Limiter.

## Silver e compatibilidade

O Silver mantém sua receita, EQ e clipagem. A exportação WAV com frase e IR
iguais ficou **idêntica byte por byte** ao arquivo anterior. Isso verifica
esse caso de comparação; ao mover Sag/Presence, a transição agora é suavizada.
O DC residual do Silver permanece porque seu acoplamento continua em 0 Hz.

Presets existentes dos amps tradicionais mantêm os valores armazenados.
Quando não contêm `stage2`, `stage3` ou `coupling`, os valores padrão são
1, 1 e 0. Eles não são migrados silenciosamente para as novas receitas.
O antigo Master aparece como **Output**, ligado ao mesmo parâmetro de antes.
Os presets Ironheart são afetados pela calibração interna de Clean e Watts.

## Como experimentar

Reabra o executável recompilado:

```sh
./build-macos26/ibifx_desktop --amp amp.brit-plexi
```

Selecione uma IR, adicione novamente o amp ou use **Reset** no painel para
carregar seus novos ajustes de catálogo. Ao abrir um preset salvo, seus
ajustes próprios continuam valendo. Power Master aumenta a excitação da
potência; Output compensa o volume final. No Ironheart, Watts controla a saída.

Áudios locais, com frase sintética e a mesma IR Factory Brit 4x12:

- Antes: `audio/previews/amps-review-completo/`.
- Depois: `audio/previews/amps-improved-20261116/`.
- `comparativo.wav` em cada pasta segue a ordem dos modelos/modos da revisão.

Os WAVs de escuta têm níveis RMS alinhados; as medições acima foram feitas
antes desse ajuste e sem IR. Falta comparar tocando guitarra real para
avaliar ataque, sustain, articulação de acordes e preferência de timbre.

## Verificação

52 testes passaram, incluindo regressões para suavização, rejeição de DC,
preservação do Mi grave, ganho por estágio, dinâmica, equilíbrio de canais,
Power Master/Output, presets, extremos e divisão em blocos. O filtro de
acoplamento mudou menos de 0,1 dB o nível de um seno de 82 Hz no teste.
O desktop foi recompilado. Para repetir:

```sh
cmake --build build-ironheart -j 6
ctest --test-dir build-ironheart --output-on-failure -j 6
cmake --build build-macos26 --target ibifx_desktop -j 6
./build-ironheart/ibifx_amp_audit
```

O EQ ainda troca coeficientes por bloco; a suavização implementada nesta
rodada cobre os controles da potência. A simulação continua comportamental,
sem resolver circuitos completos de válvulas, transformadores e NFB.

Para estudar: acompanhe `stageGain` no pré e compare o mesmo sinal com
Power Master reduzido e Output compensado. Por que alterar o ganho antes
da curva muda os harmônicos, enquanto alterar o ganho depois muda o volume?

## Resposta de Bass, Mid e Treble — 07/12/2026

Três amps agora resolvem suas redes de EQ dentro do `ToneStack`. O Brit 200 segue o Major 1967 Lead, com resistência de saída de placa estimada em 38 kΩ e acoplamento de 22 nF à carga seguinte. O Brit Silver segue o 2555 de 1988, com os dois elementos do potenciômetro Bass ligados a ramos diferentes e o potenciômetro Mid de 100 kΩ com curva logarítmica. O Modern Hi-Gain segue o canal Red do Dual Rectifier RP-1F, com slope de 47 kΩ, capacitores de 680 pF e 20 nF, e o ramo de Presence ajustado no meio. As impedâncias efetivas, as curvas dos potenciômetros e as cargas são aproximadas. [Esquema do Major](https://www.thetubestore.com/lib/thetubestore/schematics/Marshall/Marshall-Major-1967U-Lead-200W-Schematic.pdf) · [Esquema do Jubilee](https://www.drtube.com/schematics/marshall/2555amp.gif) · [Esquema do Rectifier](https://schematicsonline.com/wp-content/uploads/2022/12/Mesa_Boogie_dualrectifier.pdf#page=1)

Cada knob altera as resistências da mesma rede. O DSP usa os estados dos capacitores, mantém esses estados ao girar os controles e aplica rampas de 20 ms aos três potenciômetros dos novos circuitos. Pré e potência continuam sendo os modelos comportamentais do IbiFX. As redes foram verificadas em software. A comparação com amplificadores físicos fica pendente.

No Tweed ’59, Brit Plexi, Brit 800 e Modern Hi-Gain, a potência comprimia parte da mudança de EQ com entrada forte. Os padrões de Power Master foram reduzidos, com compensação fixa no Output depois da potência e com o teto anterior de Power Master. O Brit 200 e o Brit Silver mantêm o Power Master padrão e receberam compensação no Output pela perda das redes passivas. O RMS dos seis amps com a DI e a caixa de referência ficou a até 0,24 dB da receita anterior. No Plexi, para os senos de pico 0,01 e 0,30 usados na primeira rodada, a diferença de saída passou de 14,18 para 23,12 dB.

Os IDs e as posições salvas de Bass, Mid e Treble são preservados. Presets identificados como Brit 200, Brit Silver ou Modern Hi-Gain recebem o circuito revisado e a compensação de Output. No Modern, o valor antigo de fábrica do Power Master passa ao novo padrão, com conversão contínua dos valores intermediários. Os presets de Tweed ’59, Brit Plexi e Brit 800 mantêm seus ganhos salvos. Seus novos níveis de fábrica entram ao adicionar o amp ou usar Reset no painel.

### Variação medida depois da caixa

Cada coluna mostra quanto a fundamental subiu ao girar um knob de 2,5 a 7,5, com os outros dois em 5. Foram usados senos de pico 0,12 a 48 kHz, blocos de 128 amostras e a Factory Brit 4x12, medindo a segunda metade de 0,5 s. Ganho, Power Master e Output seguiram os padrões de cada receita.

| Amp | Bass em 120 Hz | Mid em 750 Hz | Treble em 3 kHz |
| --- | ---: | ---: | ---: |
| Tweed ’59 | 0,96 → 3,01 dB | 3,42 → 4,45 dB | 2,08 → 4,04 dB |
| Brit Plexi | 0,13 → 3,23 dB | 0,62 → 3,49 dB | 0,07 → 2,51 dB |
| Brit 800 | 0,33 → 3,15 dB | 0,83 → 3,54 dB | 0,07 → 2,61 dB |
| Modern Hi-Gain | 0,66 → 2,96 dB | 1,69 → 2,61 dB | 0,97 → 3,67 dB |
| Brit 200 | 4,88 → 4,68 dB | 4,74 → 4,53 dB | 4,67 → 4,24 dB |
| Brit Silver | 2,84 → 5,86 dB | 4,15 → 8,02 dB | 1,24 → 6,53 dB |

Os arquivos locais em `audio/previews/amp-eq-controles/` usam a mesma DI com as posições 2,5, 5 e 7,5 nessa ordem. O RMS é igualado após a caixa para separar o efeito no timbre da diferença de volume. O CSV inclui sinais fortes e fracos, além de pontos fora da banda principal de cada controle. Os testes do catálogo verificam a variação após a potência, a migração sem reaplicar a compensação e a automação nos extremos em 44,1, 48 e 96 kHz.

Num benchmark isolado em Mac ARM64 com compilação otimizada, as redes dedicadas levaram de 1,2 a 2,5 µs por bloco com os knobs parados e de 3,7 a 7,9 µs por bloco com os três knobs em movimento. Os valores são medianas de sete passagens a 48 kHz e 128 amostras. A rede funciona sem adicionar buffer de áudio à cadeia.

### Conferência dos demais amps

Com o mesmo método e a mesma caixa, a tabela registra o American Clean antes da revisão do pré e os três canais de cada versão do Ironheart. O Tone global e as chaves Deep, Mid Shift e Treble Shift do Ironheart ficaram na posição de fábrica durante a medição.

| Amp e canal | Bass em 120 Hz | Mid em 750 Hz | Treble em 3 kHz |
| --- | ---: | ---: | ---: |
| American Clean | 6,08 dB | 2,19 dB | 7,93 dB |
| Ironheart 120 Clean | 4,64 dB | 3,54 dB | 3,66 dB |
| Ironheart 120 Rhythm | 4,53 dB | 3,67 dB | 4,47 dB |
| Ironheart 120 Lead | 4,86 dB | 3,78 dB | 4,97 dB |
| Ironheart Preamp Clean | 4,76 dB | 3,74 dB | 4,78 dB |
| Ironheart Preamp Rhythm | 4,60 dB | 3,70 dB | 4,55 dB |
| Ironheart Preamp Lead | 4,98 dB | 3,82 dB | 5,04 dB |

O Tweed ’59 mantém o modelo analítico Bassman 5F6-A. Plexi e Brit 800 compartilham a aproximação Marshall de 33 kΩ e 470 pF, coerente com a família de circuitos dos esquemas. As receitas desses dois amps usam ajustes de pré e potência distintos. [Esquema Marshall 1959](https://www.thetubestore.com/lib/thetubestore/schematics/Marshall/Marshall-Slp-Reissue-100W-1959-Schematic.pdf#page=1) · [Esquema Marshall 2203](https://schematicheaven.net/marshallamps/jcm800_lead_mstvol_100w_2203.pdf#page=1)

O Ironheart 120 e o Ironheart Preamp instanciam o mesmo pré, que resolve a carga de cada EQ junto ao seu seguidor de cátodo. Clean compartilha o EQ de Rhythm. As capturas `.nam` do catálogo expõem Input e Output. O ajuste de EQ salvo no equipamento físico fica embutido na captura. [Rede de EQ do Ironheart](ironheart-v3-eq.md#rede-passiva-e-integração)

## Pré AB763 do American Clean

O pré segue o canal Normal do Twin Reverb AB763 na entrada 1. A chave Bright (120 pF por cima do Volume) vem ligada; presets salvos antes dela abrem com ela desligada, com o som de antes. A entrada chega a V1A, a placa alimenta Bass, Middle e Treble, e o cursor do Volume de 1 MΩ alimenta a grade de V1B. A saída de V1B chega ao ponto de mistura por um capacitor de 47 nF e um resistor de 220 kΩ. [Esquema AB763 da Fender](https://courses.physics.illinois.edu/phys406/sp2017/Student_Projects/Spring05/Lee_Feder/Lee_Feder_Tuning_a_Fender_Twin_Reverb.pdf#page=24)

A rede usa o resistor de slope de 100 kΩ, os três capacitores de 250 pF, 100 nF e 47 nF, e curvas aproximadas dos potenciômetros logarítmicos. O solver inclui a carga instantânea da rede na placa de V1A. O nível e o conteúdo espectral no cursor do Volume determinam como V1B satura. Os dois triodos usam o modelo genérico de Koren para 12AX7 com oversampling de 4×. A capacitância de grade é aproximada, e a polarização compartilhada e a carga do misturador representam o outro canal em repouso. A validação com hardware segue pendente. A partir do misturador, o sinal alimenta o modelo de potência da receita.

O mesmo `amp.american-clean` substitui a receita anterior. Ao abrir presets identificados como American Clean, a migração preserva Bass, Middle, Treble, Power Master, Sag e Output. O Gain de pré anterior é convertido para Volume de forma contínua, com 0,8 mapeado para 4 na escala de 0 a 10. O preset de fábrica Psycho Funk Clean teve o nível de saída recalibrado.

Com a Factory Brit 4x12 e Volume em 4, girar de 2,5 para 7,5 mudou a fundamental em **13,07 dB para Bass**, **5,23 dB para Mid** e **17,69 dB para Treble**, nas mesmas frequências e níveis da tabela. Com Volume em 8,5, um seno de 120 Hz e pico digital de 0,35 produziu **0,38% a 9,30% de distorção harmônica** na saída do pré ao abrir Bass de 2,5 para 7,5. Os outros dois knobs ficaram em 5. Na DI usada para escuta, os ajustes padrão renderam RMS de −24,40 dBFS antes e −24,09 dBFS após a troca do pré, ambos medidos depois da caixa.

Em `audio/previews/american-clean-ab763/`, `comparativo.wav` toca o amp anterior seguido do AB763 com RMS igualado. Os WAVs de Bass, Mid e Treble repetem a mesma frase com o knob em 2,5, 5 e 7,5, Volume em 6,5 e RMS igualado.
