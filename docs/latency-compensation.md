# Latência declarada e compensação

O botão **DSP** mostra a latência da cadeia, em amostras e milissegundos.
A cadeia compensa essa latência entre caminhos paralelos e no bypass. Só
entra na conta o atraso que cada módulo declara. Ecos, reverberação e o
tempo de voo da IR ficam como estão.

## O que cada módulo declara

- `AudioModule::latencySamples()` retorna zero por padrão. Zero significa
  que não há atraso fixo declarado.
- Cada módulo que usa o par de FIR do `Oversampler` declara 31 amostras em
  2×, 4× ou 8×. Em 1×, sem oversampling, declara zero. No modo padrão de
  4×, os dois FIR simétricos de 128 coeficientes têm atraso de 127
  subamostras. A decimação retém a fase 3, então o pico de um impulso cai
  em (127 − 3) / 4 = 31 amostras do motor, 0,646 ms a 48 kHz. Os modos 2×
  e 8× caem nas mesmas 31 amostras (veja [Oversampling](oversampling.md)).
- Um NAM convertido de taxa declara o atraso da conversão, como 55 amostras
  de 44,1 para 48 kHz (veja [Modelos NAM](nam.md#taxas-diferentes)). O
  atraso intrínseco de um modelo NAM não é declarado.

## Como a cadeia compensa

- **Caminhos paralelos.** Em cada trecho entre Split e Merge, cada via
  recebe um atraso fixo igual à diferença para a via mais longa. No Merge,
  todas chegam juntas. Um trecho sem Merge fecha no fim da cadeia, com a
  mesma regra.
- **Bypass.** Um módulo em bypass com latência declarada solta o sinal seco
  atrasado por essa latência. Na rampa suave do bypass, o seco e o
  processado saem no mesmo tempo, sem filtro pente nem queda de volume.
- **Latência constante.** Bypass, mute e solo não mudam a latência da
  cadeia. Uma via muda continua passando pelo seu atraso, para voltar em
  dia. `ModuleChain::latencySamples()` soma em série e usa a via mais longa
  de cada trecho, contando módulos em bypass e vias mudas.
- **Atraso acústico preservado.** Só a latência declarada é compensada. O
  tempo de voo na IR do gabinete, os ecos e a reverberação continuam onde
  estão, somados à latência da cadeia.

Os atrasos são `FixedDelay` (`src/FixedDelay.h`), um anel inteiro. A
cadeia recalcula o alinhamento no domínio de controle, em `add`, `remove`,
`move`, `clear`, `swapModules` e `prepare`. Só ali o anel é alocado. O
processamento não aloca.

## Quem informa a latência

- O plugin CLAP responde à extensão `CLAP_EXT_LATENCY` com
  `ModuleChain::latencySamples()`. O DAW pode então alinhar a faixa.
- A web mostra o valor em `stats` (`ibifx_latency_samples`), e o motor
  nativo também o devolve.
- Ficam fora da conta: entrada, saída, tamanho do bloco e tempo de CPU. A
  medição de ida e volta exige um ensaio físico.

## Limite conhecido

A troca de rig com crossfade (`RigTransition`) mistura dois rigs. Se as
latências forem diferentes, os dois sinais ficam desalinhados durante o
fade, o que pode soar como um pente curto até a troca terminar.

## Testes

`tests/test_latency_alignment.cpp` usa impulsos em módulos de teste com
atraso declarado:

- duas vias de 0 e 31 amostras chegam juntas no Merge;
- três vias de 31, 62 e 0, depois de um módulo de 5, chegam juntas em 67,
  em blocos de 64;
- uma via sem latência declarada, mas com 10 amostras de atraso real,
  chega 10 amostras depois das outras: o acústico não é apagado;
- um trecho sem Merge fecha no fim da cadeia;
- bypass e mute mantêm a latência;
- a rampa do bypass suave, num seno de 1 kHz, não tem queda em nenhum
  sentido;
- um bypass depois de um Merge estéreo mantém L e R alinhados;
- um Brit 800 em paralelo com uma via limpa: a via limpa chega em 62
  amostras, junto do amp.

`testDeclaredLatency` (em `test_oversampler`) confere o impulso do
`Oversampler`. `test_live_engine`, `test_amp_models`,
`engine-contract.test.mjs` e `web-wasm.test.mjs` conferem a latência
constante no bypass.
