# Assets dos equipamentos

Lista dos equipamentos do catálogo (`src/GearLibrary.cpp`) para produção de
ilustrações. O checklist de progresso está em `assets-equipamentos.xlsx`.

O código usa nomes genéricos. Só o Tweed '59 (e o tone stack, que é o mesmo
circuito) tem a referência escrita no código: o Fender '59 Bassman. As demais
são uma leitura do nome, da cor e do som descrito, marcadas como *inferido*.

Os equipamentos são homenagens white label aos modelos que serviram de base
para a modelagem. O asset pode lembrar o original no formato, nas cores e no
painel, mas não leva logo, nome nem marca do fabricante. O nome exibido é
sempre o do IbiFX (Green Screamer, Brit 800...).

## Pedais (Stomp)

| Nome no IbiFX | Id | Provável referência | Knobs |
|---|---|---|---|
| Noise Gate | `stomp.gate` | Boss NS-2 em série, com detector retificado, controle Decay e VCA | Threshold, Release |
| Orange Squeeze | `stomp.orange-squeeze` | MXR Dyna Comp com CA3080, detector de onda completa e Sensitivity na corrente do OTA | Sensitivity, Output |
| Iron Clamp | `stomp.iron-clamp` | Original do IbiFX, no espírito dos compressores com blend usados antes de ampli high gain (Keeley Compressor Plus, Wampler Ego) *(inferido)*; detector com janela de 20 ms e seco em ganho unitário | Sensitivity, Blend, Output |
| Clean Boost | `stomp.clean-boost` | MXR Micro Amp M133 | Gain |
| Green Screamer | `stomp.green-screamer` | Ibanez TS808: estágio de ganho com realimentação de 720 Hz e rede ativa de Tone, pelos valores de Yeh, Abel e Smith (DAFx-07) | Drive, Tone, Level |
| Yellow Drive | `stomp.yellow-drive` | Boss SD-1 original, placa ET5212-510A | Drive, Tone, Level |
| Black Rodent | `stomp.black-rodent` | Pro Co RAT2 com LM308 | Distortion, Filter, Volume |
| Round Fuzz | `stomp.round-fuzz` | Dallas-Arbiter Fuzz Face de germânio, com dois AC128 | Fuzz, Level, Bias |
| Orange Turbo | `stomp.orange-turbo` | Boss DS-2 Turbo Distortion, placa ET 7510952000 | Dist, Tone, Level, Turbo I/II |
| Green Siberian | `stomp.green-siberian` | Sovtek Big Muff Pi V7C “Green Russian” Tall Font, com clipagem de diodos em dois estágios e Tone passivo | Sustain, Tone, Volume |
| Bakersfield Fuzz | `stomp.bakersfield-fuzz` | Mosrite Fuzz-Rite. Depth mistura as saídas em oposição de fase dos dois estágios de emissor comum | Depth, Volume |
| Ensemble Chorus | `stomp.ensemble-chorus` | Boss CE-1 Chorus Ensemble (rig do John Frusciante); voz 1 do módulo do Blue Chorus, com o atraso curto do BBD de 512 estágios e LFO triangular | Rate, Depth, Mix |
| Chapel Reverb | `stomp.chapel-reverb` | Electro-Harmonix Holy Grail, modo hall (By the Way, Stadium Arcadium); FDN de oito linhas com RT60 de 0,4 a 4 s | Decay, Damping, Mix |
| Chrome Wah | `stomp.chrome-wah` | Ibanez WH-10 (rig do John Frusciante): seco e passa-banda misturados pelo Depth (+7 a +16 dB no pico), faixas de guitarra e baixo | Pedal, Depth, Range |
| Orange Swirl | `stomp.orange-swirl` | MXR Phase 90 (rig de Californication): 4 estágios all-pass e LFO de carga RC, pela referência medida; Feedback em 0 é o "script", em 0,37 o block logo | Speed, Feedback |
| Silver Siren | `stomp.silver-siren` | Electro-Harmonix Electric Mistress (rig de Stadium Arcadium): atraso de 0,55 a 5,7 ms, LFO triangular e saturação da linha, pela referência medida | Rate, Range, Color |
| Seven Band EQ | `stomp.seven-band` | Boss GE-7 (mesmas 7 bandas, ±15 dB e Level) *(inferido)* | 100, 200, 400, 800, 1.6k, 3.2k, 6.4k, Level |
| Blue Chorus | `stomp.blue-chorus` | Boss CE-2 (chorus dos anos 80) *(inferido)*: atraso de 3,7 a 6,2 ms por clock de BBD, LFO triangular e os filtros do circuito na cópia | Rate, Depth, Mix |
| Analog Echo | `stomp.analog-echo` | Boss DM-2 / MXR Carbon Copy *(inferido)*: filtros de BBD em 3 kHz na realimentação e Time que desliza | Time, Feedback, Mix |
| Spring Room | `stomp.spring-room` | Tanque de duas molas de amplificador *(inferido)*, pelo modelo paramétrico de Välimäki, Parker e Abel | Decay, Damping, Mix |

## Amps

