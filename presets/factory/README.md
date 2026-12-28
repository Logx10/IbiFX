# Presets de fábrica

O preset **Quatro Cenas** abre em Clean. Use as teclas **1 a 4** para
alternar entre Clean, Crunch, High Gain e Solo. O [guia de cenas](../../docs/scenes.md)
explica como editar as variações e acionar a troca por MIDI.

Os outros oito arquivos `.ibifxpreset` daqui também aparecem na lista de
presets do desktop e da web. São **interpretações para uma Stratocaster de
três single coils** e para tocar em fones. Partem do equipamento documentado
de cada gravação, mas não reproduzem a gravação nem todas as camadas de
guitarra da faixa.

Todos terminam como numa mixagem: o **Studio EQ** (EQ de canal de mesa,
portado do EQ 7-Band do SoundCraft) corta o subgrave, tira a lama do médio
grave, abre a presença e fecha o chiado. O **Studio Compressor** segura a
dinâmica (nos sons limpos com mais ação, nos distorcidos em paralelo, com
Mix baixo, porque o amp já comprime). O **Maximizer** fecha com teto de
-1 dB; nos sons distorcidos ele empurra 1,5 a 2 dB a mais para encorpar.
Os três vêm do SoundCraft (licença MIT em `third_party/`).

O gerador iguala os oito em -18 LUFS (loudness BS.1770, o volume que o
ouvido sente), ajustando o Output do amp (no Sandman, o Level do Studio EQ).
Trocar de preset não pula de volume, mesmo entre um limpo e um distorcido.

| Preset | Referência e decisão de timbre |
|---|---|
| **Texas Pride Blues** | *Pride and Joy*, do *Texas Flood* (1983): Tube Screamer de drive baixo e volume alto, usado como reforço de médio, num blackface limpo e alto (o papel do Vibroverb) e mola curta. O engenheiro Richard Mullen contou que o Tube Screamer era o único pedal da gravação. [Os amps de Stevie Ray Vaughan](https://guitarworld.com/features/stevie-ray-vaughans-sound-amps), [entrevista com Richard Mullen](https://www.guitarworld.com/features/stevie-ray-vaughan-producer-richard-mullen). |
| **Numb Sky Lead** | Segundo solo de *Comfortably Numb* (*The Wall*, 1979): fuzz russo de sustain longo no lugar do Big Muff, Plexi de 200 W limpo e folgado no papel do Hiwatt, eco de ~480 ms com quatro ou cinco repetições, chorus largo e discreto no lugar da caixa rotativa, e salão. O tempo do eco vem de uma única matéria, sem confirmação de estúdio. [Os segredos do timbre](https://www.guitarworld.com/features/the-secrets-behind-david-gilmours-tone-on-pink-floyds-comfortably-numb), [The Wall 1979-81](https://www.gilmourish.com/?page_id=20). |
| **Streets Dotted Eighth** | *Where the Streets Have No Name* (*The Joshua Tree*, 1987): limpo brilhante no limite da quebra e eco em colcheia pontuada de ~360 ms (a música tem ~125 bpm), com um segundo eco de semínima abrindo para os lados. O amp da gravação é um combo britânico de 30 W com Top Boost; aqui é o Chime 30, com Treble alto, Bass contido e o High Cut deixando passar o brilho. [Patch da faixa](https://articles.boss.info/patch-work-where-the-streets-have-no-name-by-u2/), [delays do The Edge](https://amnesta.net/edge_delay). |
| **Brown Phase Rock** | Primeiro disco do Van Halen (1978): Plexi Super Lead no talo com voltagem baixa (aqui, mais sag), phaser lento na frente e um eco curto de fita. [Rig do disco de estreia](https://legendarytones.com/early-edward-van-halen-studio-setup/), [phaser e flanger nas palavras dele](https://www.guitarworld.com/gear/eddie-van-halen-how-he-created-his-signature-sound-using-mxrs-phase-90-and-flanger-pedals). |
| **Puppets Thrash Rhythm** | Base de *Master of Puppets* (1986): pré americano de alto ganho em caixa 4x12, com gate. O médio fica: o disco é menos cavado do que parece, e a pós-produção só tira a lama em ~420 Hz e o chiado acima de 7,5 kHz. [Como chegar no timbre](https://mixdownmag.com.au/features/how-to-get-the-metallica-master-of-puppets-tone/). |
| **Teen Spirit Grunge** | *Smells Like Teen Spirit* (*Nevermind*, 1991): distorção de pedal sobre um amp limpo e grande, em 4x12. O Blue Chorus do pré-refrão vem desligado: ligue só nessa parte. [Os segredos do timbre de Cobain](https://guitarworld.com/features/the-secrets-behind-kurt-cobains-guitar-tone-on-nirvanas-smells-like-teen-spirit), [o equipamento do *Nevermind*](https://ask.audio/articles/nirvana-s-gear-in-the-nevermind-era). |
| **Sandman Dual Amp** | Disco preto do Metallica (1991): dois amps em paralelo, o pré americano de alto ganho no caminho A e o 800 britânico modificado no B, para devolver o médio que faltava, como Bob Rock contou. Cada caminho fica um pouco para um lado. Usa o roteamento "dois amps" da cadeia. [Bob Rock sobre a gravação](https://reverb.com/news/producer-bob-rock-looks-back-on-recording-metallicas-black-album). |
| **Gravity Smooth Clean** | Era *Continuum* de John Mayer (2006): amps limpos e o drive vindo de pedal, aqui um compressor leve e um Tube Screamer de pouco ganho num limpo americano com folga, mola e salão. O rig exato de *Gravity* não é documentado; o preset segue o rig de palco da época. [Mayer, era por era](https://www.guitarworld.com/features/john-mayers-guitar-gear-era-by-era). |

Os cabinets `irs/Factory/` são IRs **sintéticas originais**, apenas um ponto
de partida. Troque pelo seu cabinet preferido depois de carregar o preset.
O Puppets e o Sandman já vêm com Noise Gate. Nos outros ele ficou de fora
para não esconder palhetadas leves; se o
ruído dos single coils incomodar, adicione o pedal e regule o threshold a
partir de `0.005`.

O Quatro Cenas é feito à mão, no formato 4, e é convertido ao abrir. Os
outros estão no formato 5 e saem de `tools/generate_factory_presets.cpp`.

Para recriar os arquivos após alterar receitas ou parâmetros:

```sh
python3 tools/generate_factory_irs.py
cmake --build build-rt --target ibifx_factory_presets
./build-rt/ibifx_factory_presets
```
