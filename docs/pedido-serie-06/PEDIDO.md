# ibiFX · Pedido de arte da Série 06

O ibiFX é um simulador de guitarra com interface em React (painéis 2D e palco 3D). O som de tudo
o que está neste pedido já existe e funciona. Falta a arte.

> **Parte A entregue e integrada em 30/12/2026**, em `assets/gear/serie-06a/`. Falta a Parte B.

São duas partes independentes, que podem ser entregues separadas:

- **Parte A, caixas:** 2 caixas novas e 4 caixas atuais com outra placa de nome.
- **Parte B, amps:** 7 amps atuais que ganharam chave de canal e precisam do controle no painel.

Entregue `ibiFX-Serie-06A.zip` e `ibiFX-Serie-06B.zip`.

## Referências

- Repositório: Logx10/IbiFX, branch `feat/pedais-restantes` (ou `main`, depois do merge).
- `assets/gear/serie-02/`: as caixas e seis dos amps, com a cena `source/ibiFX-Amps.blend`.
- `assets/gear/serie-05/`: o Chime 30 e os seletores rotativos, com a cena
  `source/ibiFX-Serie-05.blend`.
- `motor-serie-06.json`, ao lado deste arquivo: a fonte da verdade dos controles (`key`, faixa,
  valor padrão e posições). A arte precisa bater com ele, sem tolerância.
- Logotipo em `assets/brand/ibifx-logo.png` e fonte das placas em
  `assets/fonts/Unbounded-SemiBold.ttf`.

## Regras

1. **Sem marcas.** Nenhum logotipo, nome ou fonte característica de fabricante real, na arte, nos
   nomes, nos materiais do GLB ou no catálogo. Parecer com o equipamento real pode. A única marca
   é ibiFX.
2. **Mesma família visual.** Parta das cenas existentes. Luz, câmera frontal reta, cantoneiras,
   placas e escala iguais às das Séries 02 e 05.
3. **PNGs** RGBA com fundo transparente, sem sombra cortada na borda.
4. **GLB** em metros, com Y para cima e texturas embutidas. A raiz leva `gearId`, `name` e
   `stereo` em `extras`. Cada controle leva `gearId`, `parameterId`, `moduleOffset` e
   `controlKey` (`"<module>/<id>"`).
5. **Fonte editável:** um `.blend` por parte, com as imagens empacotadas.
6. **Não altere** nenhum equipamento que não esteja neste pedido.

---

# Parte A · Caixas

Na pasta de cada caixa, `<id>/`:

- `preview.png` e `body.png`, iguais entre si, com 1040 px de largura;
- `open.png`, a mesma vista sem o tecido, com os falantes à mostra;
- `thumb.png`, com 520 px de largura.

E ainda `models/<id>.glb`, `catalogo.json` no formato das caixas da Série 02 e a cena
`source/ibiFX-Serie-06A.blend`. O único controle é o Mix (`0/mix`). Ele não aparece desenhado: fica
no catálogo com `type: "mix"` e no GLB como um nó vazio com os `extras`.

## 1. Chime 2×12 · `cab.factory.chime-2x12` (nova)

- **Par do amp Chime 30.** Os dois empilhados têm que parecer do mesmo conjunto.
- **Inspiração:** a caixa britânica dos anos 60, aberta atrás, com dois falantes de alnico.
- **Visual:**
  - vinil marrom-escuro texturizado, o mesmo do Chime 30;
  - tecido marrom com trama fina de losangos dourados, o mesmo do Chime 30, na frente inteira;
  - filete dourado em volta do tecido;
  - cantoneiras pequenas e escuras, alça preta em cima e quatro pés de borracha;
  - **não** use o vinho da Studio 2×12: as duas ficam lado a lado na biblioteca e precisam ser
    fáceis de distinguir.
- **Placa:** no estilo da placa do Chime 30, com `CHIME` em creme e `2×12` no quadro cor de cobre,
  no canto inferior direito. Logotipo ibiFX no alto, à esquerda.
