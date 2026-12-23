# Série 04 · Processadores de estúdio

| ID | Equipamento | Quadro | Controles | Área útil |
|---|---|---|---|---|
| `eq.studio` | Studio EQ · 3U | 496 × 280 | 16 | `screen` |
| `rack.studio-compressor` | Studio Compressor · 1U · L·R | 496 × 100 | 8 | `meter`, `meterRect`, `needle` |
| `rack.maximizer` | Maximizer · 1U · L·R | 496 × 100 | 3 | `meter`, `meterRect`, `display` |

## Uso no projeto

A pasta `assets/gear/serie-04/` é autocontida. A estrutura segue a Série 03. Os arquivos de `_shared` incluem os botões com a marca às 12 horas, o LED e a chave nas duas posições. Os PNGs são RGBA. As miniaturas têm 520 px de largura. Os painéis têm quatro pixels por unidade de projeto, com 1984 × 1120 px para 3U e 1984 × 400 px para 1U.

- `<id>/thumb.png` serve à biblioteca e à cadeia.
- `<id>/preview.png` mostra o equipamento montado com os valores de fábrica.
- `<id>/body.png` recebe os knobs, a chave e o LED como camadas. O compressor mantém o ponteiro em 0 dB. O pacote inclui uma versão adicional para animá-lo, descrita abaixo.
- `models/<id>.glb` contém malhas, materiais e texturas incorporadas.
- `source/ibiFX-Serie-04.blend` contém os três racks editáveis no Blender 4.3.2, com imagens empacotadas. Selecione a raiz do equipamento e abra Objeto → Propriedades personalizadas. Os parâmetros giram os knobs. `On` aciona o LED e a chave. `GR dB` move o ponteiro.

A referência de integração é Logx10/IbiFX, branch `feat/serie-03-3d`, revisão `933f6bdb343c830b8163c62e98d4658a04599554`. A entrega não modifica o código do aplicativo. Para mostrar a arte, registre a série em `apps/web/src/gear/catalog.ts` com categoria `Rack` e inclua os três IDs na verificação de vínculos de `tests/web-wasm.test.mjs`. Ao migrar o editor do EQ, preserve o gráfico do editor atual e posicione-o em `screen`. Os índices locais 0, 1 e 2 pertencem a esta série. Evite usá-los como índices do adaptador de áudio da Série 03.

## Coordenadas e interação

A origem do quadro completo fica no canto superior esquerdo. `center`, `statusLed` e `rockerCenter` são pares normalizados. Aplique uma translação de −50% nos dois eixos ao posicionar as peças. As larguras são frações de W. Use `width` para o knob, `ledDiameter` para o indicador e `30 / W` para a chave. A imagem do knob está em `_shared/<asset>.png`.

A chave de cada knob é `0/<id>` na arte e `0:<id>` no motor. O parâmetro usa o módulo zero. Leia os valores de execução do motor. Para a rotação do knob em CSS, use `graus = -135 + 270 * (valor - min) / (max - min)`. Para o GLB, aplique `-graus * Math.PI / 180` ao eixo Y local do pivô. Defina o ângulo absoluto. As peças já estão na orientação inicial de fábrica.

O GLB usa metros e Y para cima. O pivô de cada knob contém `gearId`, `parameterId`, `moduleOffset` e `controlKey` em `extras`. As malhas da superfície dos visores expõem `displayField` com o respectivo nome, `screen`, `meter` ou `display`.

## Visores

- `screen`, `meterRect` e `display` usam `[x, y, largura, altura]` em frações do quadro, já descontada a moldura. Aplique os valores no canto superior esquerdo da sobreposição, sem translação adicional. O visor do EQ ocupa 45,81% da largura, com grade logarítmica de 20 Hz a 20 kHz. O fundo não inclui resposta nem espectro. O Maximizer tem áreas apagadas independentes para a barra de redução e para LUFS e dBTP.
- `meter` conserva o trio do Output Limiter da Série 03, em unidades de projeto. Os itens são deslocamento horizontal do centro, largura e altura da moldura. O centro vertical fica em H/2. Subtraia 4,8 da largura e da altura para obter a área útil, ou use diretamente `meterRect`.
- `gainReductionDb()` devolve o tamanho positivo da redução. Para a escala com sinal, use `db = -Math.min(limite, Math.max(0, reducao))`. O limite é 20 no compressor e 12 no Maximizer. O compressor tem 0 à direita. A barra do Maximizer cresce da direita para a esquerda.

## Ponteiro em movimento

O GLB do compressor traz um pivô com `part === "Needle"`. Em 2D, para evitar a sobreposição de duas agulhas, use a base extra `extras/rack.studio-compressor/body-sem-ponteiro.png` e `ponteiro.svg` sobreposto ao quadro inteiro. Copie essas duas peças extras se a sua interface precisar delas. O arquivo SVG aponta para cima. Defina a origem da rotação em `needle.pivot` como porcentagem do quadro. Aplique `54 + 5.4 * db` graus em CSS ou o seu negativo em radianos ao eixo Y local no GLB. A posição inicial é +54° em CSS e −54° no GLB.
