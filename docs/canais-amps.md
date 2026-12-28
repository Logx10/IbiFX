# Canais dos amps

Seis amps ganharam a chave **Channel**, com os canais do painel original. O
Brit Silver tem a dele, descrita em [Canais do Brit Silver](canais-jubilee.md).
O Brit 800 segue sem chave: o original tem um canal só.
A arte e os ajustes que faltam estão em [Amps: pendências](pendencias-amps.md).

| Amp | Canais (o primeiro é o de fábrica) | Módulo |
|---|---|---|
| Modern Hi-Gain | Modern, Vintage, Clean | `ModernPreamp` |
| Chime 30 | Top Boost, Normal, Brilliant | `BritPreamp` |
| Tweed '59 | Both, Bright, Normal | `BritPreamp` |
| Brit 45 e Brit 200 | Both, Bright, Normal | `BritPreamp` |
| American Clean | Normal, Vibrato | `BlackfacePreamp` |

**Both** é o jumper entre as duas entradas, com os dois volumes juntos. Era o
único som desses amps até aqui. A troca de canal não estala.

## Modern Hi-Gain

O amp usava o pré genérico. Agora segue o esquema.

| Trecho | Vintage e Modern | Clean |
|---|---|---|
| V1A | placa de 220k, cátodo de 1,8k com 1 µF | a mesma |
| Até o Gain | 20 nF, 680k com 2 nF | EQ do canal |
| Gain | 250k, bright de 500 pF | 1M, bright de 120 pF |
| V2A | placa de 100k, cátodo de 1,8k com 1 µF | a mesma, com 16 µF |
| Depois | 475k, V2B com cátodo de 39k e 1 nF na placa | 3,3M com 39 pF |
| Último estágio | 220k, V3A e seguidor | V1B, cátodo de 1,5k sem capacitor |

Vintage e Modern têm o mesmo pré. Muda o que vem depois: o filtro do Presence e
a realimentação da potência, que o Modern desliga. Essa parte entra como
filtros ajustados por medição.

## Chime 30

- **Top Boost** é o circuito que o amp já tinha.
- **Normal e Brilliant** são os canais sem Top Boost: V1, volume e direto para a
  potência, com uma válvula a menos. O Brilliant entra por 500 pF e perde grave.
- **Bass e Treble** agem nos três canais. No original, só no Top Boost.
- **Carga do falante** (`load` do PowerAmp). Medindo senos na referência com a potência
  no teto, os três canais têm a mesma resposta depois da distorção: +9 dB em 107 Hz e
  uma subida nos agudos. É a impedância do falante, que aparece porque a potência do
  AC30 não tem realimentação negativa. O grave cresce sem embolar.
- **Ajuste de voz** (`voice` 2). Os filtros que imitavam essa curva antes da distorção
  saíram. A entrada continua em 65%, porque ele distorcia uns 4 dB antes da referência.
  O capacitor de brilho do Top Boost passou de 100 para 180 pF, o que a medição pede.
- **Brilliant:** o volume perde o capacitor de brilho, que é do Top Boost, e ganha a
  carga dos 220k dos outros canais. Com o Gain aberto, isso corta mais 6 dB de grave: a
  referência faz o mesmo. Só o agudo satura, e o grave passa limpo.
- De fábrica, Gain em 4,5.

## Tweed '59

V1 é uma 12AY7, de ganho menor que a 12AX7, com placa de 100k e cátodo de 820 Ω
dividido entre os canais. Cada um tem 20 nF e volume de 1M; o Bright tem 100 pF
por cima do volume. Os dois se juntam por 270k na grade de V2 (820 Ω sem
capacitor), seguida do seguidor de cátodo.

**Ajuste** (`voice` 2, com `load` 0,2). O Bassman da referência tem um botão Volume que o
original não tem, e as comparações antigas foram feitas com ele em 5, onde a potência
quase não satura. Com ele em 10, a potência dela satura como a nossa. A régua agora é essa:

- A carga do falante existe, mas é pequena: cerca de 2 dB no grave e no agudo. A
  realimentação negativa segura o resto.