- **Medidas:** 700 × 520 × 260 mm. Quadro `W` 736 × `H` 595, `centerY` 8.
- **Falantes:** dois de 12", com centros em `[[-160, 0], [160, 0]]`. Cone cinza-escuro e ímã em
  azul acinzentado fosco, sem nenhuma inscrição.
- **Traseira:** aberta no meio, com um painel de madeira em cima e outro embaixo. Os cestos e os
  ímãs aparecem no 3D, como na Open 1×12.

## 2. Tweed 4×10 · `cab.factory.tweed-4x10` (nova)

- **Par do amp Tweed '59.** Mesmo revestimento e mesmo tecido.
- **Inspiração:** a caixa americana do fim dos anos 50 com quatro falantes de 10".
- **Visual:**
  - tecido tweed amarelo-mostarda com trama na diagonal e verniz envelhecido, o mesmo do Tweed '59;
  - tecido frontal marrom-avermelhado com listras finas douradas na vertical;
  - filete dourado, cantoneiras cromadas, alça de couro marrom em cima e quatro pés;
  - desgaste leve nas quinas, sem rasgos.
- **Placa:** `TWEED 4×10`, no estilo da placa do Tweed '59, no canto inferior direito. Logotipo
  ibiFX no alto, à esquerda.
- **Medidas:** 600 × 580 × 270 mm. Quadro `W` 636 × `H` 655, `centerY` 8.
- **Falantes:** quatro de **10"**, menores que os das outras caixas, com centros em
  `[[-140, 140], [140, 140], [-140, -140], [140, -140]]`. Deve sobrar espaço visível entre eles.
- **Traseira:** aberta, com um painel em cima e outro embaixo. Cestos e ímãs visíveis no 3D.

## 3 a 6. Caixas atuais, só com outra placa

Copie a caixa da Série 02 sem mudar nada além do texto da placa, em todas as vistas e no GLB. As
medidas, o quadro e os falantes são os da caixa de origem. A placa pode ficar mais larga para o
texto caber na mesma altura de letra.

| Pasta nova | Copiar de | Texto da placa |
|---|---|---|
| `cab.factory.brit-4x12-closed` | `cab.factory.brit-4x12` | `BRIT 4×12 CLOSED` |
| `cab.factory.open-1x12-american` | `cab.factory.open-1x12` | `OPEN 1×12 AMERICAN` |
| `visual.v30-4x12` | `visual.v30-4x12` | `SUA IR 4×12` |
| `visual.studio-2x12` | `visual.studio-2x12` | `SUA IR 2×12` |

As duas últimas são os lugares onde a pessoa carrega uma gravação própria. As pastas originais da
Série 02 continuam existindo.

## Conferência da Parte A

- 6 pastas, 6 GLBs, 1 `.blend`, `catalogo.json`, `README.md` e `LICENSE.txt` (MIT, Leandro).
- O `×` das placas é o sinal de multiplicação, não a letra x.
- No `open.png` da Tweed 4×10 há quatro falantes de 10"; no da Chime 2×12, dois de 12".
- Chime 2×12 e Studio 2×12 são fáceis de distinguir numa miniatura de 100 px.

---

# Parte B · Chave de canal em sete amps

Os sete amps já têm arte. O motor ganhou nove controles que não aparecem no desenho. O resto do
amp (vinil, tecido, placa, alça e cores) fica igual.

## O que entregar por amp

Na pasta `<id>/`: `body.png` (painel completo, sem knobs, chaves, LED e botão de energia),
`preview.png` (montado nos valores padrão) e `thumb.png` com 520 px de largura. `body.png` e
`preview.png` têm **o mesmo tamanho em pixels** dos atuais. Mais `models/<id>.glb`,
`catalogo.json`, `_shared/` com todas as peças usadas e `source/ibiFX-Serie-06B.blend`.

## Regras do painel

- **Redistribua os controles** na largura do painel. Registre os novos `center` e `width`. O
  quadro `W` × `H`, o painel, o LED, o botão de energia e a entrada continuam onde estão.
