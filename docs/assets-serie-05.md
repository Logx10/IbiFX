# Série 05 · Assets a produzir

> **Entregue e integrado em 23/12/2026.** A arte está em `assets/gear/serie-05/` (veja o README de lá). Este arquivo fica como o pedido original.

Oito equipamentos novos aparecem hoje como cards de texto (sem arte). São um amp, três pedais e quatro racks. Todos funcionam sem arte. Esta é a lista para a arte.

As regras de sempre continuam valendo:

- Sem logotipo nem nome de fabricante. Parecer com o equipamento real pode.
- Cada pasta `assets/gear/serie-05/<id>/` leva `thumb.png`, `preview.png` e `body.png` sem os controles, com fundo transparente.
- Também entram:
  - `models/<id>.glb`, com pivôs por controle (`gearId`, `parameterId`, `moduleOffset`, `controlKey`);
  - `catalogo.json`, no formato da Série 04;
  - `source/ibiFX-Serie-05.blend`.
- Os knobs e as chaves podem reaproveitar os `_shared`.
- Os controles com posições nomeadas são chaves (`type: "switch"`).
- O que for marcado como **visor** precisa de uma área apagada na arte e do retângulo `[x, y, largura, altura]` no catálogo, em frações do quadro, como na Série 04.

## Amp

### Chime 30 · `amp.chime-30`

- **Como é:** um combo britânico de 30 W com Top Boost, com painel de cima cor de cobre, grade de tecido em losango e cantoneiras. Pode ser só o cabeçote, como os outros amps da biblioteca.
- **Família:** Limpo.
- **Caixa:** usa a `cab.factory.open-1x12` (aberta atrás), que já existe.
- **Controles:**
  - o Treble e o Bass mexem juntos no som, porque é uma rede só;
  - não há Middle;
  - o High Cut fica onde o original tem o Cut.

| Controle | módulo / id | faixa · padrão |
|---|---|---|
| Gain | 2 / `gain` (na arte, `drive`) | 0–1 · 0,35 |
| Bass | 3 / `bass` | 0–1 · 0,4 |
| Treble | 3 / `treble` | 0–1 · 0,6 |
| High Cut | 6 / `frequency` | 450–12000 Hz · 9000 |
| Sag | 5 / `sag` | 0–1 · 0,22 |
| Power Master | 4 / `gain` | 0–8 · 4 |
| Output | 7 / `gain` | 0–0,54 · 0,21 |

## Pedais (mono, todos no módulo 0)

### Saturator · `stomp.saturator`
Família Saturação. Pedal compacto de cor quente.

| Controle | id | faixa · padrão |
|---|---|---|
| Drive | `drive` | 0–36 dB · 12 |
| Asymmetry | `asymmetry` | 0–1 · 0 |
| Tone | `tone` | 1–20 kHz · 20000 (desligado no máximo) |
| Mix | `mix` | 0–1 · 1 |
| Output | `output` | −24–12 dB · 0 |

### Bit Crusher · `stomp.bit-crusher`
Família Lo-Fi. A cara pode lembrar um videogame antigo, com pixels e verde de tela de fósforo.

| Controle | id | faixa · padrão |
|---|---|---|
| Bit Depth | `bits` | 1–24 · 6 |
| Sample Rate | `rate` | 500–48000 Hz · 11025 |
| Noise | `noise` | 0–1 · 0 |
| Mix | `mix` | 0–1 · 1 |

### Ring Modulator · `stomp.ring-modulator`
Família Modulação. Visual de laboratório, com chaves grandes.

| Controle | id | faixa · padrão |
|---|---|---|
| Mode (chave de 4) | `mode` | Ring, FM, Resonator +, Resonator − |
| Frequency | `frequency` | 20–5000 Hz · 440 |
| Resonance | `resonance` | 0–0,95 · 0,5 |
| Mod Source (chave de 3) | `source` | LFO, Envelope, S&H |
| Mod Rate | `rate` | 0,05–20 Hz · 1 |
| Mod Depth | `depth` | 0–1 · 0 |
| Mix | `mix` | 0–1 · 0,6 |

## Racks (estéreo, indicação L·R)

### Plate Reverb · `rack.plate-reverb`
Família Reverb. Rack de 1U ou 2U. Pode lembrar uma placa de metal suspensa.

| Controle | id | faixa · padrão |
|---|---|---|
| Mix | `mix` | 0–1 · 0,25 |
| Pre-Delay | `predelay` | 0–250 ms · 20 |
| Decay | `decay` | 0,1–20 s · 2,5 |
| Size | `size` | 0–1 · 0,5 |
| HF Damping | `damping` | 1–20 kHz · 10000 |
| Diffusion | `diffusion` | 0–1 · 0,85 |
| Width | `width` | 0–1 · 1 |
| Low Cut | `lowcut` | 20–1000 Hz · 20 |

### Auto Pan · `rack.auto-pan`
Família Modulação. Rack de 1U.

| Controle | id | faixa · padrão |
|---|---|---|
| Output | `output` | −24–12 dB · 0 |
| Depth | `depth` | 0–1 · 0,8 |
| Position | `position` | −1 (L) a 1 (R) · 0 |
| Source (chave) | `source` | LFO, Envelope |
| Direction (chave) | `direction` | L → R, R → L |
| Rate | `rate` | 0,01–20 Hz · 0,5 |
| Shape (chave de 7) | `shape` | Sine, Triangle, Square, Saw Up, Saw Down, Half Sine, Steps |

### Frequency Shifter · `rack.frequency-shifter`
Família Transposição. Rack de 1U.

| Controle | id | faixa · padrão |
|---|---|---|
| Frequency | `frequency` | 0,01–5000 Hz · 3 |
| Mode (chave de 4) | `mode` | Up, Down, Up & Down, Stereo |
| Feedback | `feedback` | 0–0,7 · 0 |
| Mix | `mix` | 0–1 · 0,5 |

### Channel Strip · `rack.channel-strip`
Família Mixagem. Rack de 2U ou 3U no visual de mesa de som, com as seções em sequência: Input, Gate, Comp, EQ, Output.

- **Visor:** precisa de um medidor de redução de ganho (`meter`, com ponteiro ou LEDs, de 0 a −20 dB). O motor já mede a redução do gate somada à do compressor.
- **Chaves:** as quatro chaves On/Off são `type: "switch"`.

| Seção | Controles (id · faixa · padrão) |
|---|---|
| Input | `input` · ±24 dB · 0 |
| Gate | `gate_on` (chave) · desligado; `gate_threshold` · −80–0 dB · −50; `gate_range` · 0–80 dB · 40; `gate_release` · 1–4000 ms · 150 |
| Comp | `comp_on` (chave) · desligado; `comp_threshold` · −60–0 dB · −18; `comp_ratio` · 1–100 · 3; `comp_attack` · 0,01–300 ms · 10; `comp_release` · 5–3000 ms · 120; `comp_makeup` · 0–40 dB · 0 |
| EQ | `eq_on` (chave) · ligado; `eq_hpf_on` (chave) · desligado; `eq_hpf_freq` · 10–2000 Hz · 80; `eq_low_gain` · ±24 dB · 0; `eq_low_freq` · 20–1000 Hz · 100; `eq_mid_gain` · ±24 dB · 0; `eq_mid_freq` · 100–8000 Hz · 1000; `eq_mid_q` · 0,1–10 · 1; `eq_high_gain` · ±24 dB · 0; `eq_high_freq` · 1–20 kHz · 8000 |
| Output | `output` · ±24 dB · 0 |

São 22 controles.
