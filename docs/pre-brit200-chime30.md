# Pré do Brit 200 e do Chime 30, e o Bright do American Clean

O Brit 200 e o Chime 30 saíram do `Preamp` genérico e usam o `BritPreamp`,
como o [Plexi e o 800](pre-plexi-800.md). O American Clean já seguia o circuito
do Twin AB763; ganhou só a chave Bright.

## Circuitos

| Trecho | Brit 200 (1967 Lead, 1970) | Chime 30 (AC30/6 com Top Boost) |
|---|---|---|
| V1 | 100k, 2,7k com 680 nF | 220k, 1,5k com 25 µF dividido por duas válvulas |
| Até o Gain | 2,2 nF | 500 pF |
| Gain | 1M log, sem bright | 500k log, bright de 100 pF |
| Até V2 | 470k com 500 pF, 470k para o outro canal | direto na grade |
| V2 | 100k, 470 Ω com 25 µF mais ~426 Ω sem capacitor | 100k, 1,5k com 25 µF |
| Saída | placa direto no EQ | seguidor de cátodo de 56k |
| Canal normal | 820 Ω com 250 µF, 22 nF, somado em V2 | não entra |

Fontes: [Major 1967, Unicord 70-02-12](https://www.drtube.com/schematics/marshall/1967u.gif),
[AC30/6, OS/065](https://www.voxac30.org.uk/images/schematics/closeups/large_os_065.jpg)
e [Top Boost, OS/010](https://www.voxac30.org.uk/vox_ac30_top_boost_circuit.html).

O OS/065 e o OS/010 trazem tensões, e o modelo de válvula foi conferido com elas:

| Ponto | Desenho | Modelo |
|---|---:|---:|
| V1, placa e cátodo | 170 V e 1,6 V | 180 V e 1,50 V |
| Top Boost, placa e cátodo | 180 V e 1,65 V | 196 V e 1,40 V |

Escolhas nossas:

- **Brit 200 com os dois canais ligados juntos**, como no Plexi. A chave
  Channel, criada depois, separa os dois; ver [Canais dos amps](canais-amps.md).
- **Tensões do pré do Brit 200** calculadas (345 e 365 V); o desenho não traz.
- **Entrada da potência do Brit 200** quatro vezes mais alta que antes. A conta
  vai do ganho da ECC82 e da realimentação até o corte das KT88.
- **Gain de fábrica em 0,35** nos dois: distorce perto do que distorcia em 0,5.
- **High Cut** agora começa em 450 Hz, como no Cut original. Antes parava em
  2500 Hz.

## Presets

Brit 200 e Chime 30 antigos são convertidos ao abrir, também nas cenas. O Gain
vai para a posição de sujeira parecida, e o Output compensa o volume. Nos
presets de fábrica anteriores, a conversão mudou o volume em até 0,2 dB no Brit
200 e 1,8 dB no Chime 30, que ficou mais brilhante de propósito.

O American Clean salvo abre igual, com o Bright desligado. A chave não existe na
arte do amp e aparece só no painel de controles.

## Conferência com outro simulador

Mesma régua e mesmo método do [Plexi e 800](pre-plexi-800.md#conferência-com-outro-simulador),
com o Gain em 1, 2, 3, 5, 7 e 10. Diferença de timbre em dB:

| Gain | 1 | 2 | 3 | 5 | 7 | 10 | média |
|---|---:|---:|---:|---:|---:|---:|---:|
| Brit 200, antes | 3,7 | 9,1 | 9,9 | 8,3 | 4,6 | 1,6 | 6,2 |
| Brit 200, agora | 3,3 | 7,9 | 8,3 | 5,3 | 2,5 | 1,0 | 4,7 |
| Chime 30, antes | 6,8 | 6,6 | 6,9 | 8,0 | 7,2 | 3,8 | 6,5 |
| Chime 30, agora | 2,0 | 1,8 | 1,6 | 1,1 | 2,0 | 2,4 | 1,8 |
| American Clean, antes | 12,3 | 12,3 | 12,1 | 11,6 | 11,4 | 8,7 | 11,4 |
| American Clean, agora | 8,2 | 8,2 | 8,2 | 8,1 | 8,9 | 8,7 | 8,4 |

- **Chime 30:** o circuito sozinho explica quase toda a melhora.
- **Brit 200:** na referência, a potência satura já com o Gain em 2. Pela conta
  do esquema, isso acontece bem depois, então seguimos o esquema. Com Gain
  alto, os dois se aproximam.
- **American Clean:** parte da diferença vem do botão Presence da referência,
  que o Twin real não tem. O alcance grande do nosso Bass sai da rede do
  esquema.

A distância média entre os sete amps comparáveis, com o Gain em 5, foi de 7,9 dB
para 5,7 dB. Na referência ela é de 5,5 dB: o Chime 30 antigo se destacava por
ter grave demais.
