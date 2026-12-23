# ibiFX · Pedido de arte da Série 05

Preciso da arte da Série 05 do ibiFX, um simulador de guitarra com interface em React (painéis 2D e palco 3D). São 8 equipamentos novos: 1 amplificador, 3 pedais e 4 racks. O áudio deles já existe e funciona; falta só a arte. Hoje eles aparecem como cards de texto.

Envie tudo num arquivo `ibiFX-Serie-05.zip`, no mesmo formato das séries anteriores. A Série 04 (Studio EQ, Studio Compressor e Maximizer) é o modelo mais recente.

## Referências

- Repositório: Logx10/IbiFX, branch `main`, revisão `e101d83`. As Séries 01 a 04 estão em `assets/gear/serie-0X/`, cada uma com README, `catalogo.json`, `_shared/`, `models/` e `source/`.
- O arquivo anexo `motor-serie-05.json` é a fonte da verdade dos controles: `key`, `id`, `module`, faixa, valor padrão e posições nomeadas. Os controles da arte precisam bater com ele, sem tolerância nos limites.
- Siga o formato de catálogo da série de cada tipo:
  - o pedal, como na Série 01 (`assets/gear/serie-01/catalogo.json`);
  - o amp, como na Série 02 (`assets/gear/serie-02/catalogo.json`);
  - os racks, como na Série 04 (`assets/gear/serie-04/catalogo.json`), com `W`, `H`, `controls` (`center`, `width`, `asset`, `type`), `statusLed`, `ledDiameter` e `rockerCenter`.

## Regras

1. **Sem marcas.** Nenhum logotipo, nome ou fonte característica de fabricante real, na arte, nos nomes ou no catálogo. Parecer com o equipamento real pode. O modelo que inspirou cada peça pode ser citado só no README. A marca ibiFX pode aparecer, como nas séries anteriores.
2. **Nomes do painel:** use os `label` do JSON. As posições nomeadas das chaves estão em `choices`.
3. **Controles:**
   - todo controle do JSON aparece na arte;
   - um controle com `choices` é uma chave (`type: "switch"`), com uma posição por item;
   - os demais são knobs (`type: "knob"`), com a marca às 12 horas na imagem e o ângulo de −135° a +135°;
   - pode reaproveitar os `_shared` das séries anteriores.
4. **Por equipamento**, uma pasta `<id>/` com:
   - `thumb.png`, com 520 px de largura;
   - `preview.png`, com o equipamento montado nos valores padrão;
   - `body.png`, só o painel, sem knobs, chaves e LED.

   Os PNGs são RGBA com fundo transparente, a quatro pixels por unidade de projeto, como na Série 04.
5. **3D:**
   - um `models/<id>.glb` por equipamento, em metros, com Y para cima e texturas embutidas;
   - o pivô de cada controle leva em `extras` os campos `gearId`, `parameterId`, `moduleOffset` e `controlKey` (`"<module>/<id>"`);
   - a raiz leva `gearId`, `name` e `stereo`;
   - o LED de status e a chave de energia seguem o padrão da Série 04 (`part`: `Status`, `Lens`, `Core`, `Power`).
6. **Fonte:** `source/ibiFX-Serie-05.blend` editável, com as imagens empacotadas. As propriedades personalizadas na raiz giram os controles, como na Série 04.
7. **Visor:** só o Channel Strip tem um (veja abaixo). Na arte ele fica apagado, e o app desenha por cima.
8. **README.md:**
   - a tabela da série;
   - as coordenadas e os visores;
   - a inspiração de cada peça;
   - a licença em `LICENSE.txt` (MIT, Leandro, como antes).
9. **Validador:** inclua um validador, como o `extras/validar.mjs` da Série 04. Ele confere o catálogo contra o `motor-serie-05.json` (ids, faixas, padrões e chaves) e o GLB (um pivô por controle, com os `extras` certos).

## Os 8 equipamentos

### 1. Chime 30 · `amp.chime-30` (amplificador)
- **Inspiração:** o combo britânico clássico de 30 W, com o circuito Top Boost.
- **Visual:**
  - painel de controle em cima, cor de cobre ou bronze escovado;
  - frente com grade de tecido em losango, cinza-escuro ou marrom-escuro;
  - vinil escuro, cantoneiras e alça.
- **Formato:** cabeçote no formato e na escala dos amps da Série 02 (por exemplo, W 756 × H 357).
- **Controles:** 7 knobs, na ordem do JSON: Gain, Bass, Treble, High Cut, Sag, Power Master, Output.
  - Este amp tem controles em módulos diferentes, então a `key` tem o módulo na frente: `2/drive`, `3/bass`, `3/treble`, `6/frequency`, `5/sag`, `4/gain`, `7/gain`.
  - Atenção: `4/gain` e `7/gain` têm o mesmo `id`, e o que os separa é o módulo.