- Entre os centros de dois controles vizinhos, pelo menos 50 unidades. Os knobs mantêm o tamanho
  atual, ou no mínimo 32 unidades onde faltar espaço. `POWER MASTER` pode ocupar duas linhas.
- **Channel** é um seletor rotativo de três posições: `select-3-0.png` a `select-3-2.png`, da
  Série 05. As marcas ficam às 7h30, 12h e 4h30, na ordem do valor. No catálogo:
  `type: "switch"`, `switchStyle: "rotary"` e `asset` com as três imagens.
- **Channel e Bright do American Clean** têm duas posições: use as alavancas `toggle-0.png` e
  `toggle-1.png`, da Série 05, com `switchStyle: "toggle"`. O valor 0 fica à esquerda, e os dois
  nomes de posição são pintados no painel.
- Pinte `CHANNEL` no mesmo lugar e estilo dos outros nomes. Em volta do seletor, os nomes das
  posições em letra menor. Se não ficarem legíveis, use as abreviações da tabela.
- O app escreve o valor numa etiqueta logo abaixo de cada knob. Não ponha texto importante ali.
- As `key` seguem o `motor-serie-06.json`. O Gain destes amps agora é `2/gain`; o catálogo antigo
  ainda diz `2/drive`.

## Os sete amps

Ordem dos controles da esquerda para a direita. Em negrito, os novos.

| Amp | ID | Ordem no painel |
|---|---|---|
| American Clean | `amp.american-clean` | **Channel**, **Bright**, Volume, Bass, Middle, Treble, Sag, Power Master, Output |
| Tweed '59 | `amp.tweed-59` | **Channel**, Gain, Bass, Middle, Treble, Sag, Power Master, Output |
| Brit 45 | `amp.brit-plexi` | **Channel**, Gain, Bass, Middle, Treble, Presence, Sag, Power Master, Output |
| Brit 200 | `amp.brit-200` | **Channel**, Gain, Bass, Middle, Treble, Presence, Sag, Power Master, Output |
| Chime 30 | `amp.chime-30` | **Channel**, Gain, Bass, Treble, High Cut, Sag, Power Master, Output |
| Modern Hi-Gain | `amp.modern-hi-gain` | **Channel**, Gain, Bass, Middle, Treble, Sag, Power Master, Output |
| Brit Silver | `amp.brit-silver` | **Channel**, Gain, **Lead Master**, Bass, Middle, Treble, Presence, Sag, Power Master, Output |

| Amp | Posições do Channel, na ordem do valor | Abreviações | Padrão |
|---|---|---|---|
| American Clean | Normal, Vibrato | NOR, VIB | Normal |
| Tweed '59, Brit 45 e Brit 200 | Both, Bright, Normal | BOTH, BRI, NOR | Both |
| Chime 30 | Top Boost, Normal, Brilliant | TOP B, NOR, BRIL | Top Boost |
| Modern Hi-Gain | Clean, Vintage, Modern | CLN, VINT, MOD | Modern |
| Brit Silver | Lead, Rhythm, Rhythm Clip | LEAD, RHY, CLIP | Lead |

- O **Bright** do American Clean tem as posições Off e On. O padrão é On.
- O **Lead Master** do Brit Silver é um knob `darkgold.png`, igual aos outros do amp. Este é o
  painel mais apertado, com dez controles: comece por ele, para definir o tamanho do seletor.
- O **Brit 45** ainda se chama Brit Plexi na cena `ibiFX-Amps.blend`. A placa correta é `BRIT 45`,
  como no `preview.png` atual. O ID continua `amp.brit-plexi`.

## Conferência da Parte B

- 7 pastas, 7 GLBs, 1 `.blend`, `_shared/`, `catalogo.json`, `README.md` e `LICENSE.txt`.
- 61 controles ao todo: 9, 8, 9, 9, 8, 8 e 10, na ordem da primeira tabela.
- Um validador, como o da Série 04, compara o catálogo e os pivôs do GLB com o
  `motor-serie-06.json`: chaves, faixas, padrões e posições. Ele precisa passar.
- Com as peças sobre o `body.png`, a montagem fica igual ao `preview.png`.
