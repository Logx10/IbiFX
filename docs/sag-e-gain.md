# Sag e Gain dos amps

Vale para os oito amps que usam o `PowerAmp`: American Clean, Tweed '59, Brit
Plexi, Chime 30, Brit 800, Modern Hi-Gain, Brit 200 e Brit Silver. O Ironheart
e o NAM não mudaram.

Depois disto, o Brit Plexi e o Brit 800 ganharam um
[pré próprio](pre-plexi-800.md). As medidas de timbre e de Gain desta página
são de antes dele; o Sag dos dois continua igual ao descrito aqui.

## O que estava errado

| Controle | Medição antes | Causa |
|---|---|---|
| Sag, de 0 a 100% | o volume **subia** de 0,5 a 1,7 dB e o timbre mudava de 0,1 a 0,3 dB | o envelope da entrada aumentava o drive, e isso vencia a queda do teto |
| Gain, de 10 a 50% | cerca de 25 dB | o drive multiplicava os três estágios, então valia ao cubo |
| Gain, de 50 a 90% | 1 a 2 dB | o pré já estava todo saturado |

## Sag

```text
demanda = min(1, sagLoad * |saída|), alisada por sagTime e por 120 ms
queda   = 75% * sag^1,5 * demanda
tensão  = 1 - queda
saída   = tensão * tanh(drive * entrada / raiz(tensão))
```

A palhetada sai inteira, a sustentação afunda e a nota fraca depois de um
acorde forte volta aos poucos. A posição de fábrica dá a queda estimada do
circuito de referência. Da metade para cima é exagero de propósito.

| Amp | Referência | Queda usada | Tempo | Sag de fábrica | Confiança |
|---|---|---:|---:|---:|---|
| American Clean | Twin AB763 | 8% | 20 ms | 0,22 | estimativa |
| Tweed '59 | Bassman 5F6-A | 13% | 70 ms | 0,31 | medição publicada |
| Brit Plexi | 1959 Super Lead | 17% | 25 ms | 0,37 | relato em fórum (16 a 19%) |
| Chime 30 | AC30 Top Boost | 8% | 20 ms | 0,22 | estimativa: 4 a 6% da fonte mais a compressão do bias catódico |
| Brit 800 | 2203 | 14% | 50 ms | 0,33 | estimativa (12 a 16%) |
| Modern Hi-Gain | Dual Rectifier, silício | 7,5% | 28 ms | 0,22 | medição em fórum; com a válvula 5U4 seriam 19% |
| Brit 200 | Major 200 W | 6% | 30 ms | 0,19 | baixa (3 a 8%) |
| Brit Silver | 2555 | 14% | 50 ms | 0,33 | estimativa (12 a 16%) |

O Brit Plexi virou [Brit 45](canais-amps.md#brit-45), com a mesma queda e o mesmo
tempo do Tweed '59 (retificadora GZ34).

`sagLoad` e `sagTime` ficam fora do painel. `sagLoad` acerta o nível em que
cada receita exige a fonte por inteiro.

De 0 a 100%, um acorde sustentado perde de 1,2 a 3,4 dB, e a nota fraca logo
depois dele perde de 1,0 a 2,0 dB. O efeito aparece tocando, não com a corda
parada.

## Gain

O knob agora é um potenciômetro logarítmico entre o primeiro e o segundo
estágio, com 10% da resistência no meio do curso, como nos circuitos
originais. A posição de fábrica é 0,5, e o ganho dos estágios foi ajustado
para o timbre de fábrica não mudar.

O parâmetro do painel passou de `drive` para `gain` no módulo `Preamp`. Na
web, a chave passou de `2:drive` para `2:gain`. A arte 2D e 3D continua com o
nome antigo, ligada em `apps/web/src/gear/visual-bindings.json`.

## Presets

O formato passou a 5. Arquivos até o formato 4 são convertidos ao abrir,
também nas cenas e com efeitos no loop:

- o Gain vai para a posição de mesmo ganho total;
- o Sag de fábrica antigo vira o novo, e os outros valores seguem a proporção;
- o Output sobe de 0 a 1,1 dB, para repor o volume que o sag antigo somava.

Salvar grava o formato 5, que **versões anteriores do IbiFX recusam**.
Módulos soltos, sem um amp do catálogo, não são convertidos.

O timbre de fábrica mudou no máximo 0,23 dB, e o volume, 0,1 dB. Entre os
presets, a maior mudança de volume foi de 0,62 dB (High Voltage Crunch), e a
de timbre, 0,44 dB (Brown Phase Rock, por causa do Sag alto).

## Comparação com as capturas NAM locais

Senoide de 220 Hz de -50 a -10 dBFS. As posições dos knobs das capturas não
são conhecidas, então isto orienta, mas não aprova nem reprova o modelo.

- **Brit 200 e Major:** com o Gain em 75%, a diferença de timbre foi de
  1,3 dB, com distorção parecida. No Gain de fábrica foi de 4,4 dB, porque o
  nosso está mais limpo.
- **Brit Silver e Jubilee 2555:** a captura fica limpa até -20 dBFS e distorce
  de uma vez em -10. O nosso já distorce em -40 com o Gain em 50%. A captura
  pode ser do canal limpo. A menor diferença foi de 2,9 dB, com o Gain em 25%.

## Fontes

- Bassman: [fonte](https://www.ampbooks.com/mobile/dsp/power-supply/), [ripple e constante de 72 ms](https://www.ampbooks.com/mobile/classic-circuits/class-AB-ripple/)
- AC30: [medições publicadas em revista](https://www.muzines.co.uk/articles/vox-ac30/3632)
- Super Lead: [relato de sag](https://ampgarage.com/forum/viewtopic.php?p=403404)
- Curva dos potenciômetros: [Premier Guitar](https://www.premierguitar.com/the-log-and-short-of-tapers)
- Uso do Sag em simuladores: [Fractal Audio Blocks Guide, p. 13](https://www.fractalaudio.com/downloads/manuals/fas-guides/Fractal-Audio-Blocks-Guide.pdf)

SwankyAmp e Guitarix são GPL: serviram só de leitura, sem código copiado.