- O pré manda metade do sinal ao V2 e devolve o nível antes da potência. O V2 criava
  harmônicos pares cedo demais; na referência, quase toda a sujeira nasce na potência.
- +6 dB largos em 1,7 kHz antes de distorcer; depois do pré, 4 dB a menos em 400 Hz, um
  pouco mais de grave abaixo de 90 Hz e corte acima de 6,8 kHz.

## Brit 45

Era o Brit Plexi, e guarda o id `amp.brit-plexi`. Como o amp mais próximo na
referência é um JTM45, o circuito passou a ser o dele. O JTM45 é um clone do Bassman
5F6-A com ECC83 na entrada e mistura de 270k: usa a rede do Tweed '59 com a outra
válvula, o EQ do Bassman (56k e 250 pF) e a queda de fonte da GZ34. Os valores que não
achei publicados para o JTM45 são os do 5F6-A. De fábrica, tudo em 5 e Gain em 3,5.

**Ajuste** (`voice` 2, com `load` 0,2):

- A carga do falante e a divisão entre V2 e potência são as do Tweed '59.
- **Bright:** o capacitor de brilho sobrava com Gain baixo. Do Gain 10 para o 3, o brilho
  em 8 kHz crescia 14 dB no nosso e 1,6 dB na referência. Saiu, e entrou um brilho fixo de
  4 dB acima de 2 kHz.
- **Normal** sozinho chega 6 dB mais forte ao V2, como na referência, e sai uns 5 dB mais
  alto que antes. Em Both, o nível dele é o de antes.
- +6,5 dB largos em 1,1 kHz e a potência empurrada, de onde vem a sujeira dele.

Presets salvos com o Brit Plexi mostram o nome novo e continuam com o circuito e o EQ
do Plexi, gravados nos módulos deles.

## Brit 200

O circuito é o mesmo de antes, com o ajuste abaixo. A chave fecha o volume do canal que não está em
uso, e a mistura continua carregada pelos dois, como no amp. Bright sai magro;
Normal, cheio.

**Ajuste** (`voice` 2, sem `load`):

- A potência fica sem a carga do falante: saturada, a referência sai plana de 65 Hz a 8 kHz.
- Antes de distorcer, 6 dB a menos de grave e 8,5 a mais de agudo, como na voz 1. Depois
  do pré, menos grave abaixo de 80 Hz, +4 dB em 1 kHz e +3 acima de 6,8 kHz. O V2
  recebe menos sinal e a potência faz mais da distorção.
- **Normal** ganhou grave e agudo só dele, uns 6 dB em cada ponta. Faltavam os dois.
- **Bright** muda com o Gain. Na referência, o timbre fica parado até o 3, e dali para cima
  o grave cresce mais que o agudo. O nosso faz isso do 7 para cima. Um capacitor de
  brilho no volume também faria, mas deixava o limpo 7 dB mais agudo que a referência
  em 8 kHz, e foi descartado.
- De fábrica, Gain em 3, com o volume e a sujeira de antes.

## American Clean

O **Vibrato** passa por mais uma válvula depois do EQ e sai cerca de 8 dB mais
alto. Tremolo e reverb do original não entram: há módulos próprios para eles.

**Curso dos botões.** Middle e Treble eram logarítmicos: quase não agiam até a
metade e disparavam no fim (Treble de 5 a 10: +17 dB, contra +5 na referência).
Com tudo no meio, sobrava grave e faltava agudo. Medindo botão por botão três
amps americanos da referência, a mesma rede de EQ do esquema explica os três, com
erro abaixo de 1 dB, se Middle e Treble forem lineares. É o parâmetro interno
`taper`. Bass continua logarítmico. De fábrica, os três ficam em 5.

**Ajuste** (`voice` 1, com `load` 0,2). A carga do falante do Showman é a do Tweed '59; a do
Twin, cerca de metade. Depois do pré, 3 dB a menos em 385 Hz, 2 a menos abaixo de 86 Hz e
3,5 a menos acima de 4,5 kHz, que descontam a carga e fundam a cava do médio. É um meio
termo entre as duas referências.

