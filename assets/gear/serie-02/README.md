# Equipamentos Blender — Série 02

Importados do pacote `ibiFX-Amps-3D.zip`, fornecido por Leandro em 2026-12-18:
10 amplificadores, o rack Ironheart Master e quatro gabinetes, com 115 controles
no total. Os arquivos são dados de apresentação e não incluem áudio, IR ou NAM.

- `source/ibiFX-Amps.blend`: cena Blender original, com texturas incorporadas.
- `models/*.glb`: 15 modelos individuais glTF 2.0.
- `amp.*/`, `rack.*/`, `cab.*/`, `visual.*/`: painéis `body.png` sem controles e
  `preview.png` da pasta Prontos do pacote; gabinetes também têm `open.png`.
- `_shared/`: knobs, chaves de energia, toggles e LEDs.
- `catalogo.json`: catálogo original, sem conversão destrutiva.
- `LICENSE.txt`: licença MIT fornecida com os assets.

O frontend adapta o catálogo para o mesmo formato da Série 01. Posições são
frações da imagem frontal; `asset` indica a imagem da peça compartilhada.
Controles sem posição, como Mix dos gabinetes, aparecem somente no painel
lateral. O par `module:id` identifica parâmetros com nomes repetidos.

`cab.factory.*` são representações visuais das caixas de fábrica. `visual.*`
são gabinetes extras para apresentação de IRs importadas (na web, "Sua IR"); esses IDs não
identificam processadores ou arquivos de áudio do motor.

Em 2026-12-28 o Brit Plexi virou Brit 45: a placa foi refeita em `body.png`, `preview.png`
e nas duas texturas do GLB, com letras e números das outras placas da série. A cena em
`source/` ainda traz o nome antigo.

Nenhum patch C++ ou script do ZIP foi aplicado ou executado. Os GLBs e a cena
Blender ficam como fontes de arte e não entram no build público da web.

SHA-256 do ZIP original:
`ce41858ccd6899351365cf44cbd01f3e0281e48651e644aa5207343c3a5239a1`
