# ibiFX · Série 05

A série reúne um cabeçote, três pedais e quatro racks estéreo. Cada equipamento tem uma arte frontal, peças móveis para React e um modelo 3D. São 54 knobs e 10 chaves de parâmetro. O indicador de estado e o acionamento de cada aparelho são independentes desses 64 controles.

| Equipamento | ID | Quadro W × H | Knobs | Chaves | Inspiração |
|---|---|---:|---:|---:|---|
| Chime 30 | `amp.chime-30` | 756 × 357 | 7 | 0 | Combo britânico de 30 W com circuito Top Boost, interpretado como cabeçote de vinil, tecido em losango e cobre escovado. |
| Saturator | `stomp.saturator` | 114 × 154 | 5 | 0 | Saturação de válvula e fita, com esmalte âmbar, marfim e o símbolo do triodo. |
| Bit Crusher | `stomp.bit-crusher` | 104 × 148 | 4 | 0 | Consoles de 8 bits, inscrições em pixels e tinta verde-fósforo. |
| Ring Modulator | `stomp.ring-modulator` | 172 × 148 | 5 | 2 | Modulador de bancada com metal escovado e seletores de laboratório. |
| Plate Reverb | `rack.plate-reverb` | 496 × 100 | 8 | 0 | Reverb por vibração de placa metálica suspensa em quatro pontos. |
| Auto Pan | `rack.auto-pan` | 496 × 100 | 4 | 3 | Panner estéreo de estúdio com oscilador, envelope e seletor rotativo de sete formas. |
| Frequency Shifter | `rack.frequency-shifter` | 496 × 100 | 3 | 1 | Deslocador de frequência de bancada com sinais em quadratura e seletor de quatro modos. |
| Channel Strip | `rack.channel-strip` | 496 × 280 | 18 | 4 | Canal de mesa analógica com Input, Gate, Comp, EQ e Output, tampas por seção e instrumento de ponteiro. |

## Inspeção offline

Extraia o ZIP completo antes de abrir `extras/visualizador.html` no navegador. A vista 2D usa as peças da pasta `assets`. As vistas 3D carregam cópias incorporadas dos oito GLBs. Arraste um knob para ajustar, clique em uma chave para avançar uma posição e use a roda do mouse para aproximar o modelo 3D. A opção **Testar ponteiro** do Channel Strip aplica uma redução manual. O visualizador não acessa a entrada de áudio.

A prancha fica em `extras/prancha.jpg`. As vistas individuais em três quartos estão em `extras/perspectivas/`.

## Conteúdo

- Cada pasta de ID traz `thumb.png` com 520 pixels de largura, `preview.png` com o estado inicial e `body.png` sem as peças interativas. Os painéis completos usam quatro pixels por unidade de projeto e formato RGBA com fundo transparente. O ponteiro do Channel Strip fica no zero. Uma base adicional, `body-sem-ponteiro.png`, evita desenhar duas agulhas quando o medidor está ativo.
- `_shared/` contém as peças a sobrepor. A marca dos knobs fica às 12 horas. Os seletores têm uma imagem por posição, em ordem crescente de valor. O LED e a chave de energia têm estados ligado e desligado.
- `models/` contém oito GLBs, em metros, com Y para cima e texturas embutidas. Os pedais ficam deitados. Cabeçote e racks ficam na vertical.
- `source/ibiFX-Serie-05.blend` contém a cena editável no Blender 4.3.2 com 19 imagens empacotadas. Selecione a raiz de cada equipamento e abra Objeto → Propriedades personalizadas. Os parâmetros têm os nomes do painel. As chaves aceitam índices inteiros. `On` controla o acionamento e a luz, `Press` desloca o footswitch e `GR dB` move a agulha. As posições na cena organizam a apresentação. Cada GLB tem a própria origem.
- A caixa do Chime 30 é a `cab.factory.open-1x12` existente. O cabeçote não inclui uma segunda caixa.

## Coordenadas do catálogo

`center`, `statusLed`, `rockerCenter` e `footCenter` são centros normalizados no quadro W × H a partir do canto superior esquerdo. Use `translate(-50%, -50%)` para alinhar as peças. A dimensão horizontal de cada controle é `width * W`. As larguras do LED, do acionador e da chave de energia são, respectivamente, `ledDiameter * W`, `footWidth * W` e 30 unidades. O amp mantém também `ledCenter` e `ledWidth`.

As coordenadas locais em unidades de projeto seguem as convenções de cada família. Para todas elas, `center[0] = 0.5 + x / W`.

| Tipo | Conversão de y para a coordenada vertical no quadro |
|---|---|
| Pedais · Série 01 | `0.5 + (y - h / 2) / H`. A cota y desce a partir do topo da carcaça. |
| Cabeçote · Série 02 | `0.5 + (frame.centerY - y) / H`. A cota y sobe a partir do centro da caixa. |
| Racks · Série 04 | `0.5 + y / H`. A cota y desce a partir do centro da face. |

