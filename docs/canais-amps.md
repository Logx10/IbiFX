# Canais dos amps

Seis amps ganharam a chave **Channel**, com os canais do painel original. O
Brit Silver tem a dele, descrita em [Canais do Brit Silver](canais-jubilee.md).
O Brit 800 segue sem chave: o original tem um canal só.

| Amp | Canais (o primeiro é o de fábrica) | Módulo |
|---|---|---|
| Modern Hi-Gain | Modern, Vintage, Clean | `ModernPreamp` |
| Chime 30 | Top Boost, Normal, Brilliant | `BritPreamp` |
| Tweed '59 | Both, Bright, Normal | `BritPreamp` |
| Brit Plexi e Brit 200 | Both, Bright, Normal | `BritPreamp` |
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

## Tweed '59

V1 é uma 12AY7, de ganho menor que a 12AX7, com placa de 100k e cátodo de 820 Ω
dividido entre os canais. Cada um tem 20 nF e volume de 1M; o Bright tem 100 pF
por cima do volume. Os dois se juntam por 270k na grade de V2 (820 Ω sem
capacitor), seguida do seguidor de cátodo.

## Brit Plexi e Brit 200

O circuito é o mesmo de antes. A chave fecha o volume do canal que não está em
uso, e a mistura continua carregada pelos dois, como no amp. Bright sai magro;
Normal, cheio.

## American Clean

O **Vibrato** passa por mais uma válvula depois do EQ e sai cerca de 8 dB mais
alto. Tremolo e reverb do original não entram: há módulos próprios para eles.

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
| Chime, Normal | 0,9 | 0,9 | 0,9 | 1,2 |
| Chime, Brilliant | 1,4 | 1,6 | 2,5 | 3,5 |
| Chime, Top Boost (sem mudança) | 4,6 | 3,6 | 2,7 | 3,3 |
| Tweed, Normal | 2,8 | 2,6 | 2,7 | 2,7 |
| Tweed, Bright | 5,1 | 3,8 | 2,6 | 2,8 |

O pré anterior do Modern ficava entre 3,7 e 7,5 dB da referência.

O que ainda difere:

- **Modern:** em Vintage e Modern, Bass, Middle e Treble têm quase o alcance da
  referência; o Treble do Vintage abre 4 dB a menos em 8 kHz. No Clean o alcance
  é menor, sobretudo no Treble (11 dB contra 28 em 8 kHz), porque o EQ do
  original é outro e fica antes do Gain.
- **Clean do Modern** distorce mais com nota forte: 9% contra 2% com o Gain em 7.
- **Chime 30** distorce mais cedo que a referência nos três canais.
- **Tweed '59** satura mais que a referência com o Gain alto, como antes.
- **Brit 200:** a referência tem muito mais ganho na mesma posição do botão. A
  comparação serviu só para ver o sentido de cada canal.
- **Brit Plexi:** sem referência direta. O amp mais próximo lá é outro modelo.
- **American Clean:** o canal Normal está a cerca de 8 dB da referência, com
  mais grave e menos agudo. Não foi mexido. O Vibrato não tem referência e segue
  só o esquema.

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

Uso de um núcleo, com o amp inteiro: Modern 2,0% (Clean 1,7%), Chime 30, Tweed e
Plexi 1,6%, American Clean 3,2%.
