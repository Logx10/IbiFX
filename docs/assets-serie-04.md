# Série 04 · Assets a produzir

> **Entregue e integrado em 23/12/2026.** A arte está em `assets/gear/serie-04/` (veja o README de lá). Este arquivo fica como o pedido original.

Três processadores de rack de pós-produção. Hoje eles aparecem como cards de texto ("SEM ARTE"). A série segue o formato da Série 03 (`assets/gear/serie-03/README.md`). A identidade é a dos racks de lá: corpo escuro, serigrafia creme e knobs dos `_shared`. Como sempre, não pode ter logotipo nem nome de fabricante.

## Entregas por equipamento

Uma pasta `assets/gear/serie-04/<id>/` com:

- `thumb.png`: biblioteca e cadeia;
- `preview.png`: imagem completa;
- `body.png`: painel sem os knobs, para a montagem interativa.

Os PNGs têm fundo transparente. Também entram:

- `models/<id>.glb`: pivôs separados por knob, com `gearId`, `parameterId`, `moduleOffset` e `controlKey`, como na Série 03;
- `catalogo.json`: uma entrada por equipamento, com `W`, `H`, `controls` (`center`, `width`, `asset`, `type`), `statusLed`, `rockerCenter` e os campos de visor descritos abaixo;
- `source/ibiFX-Serie-04.blend`.

Os knobs e as chaves podem reaproveitar os `_shared` da Série 03. Todos os controles usam o módulo 0 (`key` = `0/<id>`).

## 1. Studio EQ · `eq.studio`

- **O que é:** o EQ de canal de uma mesa de mixagem, usado no fim da cadeia.
- **Formato:** rack de 3U (por exemplo, 496 × 280). Precisa de um **visor grande**, no mínimo 40 % da largura do painel, onde a tela desenha a curva e o espectro ao vivo. Registre o retângulo dele em `catalogo.json` como `screen: [x, y, largura, altura]`, em frações do quadro. Na arte, o visor fica apagado (vidro escuro com grade sutil), sem curva desenhada.
- **Família:** Mixagem. **Estéreo:** não.
- **Disposição:** sete seções da esquerda para a direita, com a frequência em cima, o ganho no meio e o Q embaixo, como numa mesa.

| Seção | Controles (id · faixa · padrão) |
|---|---|
| Low Cut | `lowCut` · 20–400 Hz · 20 (desligado no mínimo) |
| Low | `lowFreq` · 40–400 Hz · 100; `lowGain` · ±15 dB · 0 |
| Low Mid | `lowMidFreq` · 100–1000 Hz · 300; `lowMidGain` · ±15 dB · 0; `lowMidQ` · 0,3–4 · 1 |
| Mid | `midFreq` · 400–4000 Hz · 1200; `midGain` · ±15 dB · 0; `midQ` · 0,3–4 · 1 |
| High Mid | `highMidFreq` · 1–10 kHz · 3500; `highMidGain` · ±15 dB · 0; `highMidQ` · 0,3–4 · 1 |
| High | `highFreq` · 2–16 kHz · 8000; `highGain` · ±15 dB · 0 |
| High Cut | `highCut` · 2–20 kHz · 20000 (desligado no máximo) |
| Saída | `level` · ±15 dB · 0 |

São 16 knobs. Os knobs de ganho são centrados, com o 0 no meio. Sugestão de cores de tampa: uma por seção (grave, médios, agudos), como nas mesas.

## 2. Studio Compressor · `rack.studio-compressor`

- **O que é:** compressor de mixagem com detecção estéreo ligada e Mix para compressão paralela.
- **Formato:** rack de 1U (496 × 100, como o Output Limiter).
- **Família:** Dinâmica. **Estéreo:** sim (indicação L·R).
- **Medidor de redução de ganho:** um VU de ponteiro ou uma barra de LEDs, de 0 a −20 dB. Registre o retângulo como `meter` em `catalogo.json`, como no Output Limiter. A tela anima o ponteiro com o valor do motor, então a arte leva o ponteiro em repouso (0 dB).

| Controle | id · faixa · padrão |
|---|---|
| Threshold | `threshold` · −60–0 dB · −18 |
| Ratio | `ratio` · 1–20 · 3 |
| Attack | `attack` · 0,1–100 ms · 10 |
| Release | `release` · 10–1000 ms · 150 |
| Knee | `knee` · 0–12 dB · 6 |
| Makeup | `makeup` · 0–24 dB · 0 |
| Detector HP | `detectorHp` · 20–300 Hz · 80 (desligado no mínimo) |
| Mix | `mix` · 0–1 · 1 (seco ↔ comprimido) |

## 3. Maximizer · `rack.maximizer`

- **O que é:** limitador de masterização com antecipação; o último equipamento da cadeia.
- **Formato:** rack de 1U (496 × 100).
- **Família:** Dinâmica. **Estéreo:** sim (indicação L·R).
- **Medidores:**
  - redução de ganho (0 a −12 dB), registrado como `meter`;
  - um segundo visor pequeno para o true peak / LUFS da saída, registrado como `display` (retângulo).

  Os dois ficam apagados na arte.

| Controle | id · faixa · padrão |
|---|---|
| Threshold | `threshold` · −24–0 dB · 0 (quanto empurrar) |
| Ceiling | `ceiling` · −12–0 dB · −1 (teto) |
| Release | `release` · 1–1000 ms · 50 |

## Do lado do código, quando a arte chegar

- Copiar a série para `assets/gear/serie-04/`, somar ao catálogo visual e aos testes de vínculo (`tests/web-wasm.test.mjs`).
- Desenhar o gráfico do EQ dentro de `screen`.
- Expor a redução de ganho do compressor e do Maximizer para a tela. O motor já mede (`gainReductionDb()`); falta levar o valor até a interface.
