# irs/

Pasta onde a `GearLibrary` procura **cabinets** (gabinete + microfone),
cada um gravado como uma impulse response `.wav`.

Uma pasta = um gabinete; cada `.wav` dentro dela = um microfone (ou
posição de microfone) gravado naquele gabinete:

```text
irs/
  4x12 Brit/
    SM57 On-Axis.wav
    SM57 Off-Axis.wav
    Ribbon Room.wav
  1x12 Open Back/
    Condenser.wav
```

Isso vira, no catálogo, os cabinets `cab.4x12-brit.sm57-on-axis`,
`cab.4x12-brit.ribbon-room`, `cab.1x12-open-back.condenser`...

O `Cabinet` converte automaticamente o sample rate da IR para o do motor
(48 kHz no `--live`/desktop) e normaliza seu nível ao carregar. Usar uma IR
na taxa do motor evita essa conversão inicial. A convolução combina uma
cabeça direta com cauda particionada por FFT; IRs mais longas ainda usam
mais memória e processamento. IRs de até ~200 ms são um ponto de partida.

Os `.wav` desta pasta **não são versionados**, só este README, porque
cada pacote de IR tem a sua própria licença.

A exceção são as IRs sintéticas e originais em `irs/Factory/`: elas vêm com
o IbiFX para que os presets de fábrica funcionem sem download. São
calculadas por `tools/generate_factory_irs.py`, não capturas de um gabinete
ou microfone real. Veja [Caixas de fábrica](../docs/caixas-de-fabrica.md). Você pode substituir o cabinet do preset
por uma IR sua para chegar mais perto do timbre desejado.

## Dois microfones

Um cabinet pode somar uma segunda IR, o mic B: no desktop, pelo combo
**Mic B**, que lista as outras IRs desta pasta; na web, por **Carregar mic
B**. Duas posições do mesmo gabinete, como `SM57 On-Axis.wav` e
`Ribbon Room.wav` acima, formam um par. A soma pode cancelar frequências;
veja [Gabinete com dois microfones](../docs/dual-mic-cabinet.md) para a
medida de fase e o alinhamento.

## Exemplo: overdriven.fr

O [overdriven.fr](https://overdriven.fr/overdriven/index.php/irdownloads/) tem gravações gratuitas
de caixas 1×12, 2×12 e 4×12. Pelos [termos do site](https://overdriven.fr/overdriven/index.php/about/),
lidos em 29/12/2026, você pode usá-las em música e vídeo, inclusive comercial. Não pode
hospedá-las em outro lugar, nem distribuí-las com um programa ou dentro de presets, sem acordo
escrito com o autor. Baixe direto de lá e não envie os arquivos para o repositório.

Dicas do autor que valem para qualquer IR: se ficar áspero em volume alto, corte abaixo de 50 a
120 Hz e acima de 7,5 kHz.

## Exemplo: Celestion Cenzo Townshend Mix

A Celestion disponibiliza esse mix para [download no site oficial](https://www.celestionplus.com/free-download/).
Cada usuário deve obtê-lo por lá: a licença da Celestion não permite
redistribuir os arquivos WAV sem autorização por escrito.

O pacote vem separado por sample rate e duração. Para o motor do IbiFX,
escolha a versão **48.0 kHz / 200 ms** e coloque uma cópia diretamente na
pasta do gabinete, assim:

```text
irs/
  Celestion Vintage30 - Cenzo Townshend Mix/
    Cenzo Celestion V30 Mix.wav
```

O catálogo procura arquivos `.wav` diretamente dentro de cada pasta de
gabinete; as subpastas `48.0 kHz/200 ms/` do download original não são
percorridas. A cópia local continua ignorada pelo Git e não entra nas builds
publicadas no GitHub.