**O Volume da referência** não atrapalha aqui como atrapalhou no Bassman. No Twin, de 5
para 10 ele só soma 6 dB. No Showman, acima de 5 ele soma mais de 30 e o amp deixa
de ser limpo. A régua é o 5 nos dois.

## Fontes

- [Dual Rectifier de três canais](https://music-electronics-forum.com/filedata/fetch?id=859826)
- [Dual Rectifier, folha RF-1F](https://schematicsonline.com/wp-content/uploads/2022/12/Mesa_Boogie_dualrectifier.pdf)
- [Bassman 5F6-A](https://el34world.com/charts/Schematics/files/Fender/Fender_bassman_5f6a.pdf)
- [Twin Reverb AB763](https://el34world.com/charts/Schematics/files/Fender/Fender_twin_reverb_ab763.pdf)
- AC30, Top Boost e Major: em [Pré do Brit 200 e do Chime 30](pre-brit200-chime30.md)

## Conferência com outro simulador

Só o amp, sem caixa, com a mesma guitarra e os botões de tom no meio. O Gain foi
comparado com o cursor na mesma resistência. Diferença de timbre em dB:

| Gain da referência | 3 | 5 | 7 | 10 |
|---|---:|---:|---:|---:|
| Modern, canal Modern | 1,4 | 0,8 | 1,2 | 1,5 |
| Modern, canal Vintage | 1,4 | 0,7 | 0,9 | 1,3 |
| Modern, canal Clean | 1,4 | 0,8 | 0,9 | 1,4 |

O Brit 200 e o American Clean, no mesmo Gain nas duas colunas. "Antes" é o primeiro
ajuste, que já tinha tirado de 3 a 6 dB de diferença:

| Som | Referência | Nosso Gain | Antes | Agora |
|---|---|---:|---:|---:|
| Brit 200, Bright | Major, 3 | 7 | 1,3 | 0,5 |
| Brit 200, Bright | Major, 5 | 9 | 0,9 | 0,6 |
| Brit 200, Bright | Major, 7 | 9,5 | 1,7 | 0,9 |
| Brit 200, Normal | Major, 3 | 7 | 2,4 | 0,4 |
| Brit 200, Normal | Major, 5 | 8,5 | 2,1 | 0,4 |
| Brit 200, Normal | Major, 7 | 9,5 | 1,2 | 0,9 |
| American Clean, sem Bright | Showman, 3 | 3 | 1,4 | 1,0 |
| American Clean, sem Bright | Showman, 5 | 4 | 1,3 | 0,9 |
| American Clean, sem Bright | Showman, 7 | 6 | 1,4 | 0,9 |
| American Clean, com Bright | Twin, 3 | 2 | 2,7 | 2,2 |
| American Clean, com Bright | Twin, 5 | 4 | 1,9 | 1,3 |
| American Clean, com Bright | Twin, 7 | 7 | 1,5 | 0,9 |

O Tweed '59 contra o Bassman com o Volume em 10, e o Brit 45 contra o JTM45, no mesmo
Gain nas duas colunas. "Antes" é o primeiro ajuste:

| Som | Referência | Nosso Gain | Antes | Agora |
|---|---|---:|---:|---:|
| Tweed, Normal | Bassman, 3 | 5 | 1,0 | 0,3 |
| Tweed, Normal | Bassman, 5 | 7 | 1,4 | 0,5 |
| Tweed, Normal | Bassman, 7 | 8 | 1,0 | 0,5 |
| Tweed, Normal | Bassman, 10 | 9 | 0,7 | 0,7 |
| Brit 45, Bright | JTM45, 3 | 3 | 2,8 | 0,5 |
| Brit 45, Bright | JTM45, 5 | 4 | 1,9 | 0,6 |
| Brit 45, Bright | JTM45, 7 | 7 | 0,7 | 0,4 |
| Brit 45, Bright | JTM45, 10 | 10 | 1,4 | 0,6 |
| Brit 45, Normal | JTM45, 3 | 2 | 0,5 | 0,2 |
| Brit 45, Normal | JTM45, 5 | 5 | 1,9 | 0,3 |
| Brit 45, Normal | JTM45, 7 | 7,5 | 2,2 | 0,7 |
| Brit 45, Normal | JTM45, 10 | 10 | 1,5 | 1,1 |

O Chime 30 com a carga do falante, no mesmo número do Gain (em 7,5 quando a referência
está em 7, por causa do curso do botão). "Antes" é o primeiro ajuste:

| Som | Referência | Antes | Agora |
|---|---|---:|---:|
| Top Boost | AC30, 5 | 1,4 | 0,6 |
| Top Boost | AC30, 7 | 1,3 | 0,8 |
| Top Boost | AC30, 10 | 1,4 | 0,8 |
| Normal | AC30, 5 | 0,8 | 0,3 |
| Normal | AC30, 7 | 1,3 | 1,1 |
| Normal | AC30, 10 | 1,7 | 0,5 |
| Brilliant | AC30, 5 | 1,6 | 0,4 |
| Brilliant | AC30, 7 | 2,8 | 1,1 |
| Brilliant | AC30, 10 | 4,1 | 0,9 |

A versão de teste da referência troca equipamentos bloqueados por outro, sem
avisar. Deluxe Reverb, Princeton, Super Reverb e Vibroverb saem todos com o mesmo
som, e por isso não foram usados.

O pré anterior do Modern ficava entre 3,7 e 7,5 dB da referência.

O que ainda difere:

- **Modern:** em Vintage e Modern, Bass, Middle e Treble têm quase o alcance da
  referência; o Treble do Vintage abre 4 dB a menos em 8 kHz. No Clean o alcance
  é menor, sobretudo no Treble (11 dB contra 28 em 8 kHz), porque o EQ do
  original é outro e fica antes do Gain.
- **Clean do Modern** distorce mais com nota forte: 9% contra 2% com o Gain em 7.
- **Tweed '59** tem o Gain mais longo: o 10 da referência fica no nosso 9, e dali para
  cima ele satura mais.
- **Brit 200:** a referência ainda distorce bem antes na mesma posição do botão: o
  3 dela equivale ao nosso 7. Foi mantido assim, porque ele é o amp de limpo firme.
  O Both não tem referência: o dela sai igual ao Bright.
- **Tweed '59, Bright com Gain baixo:** mais agudo que a referência, que tem um
  canal só. É o capacitor de 100 pF do esquema.
- **Brit 45, canal Both:** a referência não junta os dois canais, então segue o circuito.
- **American Clean:** as referências discordam entre si em vários dB. O nosso fica
  entre elas: com pouco Volume e Bright ligado, tem mais grave e menos agudo que o
  Twin. O Vibrato não tem referência e segue só o esquema.

Escolhas nossas:

- **Bright do Modern em 500 pF.** O desenho traz 1 nF; a medição ficou mais
  perto com a metade.
- **4 dB a menos de grave antes da distorção** em Vintage e Modern, em 180 Hz. Na
  escuta, o fim das notas soava rasgado. Com o grave inteiro, a nota grave segue
  saturada enquanto morre. Em troca, ela perde volume um pouco mais rápido que na
  referência.
- **Modern e Clean entram mais baixo na potência**, que clipava e somava chiado: no
  fim das notas, o Modern tinha 3,8 dB a mais acima de 7 kHz, e agora tem 0,6.
- **Entrada, saída e filtros finais** de cada canal, ajustados por medição.
- **Gain de fábrica do Modern em 0,35**: distorce perto do que distorcia em 0,5.

## Presets e custo

Presets antigos do Modern e do Tweed abrem com o pré novo, Gain convertido para
a mesma quantidade de distorção e volume compensado, também nas cenas. O timbre
deles muda, sobretudo no Modern. Nos outros amps, presets antigos abrem no canal
de fábrica com o som idêntico.

American Clean, Brit 200, Chime 30 e Tweed salvos antes do ajuste de voz abrem com o som e o
curso de botões que tinham: sem `taper` e `voice` no arquivo, valem os antigos.
Conferido amostra por amostra nos 18 presets do repositório. Para usar o ajuste num
rig salvo, troque o amp por um novo.

Uso de um núcleo, com o amp inteiro: Modern 2,0% (Clean 1,7%), Chime 30, Tweed e
Plexi 1,6%, Brit 200 1,7%, American Clean 3,4%.
