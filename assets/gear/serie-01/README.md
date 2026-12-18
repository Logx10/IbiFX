# Equipamentos Blender — Série 01

Assets importados do pacote `ibiFX-Pedais-3D.zip` fornecido por Leandro em
2026-12-18. Esta entrega contém **21 pedais**; não contém amplificadores ou
cabinets. As imagens, a geometria e o catálogo são dados de apresentação.
Eles não acrescentam processadores ao motor de áudio.

- `source/ibiFX.blend`: cena original para edição no Blender.
- `models/*.glb`: exportações glTF 2.0 individuais, com texturas incorporadas.
- `stomp.*/`: corpo frontal, knobs, miniaturas e pranchas já renderizados.
- `_shared/`: LEDs, acionador, chaves e cursor compartilhados.
- `catalogo.json`: IDs, medidas, posições e parâmetros da coleção original.
- `LICENSE.txt`: licença MIT fornecida com os assets.

O catálogo vem de uma revisão anterior do IbiFX. Antes de controlar áudio,
conferir cada par `module`/`id` contra o catálogo C++ atual. Coordenadas de
interface são frações da imagem; não representam medidas físicas verificadas.
Os valores `min`, `max` e `value` pertencem ao parâmetro original, e não são
necessariamente normalizados. O ID visual deve continuar igual ao `gearId`.

Os GLBs usam metros, Y para cima, e contêm pivôs identificados por propriedades
`parameterId` e `moduleOffset`. Drivers do Blender não são transferidos para
o navegador; a animação deve ser comandada pelo estado da interface.

O HTML demonstrativo, os scripts Python e o patch C++ incluídos no ZIP não
foram incorporados nem executados. O app consome apenas os assets selecionados.

SHA-256 do ZIP original:
`49c53713315f2c80e477bb4f6f4f61bb68278aab2db1a45093a11efcd96f3bd8`