- **Caixa:** usa a `cab.factory.open-1x12`, que já existe; não precisa desenhar.

### 2. Saturator · `stomp.saturator` (pedal)
- **Inspiração:** saturação de válvula ou de fita num pedal.
- **Visual:** cor quente (âmbar, creme ou vinho), talvez com uma janelinha de válvula.
- **Controles:** 5 knobs: Drive, Asymmetry, Tone, Mix, Output.

### 3. Bit Crusher · `stomp.bit-crusher` (pedal)
- **Inspiração:** som de videogame antigo.
- **Visual:** cara de console retrô, com pixels e verde de tela de fósforo.
- **Controles:** 4 knobs: Bit Depth, Sample Rate, Noise, Mix.

### 4. Ring Modulator · `stomp.ring-modulator` (pedal)
- **Inspiração:** modulador em anel de laboratório.
- **Visual:** metal, chaves grandes, ar de equipamento de teste.
- **Controles:**
  - 2 chaves: Mode, com 4 posições, e Mod Source, com 3;
  - 5 knobs: Frequency, Resonance, Mod Rate, Mod Depth, Mix.
- **Tamanho:** é o pedal com mais controles. Pode ser um pouco mais largo, como os maiores da Série 01.

### 5. Plate Reverb · `rack.plate-reverb` (rack, estéreo L·R)
- **Inspiração:** a placa de reverb de estúdio.
- **Visual:** pode lembrar uma placa metálica suspensa.
- **Formato:** 1U (496 × 100) ou 2U.
- **Controles:** 8 knobs: Mix, Pre-Delay, Decay, Size, HF Damping, Diffusion, Width, Low Cut.

### 6. Auto Pan · `rack.auto-pan` (rack, estéreo L·R)
- **Formato:** 1U.
- **Controles:**
  - 5 knobs: Output, Depth, Position, Rate e Shape (seletor de 7 posições: Sine, Triangle, Square, Saw Up, Saw Down, Half Sine, Steps; com 7 posições, prefira um knob seletor com as marcas, `type: "switch"`);
  - 2 chaves: Source (LFO e Envelope) e Direction (L → R e R → L).

### 7. Frequency Shifter · `rack.frequency-shifter` (rack, estéreo L·R)
- **Formato:** 1U.
- **Controles:**
  - 3 knobs: Frequency, Feedback, Mix;
  - 1 chave de 4 posições: Mode (Up, Down, Up & Down, Stereo).

### 8. Channel Strip · `rack.channel-strip` (rack, estéreo L·R)
- **Inspiração:** o canal de uma mesa de som analógica de estúdio.
- **Formato:** 2U ou 3U (496 × 190 ou 496 × 280).
- **Controles:** 22 no total, divididos em seções da esquerda para a direita: Input, Gate, Comp, EQ, Output.
  - 4 chaves On/Off (Off e On): `gate_on`, `comp_on`, `eq_on`, `eq_hpf_on`.
  - Os demais são knobs.
  - Os knobs de ganho do EQ (`eq_low_gain`, `eq_mid_gain`, `eq_high_gain`) são centrados no 0.
  - Use cores de tampa por seção, como numa mesa.
- **Visor:** um medidor de redução de ganho de 0 a −20 dB, com ponteiro (como o Studio Compressor da Série 04) ou barra de LEDs. No catálogo, registre:
  - `meter`;
  - `meterRect` (`[x, y, largura, altura]`, em frações do quadro);
  - `meterRangeDb: [-20, 0]`;
  - se for ponteiro, `needle` (`pivot`, `radius`, `minDeg`, `restDeg`).

  No GLB:
  - a superfície do visor expõe `displayField: "meter"`;
  - o ponteiro é um pivô com `part: "Needle"` (mais `minDb`, `maxDb`, `minAngleDeg`, `maxAngleDeg`), com o repouso em 0 dB.

  Se for ponteiro, mande também `extras/rack.channel-strip/body-sem-ponteiro.png` e `ponteiro.svg`, como na Série 04.

## Conferência antes de enviar

- 8 pastas de equipamento, 8 GLBs e 1 `.blend`, mais `catalogo.json`, `README.md`, `LICENSE.txt` e o validador.
- 64 controles no total, todos presentes na arte, no catálogo e no GLB, com `key`, faixa e padrão iguais aos do `motor-serie-05.json`.
- Nenhuma marca real em lugar nenhum.
- O validador passa.
