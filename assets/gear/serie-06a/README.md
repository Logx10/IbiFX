# ibiFX · Série 06A · Caixas

O pacote reúne as seis caixas da Parte A. A pasta de destino é `assets/gear/serie-06a/`. A Série 02 permanece intacta. Os IDs `visual.*` correspondem a imagens de caixas para respostas de impulso importadas pelo usuário. O pacote contém somente arte.

| ID | Placa | Corpo em mm (L × A × P) | Quadro W × H | centerY | Falantes |
|---|---|---|---|---|---|
| `cab.factory.chime-2x12` | CHIME 2×12 | 700 × 520 × 260 | 736 × 595 | 8 | 2 de 12″ |
| `cab.factory.tweed-4x10` | TWEED 4×10 | 600 × 580 × 270 | 636 × 655 | 8 | 4 de 10″ |
| `cab.factory.brit-4x12-closed` | BRIT 4×12 CLOSED | 760 × 748 × 353 | 856 × 804 | −4 | 4 de 12″ |
| `cab.factory.open-1x12-american` | OPEN 1×12 AMERICAN | 580 × 478 × 267 | 616 × 553 | 8 | 1 de 12″ |
| `visual.v30-4x12` | SUA IR 4×12 | 777 × 761 × 361 | 873 × 817 | −4 | 4 de 12″ |
| `visual.studio-2x12` | SUA IR 2×12 | 724 × 501 × 300 | 820 × 557 | −4 | 2 de 12″ |

## Imagens e coordenadas

Cada pasta contém PNGs RGBA com transparência. As vistas frontais ortográficas têm 1040 px de largura. `preview.png` e `body.png` são idênticos. Em `open.png`, a grade sai para mostrar os falantes. `thumb.png` tem 520 px de largura. A Chime e a Tweed incluem `rear.png` com a vista traseira.

O arquivo `catalogo.json` segue a estrutura da Série 02. Os centros em `speakers` usam milímetros a partir do centro da caixa, com X para a direita e Y para cima. Para projetar um centro (x, y) em frações do quadro a partir do canto superior esquerdo, use `u = 0.5 + x/W` e `v = 0.5 + (frame.centerY - y)/H`.

## Palco 3D

Os arquivos `models/<id>.glb` usam metros, eixo Y para cima e texturas internas. Cada raiz contém `gearId`, `name` e `stereo`. O nó vazio de Mix usa `gearId` da caixa, `parameterId = "mix"`, `moduleOffset = 0` e `controlKey = "0/mix"`. No catálogo, o controle tem tipo `mix`, faixa de 0 a 1 e padrão 1. Ele aparece apenas na interface do aplicativo.

O grupo com `extras.isGrille = 1` permite ocultar o tecido, a placa e a assinatura juntos. Nas quatro caixas da Série 02, o grupo opcional `extras.isMicrophone = 1` deve ficar oculto para reproduzir as vistas do catálogo.

A cena editável `source/ibiFX-Serie-06A.blend` foi salva no Blender 4.3.2 com as imagens empacotadas. Cada caixa tem uma coleção. Na raiz, use a propriedade `Grade` em 0 para expor os falantes ou em 1 para montar a grade.

## Conferência

- A Chime acompanha o Chime 30 e a Tweed conserva o tecido aprovado do Tweed ’59. As duas têm painéis traseiros superior e inferior, cestos e ímãs modelados. Os diâmetros medidos são 304,8 mm e 254 mm, respectivamente. Os aros adjacentes da Tweed ficam a 26 mm entre si.
- Nas quatro variantes da Série 02, os nomes foram atualizados nas placas frontais e traseiras. A Brit e a Open receberam placas frontais mais largas. A tipografia é Unbounded SemiBold com o sinal de multiplicação U+00D7.
- As seis caixas foram reabertas no Blender. A validação glTF registrou zero erros e zero avisos. As grades foram testadas na cena e as posições dos falantes foram verificadas nos modelos reimportados.
- A Chime marrom e a caixa vinho de dois falantes da Série 02 permanecem distinguíveis a 100 px de largura.

Licença MIT de Leandro em `LICENSE.txt`.