Todos os amps têm o mesmo painel; só os Brit têm Presence. Channel, Bright e
Lead Master não existem na arte e aparecem só no painel de controles. Os canais
estão em [Canais dos amps](canais-amps.md).

| Nome no IbiFX | Id | Provável referência | Knobs |
|---|---|---|---|
| American Clean | `amp.american-clean` | Fender Twin Reverb AB763, canais Normal e Vibrato | Channel, Volume, Bass, Middle, Treble, Bright, Sag, Power Master, Output |
| Tweed '59 | `amp.tweed-59` | Fender '59 Bassman | Channel, Gain, Bass, Middle, Treble, Sag, Master |
| Brit 45 | `amp.brit-plexi` | Marshall JTM45. O id é o de quando ele era um Plexi | Channel, Gain, Bass, Middle, Treble, Presence, Sag, Master |
| Brit 200 | `amp.brit-200` | Marshall Major 200 W (rig do John Frusciante): Plexi com muito headroom | Channel, Gain, Bass, Middle, Treble, Presence, Sag, Master |
| Brit Silver | `amp.brit-silver` | Marshall Silver Jubilee 2555 (rig do John Frusciante): clipagem assimétrica por LED/diodo entre os estágios do preamp; [três canais](canais-jubilee.md) | Channel, Gain, Lead Master, Bass, Middle, Treble, Presence, Sag, Power Master, Output |
| Brit 800 | `amp.brit-800` | Marshall JCM800 2203 *(inferido)* | Gain, Bass, Middle, Treble, Presence, Sag, Master |
| Modern Hi-Gain | `amp.modern-hi-gain` | Mesa Dual Rectifier de três canais | Channel, Gain, Bass, Middle, Treble, Sag, Master |

### Arte pendente dos canais

Os canais já funcionam pelo painel de controles. Falta a chave no desenho:

| Amp | Peças novas |
|---|---|
| Modern Hi-Gain | chave de 3 posições: Clean, Vintage, Modern |
| Chime 30 | chave de 3 posições: Top Boost, Normal, Brilliant |
| Tweed '59, Brit 45, Brit 200 | chave de 3 posições: Both, Bright, Normal |
| Brit Silver | chave de 3 posições (Lead, Rhythm, Rhythm Clip) e knob Lead Master |
| American Clean | chaves de 2 posições: Channel (Normal, Vibrato) e Bright |

- A frente dos sete amps precisa ser refeita: os nomes dos knobs fazem parte da
  imagem, e o Brit Silver, por exemplo, não tem espaço livre na fileira.
- Peças que talvez sirvam: `toggle-off/on` da série 02, `toggle-0/1` e
  `select-3-*` da série 05.
- Fazer só depois que os canais forem aprovados na escuta.

## Rack

Efeitos de estúdio sem modelo específico; podem ser unidades de rack genéricas.

| Nome no IbiFX | Id | Provável referência | Knobs |
|---|---|---|---|
| Slapback | `rack.slapback` | Eco curto rockabilly (tape slap, tipo Echoplex) *(inferido)* | Time, Feedback, Mix |
| Digital Delay | `rack.digital-delay` | Delay digital limpo (tipo TC 2290) *(inferido)* | Time, Feedback, Mix |
| Long Echo | `rack.long-echo` | Eco longo para solo *(inferido)* | Time, Feedback, Mix |
| Room Reverb | `rack.room` | Reverb de sala pequena *(inferido)* | Decay, Damping, Mix |
| Hall Reverb | `rack.hall` | Reverb de salão (tipo Lexicon) *(inferido)* | Decay, Damping, Mix |
| Output Limiter | `rack.output-limiter` | Limiter de saída genérico *(inferido)* | Threshold |

## EQ

Na signal chain usam o formato de rack.

| Nome no IbiFX | Id | Provável referência | Knobs |
|---|---|---|---|
| High Pass | `eq.high-pass` | Filtro corta-grave genérico *(inferido)* | Frequency |
| 3-Band Tone Stack | `eq.tone-stack` | Tone stack passivo do Fender '59 Bassman | Bass, Mid, Treble, Level |

## Cabinets

Cabinets não ficam no catálogo: cada pasta em `irs/` vira um cabinet com o nome da pasta. Como dependem das IRs importadas, vale ter assets genéricos além dos que vêm com o app.

| Nome no IbiFX | Id | Provável referência | Knobs |
|---|---|---|---|
| Celestion Vintage30 – Cenzo Townshend Mix | (gerado da pasta em irs/) | Caixa 4x12 com Celestion V30 (estilo Marshall 1960 / Mesa) | Mix |
| Cabinet genérico 4x12 | (asset para qualquer IR importada) | Caixa 4x12 genérica *(sugestão)* | Mix |
| Cabinet genérico 1x12/2x12 | (asset para qualquer IR importada) | Caixa combo/1x12 ou 2x12 genérica *(sugestão)* | Mix |

## Formatos e tamanhos

A signal chain desenha cinco formatos: pedal, amp head, cabinet, rack (também
usado pelo EQ) e módulo avulso. Cada asset aparece grande no editor do
equipamento e pequeno na signal chain, que encolhe até 35% do tamanho
(card de 84 × 86 px em escala 1). O asset precisa continuar reconhecível
nesse tamanho reduzido.
