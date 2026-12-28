# Pré do Brit Plexi e do Brit 800

> O Brit Plexi virou [Brit 45](canais-amps.md#brit-45), com outro circuito. O
> descrito aqui continua no código para os presets salvos com ele.

Os dois usavam o `Preamp` genérico: três curvas iguais com números
diferentes. Agora usam o `BritPreamp`, que segue os esquemas do 1959 e do
2203 estágio por estágio. O EQ, a potência e o Sag continuam nos módulos de
antes.

## Circuitos

| Trecho | Brit Plexi (1959) | Brit 800 (2203, entrada High) |
|---|---|---|
| V1 | 100k, 820 Ω com 680 nF | 100k, 2,7k com 680 nF |
| Até o Gain | 3,3 nF | 22 nF, depois 470k com 470 pF |
| Gain | 1M log, bright de 4,7 nF | 1M log, bright de 1 nF |
| Estágio extra | não tem | V1B com cátodo de 10k sem capacitor (cold clipper) |
| Até V2 | 470k com 470 pF, 470k para o outro canal | 22 nF, 470k com 470 pF, 470k para o terra |
| V2 | 100k, 820 Ω com 680 nF | 100k, 820 Ω sem capacitor |
| Saída | seguidor de cátodo de 100k | seguidor de cátodo de 100k |

Fontes: [1959SLP, desenho 1959-01-60-02](https://www.thetubestore.com/lib/thetubestore/schematics/Marshall/Marshall-Slp-Reissue-100W-1959-Schematic.pdf)
e [2203 STD, 1988](https://schematicheaven.net/marshallamps/jcm800_lead_mstvol_100w_2203.pdf).

Escolhas nossas:

- **Plexi com os dois canais ligados juntos**, e o Gain girando os dois
  volumes. O canal brilhante sozinho é muito magro.
- **Tensões do pré** calculadas pela queda nos resistores da fonte (305 e
  335 V no Plexi, 365 e 380 V no 800). Os esquemas não trazem o valor.
- **Corrente de grade** aproximada por uma curva quadrática a partir de -0,4 V.
- **Válvula** genérica: o mesmo modelo de 12AX7 do Ironheart.
- **Potência** com menos drive de fábrica no 800, que distorce mais no pré.

As curvas são resolvidas uma vez (cerca de 40 ms) e viram tabela. A leitura da
tabela é em `double`: em `float`, o arredondamento perto de 200 V deixava o WASM
e o motor nativo a -73 dB um do outro; agora o pior caso é -89 dB. Cada amp
custa cerca de 1,6% de um núcleo num Mac ARM64 em Release, como antes.

## O que muda no som

- Gain baixo soa aberto, por causa do bright. Subir o Gain engrossa.
- O 800 distorce antes do Plexi, com mais segundo harmônico.
- O Plexi limpa quando se toca fraco.
- Há bem mais agudo acima de 5 kHz. O pré antigo passava três vezes pelo
  mesmo filtro.

## Presets

Um Plexi ou 800 com o `Preamp` antigo é convertido ao abrir, em qualquer
formato e também nas cenas. Os knobs ficam na mesma posição, e o Output
compensa o volume. **O timbre muda de propósito.** Nos presets locais testados,
o volume mudou menos de 1 dB nesta etapa e até 1,5 dB somando a de Sag e Gain.

## Conferência com outro simulador

Comparamos a saída com a do AmpliTube 5 (versão de teste), só como
régua: nenhuma curva, resposta ou arquivo dele foi usado no código. A medida
usa a mesma guitarra gravada, sem caixa, com os botões em 5. Os trechos com o
zumbido da versão de teste ficaram fora.

No 800, a diferença de timbre foi de 2,7 a 3,2 dB com o Gain em 2, 5 e 8. O
nosso tem uns 4 dB a menos de grave, provavelmente porque não simulamos a
ressonância do falante na potência. Não há um 1959 na comparação: o mais
próximo é o JTM45, que é outro circuito.
