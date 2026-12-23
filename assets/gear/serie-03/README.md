# ibiFX — Série 03

A série acrescenta 2 pedais, 10 processadores de rack e 2 equalizadores com painel de rack. São 14 modelos e 39 controles do motor. O ID legado `stomp.green-screamer-808-circuit` usa os arquivos de `stomp.green-screamer` da Série 01. A compatibilidade com esse ID fica no patch do frontend.

## Arquivos

- Cada pasta de equipamento contém `thumb.png` para a biblioteca e a cadeia, `preview.png` para a imagem completa e `body.png` para a montagem interativa. Os PNGs têm fundo transparente.
- `_shared` contém oito knobs com o marcador às 12 horas, um acionador de pedal, as duas posições da chave de rack e os dois estados do LED.
- `catalogo.json` contém as posições, dimensões e vínculos de parâmetros. Os valores e as faixas em execução continuam vindo do motor.
- `models` contém um GLB por equipamento, com texturas incorporadas e pivôs separados.
- `source/ibiFX-Serie-03.blend` contém a cena de produção no Blender 4.3.2. As imagens estão empacotadas. Os PNGs e os GLBs contêm um estado de referência estático. O frontend integrado e o visualizador Live desenham a medição por cima do visor.

## Coordenadas e animação

Use as frações de `center` e `width` em relação ao quadro completo `W × H`. O ponto inicial fica no alto à esquerda. No painel 2D, posicione a peça com uma translação de −50% nos dois eixos. A largura do acionador do rack é `30 / W`. Os eixos `x` e `y` dos controles são deslocamentos a partir do centro em milímetros de projeto, com Y positivo para baixo. As cotas definem a cena e não representam medições de equipamento físico.

A rotação CSS de cada knob em graus é `-135 + 270 * (value - min) / (max - min)`. Para os GLBs, aplique o ângulo oposto em radianos ao eixo Y local do pivô. O glTF usa metros e Y para cima. Os pedais ficam deitados e as frentes dos racks ficam na vertical. A raiz inclui `gearId`. Os pivôs incluem `parameterId`, `moduleOffset` e `controlKey`. O campo `part` indica LED, lente, acionador, visor ou chave. Os drivers são exclusivos do Blender.

No Blender, selecione a raiz do equipamento e abra as propriedades personalizadas do objeto. Os parâmetros giram os botões. A propriedade `On` controla o LED e a chave. Nos pedais, `Press` desloca o acionador. Use o teclado numérico 0 para alternar a câmera e F12 para renderizar.

A placa de alta passagem usa um parâmetro de 20 a 2.000 Hz. O controle Level do Tone Stack pertence ao segundo módulo da receita, com endereço `1:gain`. Os dois pedais de pitch usam passos inteiros para semitons. Os três efeitos estéreo mantêm a indicação L·R.

Esta série segue a identidade dos modelos anteriores. Referência de integração no repositório Logx10/IbiFX, revisão `f430668e0342c97550681d443c4677f3230b9562`.