Nos knobs, aplique `-135 + 270 * (value - min) / (max - min)` graus em CSS. Use a rotação absoluta oposta em radianos no Y local do pivô do GLB. O catálogo do cabeçote usa o sufixo `.png` no campo `asset`. O carregador de imagens do aplicativo já trata esse sufixo.

Quando `type` é `switch`, use `asset[value - min]` e rotação CSS zero. Os desenhos do seletor de três, quatro ou sete posições já incorporam o ângulo da marca. `switchStyle` distingue `rotary` de `toggle`. Em 3D, os seletores rotativos seguem a fórmula dos knobs em passos inteiros. As alavancas têm um filho `part = Lever` que gira em Z local, de +0,54 rad a −0,54 rad.

| Equipamento | Controle | Posições na ordem do motor |
|---|---|---|
| Ring Modulator | Mode | Ring · FM · Resonator + · Resonator − |
| Ring Modulator | Mod Source | LFO · Envelope · S&H |
| Auto Pan | Source | LFO · Envelope |
| Auto Pan | Direction | L → R · R → L |
| Auto Pan | Shape | Sine · Triangle · Square · Saw Up · Saw Down · Half Sine · Steps |
| Frequency Shifter | Mode | Up · Down · Up & Down · Stereo |
| Channel Strip | Gate, Comp, EQ, HPF | Off · On |

Cada raiz traz `gearId`, `name` e `stereo`. Identifique cada pivô pelo par `gearId` e `controlKey`, também representado por `moduleOffset` e `parameterId`. A arte usa uma barra em `<module>/<id>`. A UI pode converter a barra em dois-pontos ao procurar a chave no estado do motor. No Chime 30, `4/gain` é Power Master e `7/gain` é Output. Os dois pivôs são independentes. `Status`, `Lens`, `Core`, `Power`, `Bypass` e `Plunger` identificam partes do mecanismo em `extras.part`.

## Visor do Channel Strip

O único visor é o instrumento analógico de redução de ganho. A escala passiva está impressa. A agulha repousa no zero à direita, sem iluminação ativa ou dados gravados. Os demais grafismos dos painéis são serigrafia.

- `meter = [-44, 80, 45]` conserva o formato da Série 04. O primeiro valor é o deslocamento horizontal do centro em unidades de projeto. A moldura mede 80 × 45 e o centro está em H/2.
- `meterRect` é o retângulo útil `[x, y, largura, altura]` normalizado a partir do canto superior esquerdo, sem translação. A abertura mede 75,2 × 40,2 unidades após descontar 2,4 de cada lado.
- `meterRangeDb = [-20, 0]`. O pivô está no ponto (204, 155) do quadro 496 × 280. `needle.pivot` é normalizado por W e H. O raio é `needle.radius * W = 27.2` unidades.
- A arte 2D móvel usa a base sem ponteiro e o SVG em `extras/rack.channel-strip/` cobrindo o quadro inteiro. O SVG aponta para cima. Posicione a origem da rotação CSS em `needle.pivot`. Para um valor assinado entre −20 e 0 dB, o ângulo é `54 + 5.4 * db` graus. Quando o motor retorna a magnitude positiva da redução, use `db = -Math.min(20, Math.max(0, reducao))`.
- No GLB, a superfície traz `displayField = meter`. O pivô `part = Needle` traz `minDb`, `maxDb`, `minAngleDeg` e `maxAngleDeg`. Use o negativo do ângulo CSS em radianos no Y local.

## Instalação e verificação

A referência do pacote é a revisão `e101d83700d75e7045a2744e645e83a31106b344` de Logx10/IbiFX. O ZIP contém `assets/gear/serie-05/` e `extras/`. A partir da raiz extraída, execute o comando abaixo com Node.js 18 ou posterior. Nenhum pacote npm é necessário.

```sh
node extras/validar.mjs
```

Para conferir outra cópia do arquivo do motor, passe o caminho como primeiro argumento. Um segundo argumento opcional seleciona a pasta de implantação. O validador exige igualdade exata nos IDs, módulos, rótulos, faixas, valores iniciais e posições nomeadas. A tolerância numérica aplica-se apenas à geometria e às rotações do GLB.

Copie a pasta da série para `assets/gear/`. O ajuste opcional em `extras/serie-05-react.patch` registra os oito equipamentos, associa a caixa aberta ao Chime 30, oferece todas as posições dos seletores e direciona o medidor do Channel Strip ao componente de ponteiro. Para usá-lo, a partir da raiz do repositório com o patch em `extras/`, execute estes comandos.

```sh
git apply --check extras/serie-05-react.patch
git apply extras/serie-05-react.patch
```

O ajuste pressupõe que os oito modelos já estejam no catálogo de áudio gerado. A animação ao vivo depende dos dados de redução da instância. Nenhum processamento de áudio faz parte desta entrega.

## Licença

MIT · Copyright (c) 2026 Leandro. Os termos completos estão em `LICENSE.txt`.
