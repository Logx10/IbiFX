# Modo 3D e zoom do painel

O editor de equipamento tem dois modos, escolhidos no seletor **2D | 3D** da
barra do editor. A escolha fica salva no navegador.

## 2D: zoom do painel

- **＋ e −** no canto do palco ampliam até 400 %. O ＋ mira o centro dos
  controles, então num amp largo como o Ironheart 120 ele vai direto ao painel.
- **Ctrl/⌘ + roda** e a **pinça do trackpad** ampliam no ponto do cursor.
- Com zoom, **arrastar o fundo ou a carcaça** move a vista. Knobs, chaves e
  acionadores continuam funcionando como antes.
- O botão com a porcentagem volta ao encaixe inteiro.
- **Valores** liga ou desliga o valor de cada controle, em texto nítido,
  embaixo do knob. Vem ligado.

## 3D: o rig inteiro

- Pedais numa pedaleira na frente, na ordem da cadeia, ligados por cabos.
  Amps em cima da caixa que os segue, apoiados na tampa: a alça da caixa some
  embaixo deles. Racks empilhados numa coluna própria.
  Uma prévia da biblioteca aparece sozinha.
- Vistas: **Conjunto**, **Pedaleira** (de cima), **Amp e caixa** (de frente)
  e **Foco** (só o equipamento selecionado).
- Arrastar gira a câmera, a roda amplia na direção do cursor, o botão
  direito move. Duplo clique num equipamento abre o Foco nele.
- Arrastar um knob ajusta o parâmetro (Shift para ajuste fino, duplo clique
  restaura). Clique numa chave alterna. Clique no acionador do pedal, na
  chave Power do amp ou no Bypass do rack liga e desliga. Passar o mouse
  mostra o nome e o valor do controle.
- Os valores vêm do mesmo estado do 2D e do motor: mudar no 3D muda o som e
  os sliders de Controles, e vice-versa.

## Modelos

Os GLBs ficam em `assets/gear/serie-*/models`, um por equipamento, com pivôs
que trazem `parameterId` e `moduleOffset` (ou `controlKey`). O 3D gira esses
pivôs: knob no eixo Y local, `−(−135° + 270° × fração)`; alavancas no eixo
original delas; faders deslocam em Z; o wah inclina em X.

O build gera `models/<série>/<id>.glb.gz` com gzip e
o navegador descomprime com `DecompressionStream`. three.js e os modelos só
baixam quando alguém abre o 3D. `verify:dist` confere um GLB inteiro por
equipamento e tem orçamento próprio para eles; `tests/web-models.test.mjs`
confere que todo controle do motor acha seu pivô. Os controles de segundo
microfone das caixas não têm peça física e não aparecem no 3D.

Código: `apps/web/src/gear/three/stage.ts` (cena), `Rig3D.tsx` (interface) e
`useStageZoom.ts` (zoom 2D).
