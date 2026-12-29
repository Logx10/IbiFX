# IbiFX

> Modular real-time guitar effects and practice platform built with C++.

**Pedaleira e ferramentas de prática para guitarra, grátis e de código aberto.**
Amps, pedais e caixas em tempo real, no navegador ou no Windows. O programa
traz também afinador, metrônomo, faixa de fundo e gravador. Tudo em português.

[![Tocar no navegador](https://img.shields.io/badge/Tocar%20no%20navegador-abrir-C7B08A?style=for-the-badge)](https://logx10.github.io/IbiFX/)
[![Baixar para Windows](https://img.shields.io/badge/Baixar%20para%20Windows-v0.0.1-C7B08A?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/Logx10/IbiFX/releases/latest)

![O IbiFX no navegador](docs/images/web.png)

## O que dá pra fazer

- **Escolher entre mais de 60 equipamentos:** amps limpos, britânicos e de alto
  ganho, distorções, fuzz, modulação, ecos, reverbs e racks de estúdio.
- **Trocar a caixa e ouvir a diferença:** são [seis caixas próprias](docs/caixas-de-fabrica.md),
  cada uma com o seu som. No navegador, cada amp já vem com a que combina.
- **Montar o seu rig:** arraste amps, pedais, gabinetes (IR) e racks da
  Biblioteca para a Signal Chain e ajuste os knobs. Dá até pra dividir o
  sinal em caminhos paralelos.
- **Cenas:** guarde até quatro sons do mesmo rig e troque entre eles tocando.
- **Grupos A/B/C (Windows):** ligue e desligue vários pedais de uma vez, com um clique
  ou uma tecla (1, 2 e 3), como o "solo" de uma pedaleira.
- **Loop de DI (Windows):** grave a guitarra seca e timbre ouvindo ela em loop, sem
  precisar tocar enquanto mexe nos knobs. A barra de espaço toca e para.
- **Praticar (Windows):** metrônomo, faixa de fundo com repetição A/B, afinador e
  gravador (DI seca + som processado).
- **Suas IRs e capturas:** carregue um `.wav` de impulse response como caixa ou
  um `.nam` como amp.
- **Presets:** vem com presets de fábrica, e você salva os seus.

![A área de prática no Windows](docs/images/pratica.png)

## Como usar

> **Use fones de ouvido.** Com o microfone e as caixas embutidos do
> computador, o som realimenta e vira microfonia.

### No navegador

1. Ligue a guitarra numa interface de áudio e abra
   [logx10.github.io/IbiFX](https://logx10.github.io/IbiFX/).
2. Clique em **Iniciar áudio** e permita o uso da entrada de áudio.

É a versão mais atual dos sons, e não precisa instalar nada. Afinador, metrônomo,
faixa de fundo e gravação ainda não funcionam no navegador.

### No Windows

> A versão para baixar é a 0.0.1, de novembro de 2026. Ela ainda não tem os amps e pedais
> revisados nem as caixas novas, que já estão na versão do navegador.

![A pedaleira do IbiFX no Windows](docs/images/pedaleira.png)

1. Baixe o `.zip` na [página de releases](https://github.com/Logx10/IbiFX/releases/latest)
   e extraia a pasta inteira (não rode de dentro do `.zip`).
2. Ligue a guitarra numa interface de áudio e deixe ela como dispositivo
   padrão de entrada e saída do Windows.
3. Abra o `IbiFX.exe`. Não precisa instalar nada.

O executável ainda não tem assinatura digital, então o Windows pode mostrar
"O Windows protegeu o computador" na primeira vez: clique em
**Mais informações → Executar assim mesmo**.

Requisitos: Windows 10 ou 11, 64 bits. Bugs e sugestões:
[abra uma issue](https://github.com/Logx10/IbiFX/issues).

---

# Para desenvolvedores

O restante deste documento conta como o IbiFX é construído por dentro. Para
compilar, veja [Como compilar](#como-compilar); para gerar o pacote do Windows,
rode `tools/package_windows.sh`.

O IbiFX pretende se tornar uma plataforma modular de processamento de áudio em
tempo real, voltada inicialmente para guitarra, baixo e outros instrumentos
elétricos.

## Estado atual

O motor é um só, em C++20, e atende três interfaces:

- **Desktop** (`ibifx_desktop`): SDL3 e Dear ImGui, no Windows e no macOS;
- **Web** (`apps/web`): React, com o motor em WebAssembly dentro de um AudioWorklet;
- **IbiFX Studio**: a interface web numa janela nativa do macOS, com o áudio em C++.

Há também um programa de terminal (`ibifx`) e um plugin CLAP. Os principais blocos do código:

- `AudioModule`: contrato de todo efeito, com `prepare()`, `process()` e `reset()`;
- `Parameter` e `SmoothedValue`: faixa, id estável e mudança de valor sem clique;
- `ModuleChain` e `AudioGraph`: cadeia em série e roteamento em grafo;
- `GearLibrary`: as receitas dos amps, pedais, racks e caixas;
- `Preset`: gravação e leitura dos rigs, com conversão dos formatos antigos;
- `AudioDevice` e `LiveEngine`: áudio em tempo real, isolado do núcleo de DSP.

Os timbres são ajustados por medição contra uma referência, e um preset salvo mantém o som que
tinha quando o equipamento é melhorado. O que já mudou está em
[Progresso da implementação](docs/implementation-progress.md).

O catálogo também inclui **Ironheart 120**, inspirado no Laney IRT120H,
com pré de três modos, Pre-Boost, EQ com pull switches e master. Veja os
[controles, uso só do pré e loop de efeitos](docs/ironheart-120.md).
Os [volumes, buffers e master reduzido](docs/ironheart-saida-master.md)
têm documentação de circuito, testes e limites de fidelidade.
Para regular a redução de ruído sem cortar notas, veja o
[ajuste e comportamento do Noise Gate](docs/noise-gate.md).
Há também uma [revisão de todos os amps, medições e prioridades de evolução](docs/revisao-amplificadores.md).
O [plano de revisão dos pedais](docs/plano-revisao-pedais.md) começa pelo Green Screamer.
As [melhorias implementadas nos amps](docs/melhorias-amplificadores.md) incluem
ganho por estágio, controles Power Master/Output e calibração do Ironheart.

Os três primeiros são **funções de transferência** aplicadas amostra a amostra
— `f(x) = ganho * x`, `f(x) = corta em ±teto` e `f(x) = tanh(drive * x)`.
Trocar o efeito é trocar o formato dessa curva, e é essa ideia que sustenta a
pedaleira inteira que virá depois.

O `Delay` é de outra natureza: ele é o primeiro módulo com **memória**. Para
devolver o que aconteceu meio segundo atrás, precisa guardar meio segundo de
áudio, e esse trecho atravessa a fronteira dos blocos. Daí vêm o `prepare()`
— que recebe o sample rate e aloca o buffer circular longe da thread de áudio
— e o `reset()`, que descarta o eco pendente sem tocar nos parâmetros.

Como todos herdam de `AudioModule`, a cadeia é montada em tempo de execução e
processada sem que ninguém precise saber quem está dentro dela:

```cpp
ModuleChain chain;
chain.add(std::move(gain));       // a cadeia assume a posse
chain.add(std::move(clipper));

chain.setBypassed(1, true);       // desliga o clipper sem removê-lo
chain.move(0, 1);                 // inverte a ordem
chain.process(buffer);
```

A cadeia é **dona** dos módulos, guardados como `std::unique_ptr`. Como esse
tipo não pode ser copiado, é impossível dois lugares acharem que possuem o
mesmo módulo — e quando a cadeia morre, os módulos morrem junto.

Cada módulo expõe seus parâmetros pela mesma interface, o que permite ajustar
qualquer um deles sem conhecer o tipo concreto:

```cpp
if (Parameter* p = module.findParameter("gain"))
    p->setValue(4.0f);            // ou p->setNormalized(0.75f)
```

O `Parameter` carrega um **id estável** (é ele que vai gravado no preset do
usuário), uma **faixa** e a conversão para a forma **normalizada** de 0 a 1 —
a moeda comum de MIDI CC, knobs de tela e automação, que falam em posição
relativa e não em unidades de cada efeito.

Valor fora da faixa é ajustado para a borda, como o batente de um knob físico.
Isso resolve na origem um risco antes apenas documentado: o teto do `Clipper`
não pode mais ser negativo, porque a faixa começa em zero.

Mudar um parâmetro de uma vez cria um degrau na forma de onda, e uma
descontinuidade é um estalo de banda larga — o ouvido escuta um clique. Girando
um controle continuamente, os cliques viram o chiado conhecido como *zipper
noise*.

O `SmoothedValue` resolve isso trocando o salto por uma caminhada: o valor
pedido vira um **alvo**, e a cada amostra o valor atual se aproxima um pouco
dele. A rampa padrão é de 20 ms — longa o bastante para eliminar o clique,
curta o bastante para o controle continuar parecendo instantâneo.

Ganho, teto do `Clipper`, drive do `SoftClipper` e o feedback e o mix do
`Delay` são suavizados. O **tempo** do `Delay` não é: movê-lo gradualmente
alteraria a taxa de leitura das amostras antigas, o que é literalmente uma
mudança de altura do som. O efeito é real e desejado em delays analógicos, mas
fazê-lo direito exige interpolação entre amostras vizinhas — assunto próprio.

Sem `prepare()`, a suavização fica inativa e os valores saltam. É o
comportamento correto para processamento offline, e foi o que permitiu ligar a
suavização sem alterar nenhum dos testes já existentes.

## Processando um arquivo

### Rotovibe

O catálogo inclui `stomp.rotovibe`, um efeito de vibe com quatro filtros de fase.
No desktop, adicione o pedal pela categoria **Modulation**. A prancha vertical
controla a velocidade (0,3 a 8 Hz), **Intensity** controla a varredura e a
chave **Mode** alterna entre **Chorus** (sinal direto + filtrado) e **Vibrato**
(somente filtrado). Os três controles são parâmetros do módulo e ficam salvos
no preset; `position` pode receber um MIDI CC pelo mapeamento de parâmetros.

No terminal, o pedal pode ser incluído em um rig com `--stomp rotovibe`.
O algoritmo é uma interpretação digital do efeito, sem modelagem exata do
circuito do pedal físico.

### Neural Amp Modeler (NAM)

O IbiFX pode carregar capturas `.nam` mono pelo
[NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore),
fixado no commit `d3189ed`. No desktop, abra **Amp → Neural → NAM Model**,
adicione o ampli à cadeia e clique em **Escolher modelo .nam...**. Também é
possível arrastar o arquivo para a janela com o NAM selecionado. Os controles
**Input** e **Output** ajustam o nível em dB ao redor da captura. Se o arquivo
não incluir gabinete, adicione um cabinet/IR depois do NAM.

Arquivos `.nam` colocados diretamente em `models/` também aparecem pelo nome
em **Amp → Neural**. Um pacote de IR pode ser colocado em
`irs/<nome do cabinet>/`; cada WAV vira uma opção de microfone. Assim, um amp
head NAM e uma IR podem ser salvos juntos em um preset, na ordem
**NAM → Cabinet**. Os downloads pessoais ficam fora do Git.

No terminal, `--nam` seleciona o mesmo ampli para uso ao vivo ou offline:

```sh
./build/ibifx entrada-48k.wav saida.wav --nam /caminho/para/captura.nam
```

O preset guarda o caminho do `.nam`, mas não incorpora o arquivo. Se ele for
movido ou removido, será preciso escolhê-lo novamente. O arquivo é conferido
antes de chegar ao core: um `.nam` malformado é recusado com o motivo, e o
modelo anterior continua tocando. Um modelo treinado numa taxa diferente da
do áudio roda na taxa dele, com conversão na entrada e na saída e atraso
declarado. `--nam-info` confere um arquivo e mede o custo dele:

```sh
./build/ibifx --nam-info /caminho/para/captura.nam 44100 128
```

Veja [Modelos NAM](docs/nam.md). O motor é preparado fora da thread de
áudio. A primeira configuração
do CMake baixa o core e o Eigen; o código do core usa a licença MIT
([texto incluído](third_party/NEURAL_AMP_MODELER_CORE_LICENSE)). Os avisos de
licença do Eigen e do JSON também estão em `third_party/`.

### Plugin CLAP para gravação no SoundCraft

O alvo `ibifx_guitar_clap` compila o núcleo acima como plugin CLAP. Ele expõe
três rigs locais: **Major + 421**, **Jubilee + 421** e **Dual L/R + 421**.
Cada opção lê o preset correspondente em `presets/` ou a receita versionada em
`examples/guitar/`, carrega o NAM e a IR fora da thread de áudio e recebe uma
DI mono para produzir saída estéreo. A sessão
do host precisa estar em 48 kHz.

```sh
cmake -S . -B build-nam -DIBIFX_BUILD_DESKTOP=OFF
cmake --build build-nam --target ibifx_guitar_clap
```

O arquivo `build-nam/ibifx_guitar_clap.clap` pode ser descoberto pelo
SoundCraft com `CLAP_PATH=/caminho/para/IbiFX/build-nam`. O plugin procura os
presets na pasta `presets/` acima do build e depois em `examples/guitar/`;
`IBIFX_PRESET_DIR` permite apontar para outra pasta. Os modelos e a IR são
arquivos locais e não entram no binário. Baixe os dois NAMs no
[TONE3000](https://www.tone3000.com/tones/john-frusciante-amps-38981) e a IR no
[pacote JCM800 da Tone Factor](https://www.tonefactor.co/product-page/83-marsh-800-g12-65-4x12a-xr-ir-pack).
O SDK [CLAP](https://github.com/free-audio/clap) é usado na revisão
`a47f6bad` sob licença MIT ([texto incluído](third_party/CLAP_SDK_LICENSE)).
Para controlar o nível e a polaridade de cada amp separadamente no SoundCraft,
use Major e Jubilee em duas pistas mono que recebem a mesma DI. O preset Dual
entrega os dois caminhos em L/R na mesma pista estéreo; o controle Ø dessa
pista inverte os dois lados juntos.

### Cenas no desktop

Abra **Biblioteca → Presets → Quatro Cenas** e use as teclas **1 a 4**
para alternar entre Clean, Crunch, High Gain e Solo. Em **Biblioteca → Cenas**,
escolha **Gravar em**, capture o som atual e salve o preset. As cenas
compartilham os equipamentos e seus arquivos de NAM e IR.
O [guia de cenas](docs/scenes.md) detalha as rampas e o controle por MIDI.

### Mixer de amps e cabinets

No desktop, insira **Split** na cadeia e coloque um amp e um cabinet em cada
caminho. O painel **Mixer L/R**, abaixo da cadeia, ajusta **Nível**,
**Pan L/R**, **Ø 180°** (inversão de polaridade), **Mudo** e **Solo** para cada
caminho. O solo vale dentro do trecho entre Split e Merge. Mudo tem prioridade.
Pan central mantém o som nos dois lados; L ou R envia o caminho só para o
respectivo canal. Os controles também ficam no painel de cada marcador.
Para combinar dois microfones do mesmo amp, coloque o amp antes do Split e
uma IR de cabinet em cada caminho.

Compare o mix em mono ao ajustar Ø: a inversão troca o sinal de um caminho e
pode reduzir cancelamentos entre capturas/IRs, mas não corrige diferenças de
tempo entre microfones. Módulos depois do Merge processam L e R separadamente.
Um novo Split depois de um Merge usa a média dos dois canais como entrada.
Na saída mono do dispositivo, os caminhos são somados sem panorama. Ao
processar um WAV mono com Split, o arquivo de saída tem dois canais.

O executável aceita arquivos `.wav`. Para gerar um sinal de teste e ouvi-lo
passando pela cadeia:

```sh
./build/ibifx --generate entrada.wav
./build/ibifx entrada.wav saida.wav
```

A cadeia padrão é `Gain -> SoftClipper -> Delay`: um pedal de drive seguido de
eco, com a distorção antes do delay para que os ecos repitam o som já
distorcido. Invertida, o delay produziria ecos limpos que depois seriam
distorcidos juntos, e o resultado vira uma pasta.

### Ajustando o som

Os parâmetros da cadeia são opções de linha de comando:

```sh
./build/ibifx audio/guitar.wav audio/limpo.wav  --gain 1 --no-drive --no-delay
./build/ibifx audio/guitar.wav audio/crunch.wav --gain 2 --drive 1.5 --mix 0.15
./build/ibifx audio/guitar.wav audio/fuzz.wav   --gain 8 --drive 40 --feedback 0.6
```

| opção | o que faz | faixa | padrão |
|---|---|---|---|
| `--highpass N` | corta grave antes do drive | 20 a 2000 Hz | 100 |
| `--gain N` | volume antes da distorção | -8 a 8 | 6.0 |
| `--drive N` | quantidade de distorção | 0 a 100 | 4.0 |
| `--time N` | atraso do eco em segundos | 0 a 2 | 0.28 |
| `--feedback N` | quantas repetições | 0 a 0.95 | 0.45 |
| `--mix N` | quanto do eco na saída | 0 a 1 | 0.35 |
| `--no-drive` | tira a distorção da cadeia | | |
| `--no-delay` | tira o eco da cadeia | | |

Valores fora da faixa **param na borda**, como o batente de um knob. O programa
imprime o valor que cada módulo realmente guardou, então pedir `--feedback 5`
e ver `0.95` na tela é o comportamento esperado, não um erro silencioso.

Opção desconhecida, valor faltando ou número inválido interrompem com mensagem
clara em vez de seguir com um parâmetro errado.

**`--gain` e `--drive` fazem a mesma coisa.** Os dois multiplicam o sinal
antes da mesma curva, então só o produto deles importa: `--gain 2 --drive 4`
soa idêntico a `--gain 4 --drive 2`. Eles só viram controles independentes
quando houver algo sensível a frequência entre os dois.

### Tape Finish

No desktop, adicione **Tape Finish** pela categoria **Rack**, depois do
gabinete e antes do limiter. **Drive** arredonda os picos com saturação
suave, **Color** escurece os agudos e acrescenta um leve realce nos graves,
e **Output** ajusta o volume final. O padrão é Drive 0,35, Color 0,30 e
Output 1,00. Comece pelo padrão para um acabamento discreto.

```sh
./build/ibifx audio/guitar.wav audio/fita.wav --amp modern-hi-gain --cab factory.brit-4x12 --rack tape-finish
```

O efeito usa uma aproximação do acabamento de fita em gravação. A saturação
é sobreamostrada, em 4× por padrão, e a cor é aplicada depois dela. Os fenômenos analógicos
que inspiram o efeito são descritos no [estudo de modelagem de fita](https://dafx.de/paper-archive/2019/DAFx2019_paper_3.pdf).

### Por que o filtro vem antes da distorção

Saturação é não-linear, e não-linearidade **mistura** as frequências que
entram — duas notas juntas geram soma e diferença entre elas, além dos
harmônicos de cada uma. Chama-se intermodulação.

Grave forte é o pior caso: tem muita energia e ocupa a curva inteira do
saturador, empastando tudo que vem junto. Cortá-lo **antes** resolve; depois
não conserta nada, porque a mistura já aconteceu. É a mesma ordem que todo
amplificador de guitarra usa.

O efeito é mensurável. Com o mesmo crunch e só mudando o corte:

```text
   corte     RMS   crest   ataque preservado
    80 Hz   0.151     6.6x    39.9%
   250 Hz   0.133     7.4x    45.1%
   600 Hz   0.108     9.2x    55.5%
```

Quanto mais grave sai antes da distorção, mais o ataque sobrevive — e ataque
preservado é o que o ouvido lê como som "apertado".

O sinal gerado são quatro notas que decaem, com fundamental e dois harmônicos.
Não é uma guitarra, mas tem dinâmica suficiente para a saturação responder ao
volume — que é o comportamento descrito no `SoftClipper`.

A leitura aceita PCM de 16, 24 e 32 bits e float de 32 bits, mono ou estéreo.
A escrita produz PCM de 16 bits, o formato mais universal. Formatos fora dessa
lista geram erro explícito dizendo o que foi encontrado.

Processar um arquivo é **offline**; para tocar, veja [Tocando ao vivo](#tocando-ao-vivo).
Cada canal passa pela mesma cadeia, com `reset()` entre
eles para que o eco de um não vaze para o outro, e em blocos de 512 amostras
para simular o que um dispositivo real entregaria.

### Cadeia ou grafo

O `ModuleChain` é uma fila: cada módulo recebe a saída do anterior. Cobre a
maior parte de uma pedaleira e é o caminho mais simples.

O `AudioGraph` existe para o que a fila não expressa — roteamento paralelo:

```text
                 ┌── Delay ────┐
                 │             │
Amp → Cabinet ───┤             ├── saída
                 │             │
                 └── Reverb ───┘
```

Aqui o sinal se divide e volta a se somar. Numa fila o reverb receberia a
saída do delay em vez do sinal limpo. É o roteamento de qualquer efeito em
paralelo, de loop de efeitos e de mistura entre seco e processado.

Num grafo a ordem de processamento deixa de ser óbvia: um nó só pode ser
processado depois de todos que o alimentam. O `AudioGraph` resolve isso com
**ordenação topológica** (algoritmo de Kahn) e recalcula a ordem apenas quando
a estrutura muda, nunca a cada bloco.

Ciclos são recusados no `connect()`, antes de a conexão existir. Um ciclo não
tem ordem válida — para processar A é preciso B, e para processar B é preciso
A — e em áudio é realimentação sem atraso, que estoura instantaneamente. Isso
não proíbe realimentação: o `Delay` realimenta o tempo todo, mas dentro de si
e com atraso de várias amostras.

## A pedaleira no terminal

```sh
./build/ibifx --ui        # com a placa de som
./build/ibifx --ui-demo   # sem hardware, só para ver a interface
```

```text
  ╭──────────────────────────────────────────────────────────────╮
  │  IbiFX   pedaleira   ● tocando                               │
  ╰──────────────────────────────────────────────────────────────╯

   Fones de Ouvido Externos   48000 Hz   1284 blocos

   entrada  ████████████░░░░░░░░░░░░░░░░░░░░  -21.4 dB
   saida    ██████████████████████████░░░░░░   -6.1 dB

   ▪ HighPass
     frequency ─●······················     280 Hz

   ▪ Gain
     gain      ────────────────────●···       6.00

   ▪ SoftClipper
     drive     ─●······················       4.00

   ▪ Delay
   ▸ time      ─────●··················     440 ms
     feedback  ───────────●············       0.45
     mix       ────────●···············       0.35

   ↑↓ escolher    ←→ ajustar    b bypass    r reset    espaco liga/desliga    q sair
```

| tecla | o que faz |
|---|---|
| `↑` `↓` ou `k` `j` | escolher o parâmetro |
| `←` `→` ou `h` `l` | ajustar em passos de 1% da faixa |
| `b` | bypass do módulo selecionado |
| `r` | descartar o estado do módulo (silencia o eco) |
| `espaço` | liga e desliga o áudio |
| `q` | sair |

Os medidores mostram **decibéis**, não amplitude, porque o ouvido percebe
volume de forma logarítmica: metade da amplitude não soa "metade do volume",
soa 6 dB mais baixo. Uma barra linear ficaria quase sempre colada no canto
esquerdo. As cores marcam as regiões que importam ao operar — verde saudável,
amarelo perto do teto, vermelho onde vai cortar.

A interface é uma **camada** sobre o engine, como pede o princípio 2 do
ARCHITECTURE: ela lê estado para desenhar e envia comandos para alterar, sem
calcular nada de áudio. Apagá-la não afetaria uma linha de DSP.

As duas threads se falam pelos caminhos já construídos, e por nenhum outro:
os ajustes descem pela fila de comandos, e os medidores sobem por valores
atômicos. Nada na interface trava a thread de áudio nem espera por ela.

## Tocando ao vivo

```sh
./build/ibifx --live 20      # toca por 20 segundos
./build/ibifx --devices      # testa a camada de audio sem hardware
```

O modo ao vivo abre o dispositivo em duplex — entrada da interface, efeitos,
saída — e alterna o bypass do drive a cada 2 segundos, para demonstrar que a
cadeia muda com o áudio rodando.

> **Microfonia.** Se a entrada for o microfone embutido e a saída o
> alto-falante embutido, o som volta para a entrada e realimenta. Com ganho e
> distorção no caminho isso vira um apito alto em segundos. **Use fones.**

O `--devices` abre o dispositivo pelo backend nulo do miniaudio, que gera os
blocos pelo relógio sem hardware nenhum. Serve para confirmar que a camada de
plataforma funciona em máquina sem placa de som, sem permissão de microfone ou
em servidor — e é o mesmo backend que a suíte de testes usa.

### Duas threads, sem bloqueio

Quem gira um knob e quem processa o áudio são threads diferentes, e isso muda
as regras. A thread de áudio tem prazo: a 48 kHz com blocos de 128 amostras,
são **2,67 ms** para entregar o bloco. Quem chega atrasado produz estalo.

Por isso ela nunca pode **esperar**. Um mutex resolveria a corrida, mas
travar pode bloquear — e o escalonador do sistema pode suspender a thread de
controle justamente enquanto ela segura o cadeado, fazendo a de áudio esperar
uma fatia inteira de escalonamento. É a inversão de prioridade clássica.

A solução tem duas partes:

- **`Parameter` guarda um `std::atomic<float>`.** Mudar um valor de outra
  thread passa a ser seguro, e como o tipo é lock-free a leitura na thread de
  áudio continua sendo uma instrução comum.
- **`CommandQueue`**, uma fila circular sem bloqueio, para o que não cabe num
  número: bypass, reset. O controle deposita com `pushCommand()`; o
  `process()` retira e aplica tudo no início do bloco, antes de tocar em
  qualquer amostra. Fila cheia recusa em vez de esperar.

```cpp
Command command;
command.type = Command::Type::SetBypass;
command.moduleIndex = 1;
command.value = 1.0f;

chain.pushCommand(command);   // thread de controle, nunca bloqueia
```

O `ModuleChain` é deliberadamente **não-copiável e não-movível**: mover a
cadeia mudaria o endereço dos índices atômicos que a thread de áudio pode
estar lendo naquele instante.

Mudanças estruturais — `add`, `remove`, `move` — continuam restritas ao
domínio de controle e não podem ser feitas com o áudio rodando: elas realocam
o vetor de módulos. Trocar a montagem durante o som exigirá construir a cadeia
nova fora e trocá-la por ponteiro atômico.

O `AudioGraph` ainda não tem fila de comandos.

### Sobre performance e threads

Medido com a cadeia `Gain -> SoftClipper -> Delay`, blocos de 128 amostras a
48 kHz, compilado com `-O2`:

```text
orcamento por bloco : 2666.67 us
custo da cadeia     :    3.026 us
uso da CPU          :     0.11 %
```

Caberiam cerca de 880 cadeias dessas em um núcleo. **Performance não é o
gargalo**, e paralelizar o processamento seria otimizar algo que já sobra
quase mil vezes.

Threads extras dentro do callback tendem a piorar, não melhorar: sincronizar
custa dezenas de microssegundos e adiciona variação imprevisível. Trocar um
trabalho estável por um mais rápido na média que ocasionalmente estoura o
prazo é um mau negócio quando cada estouro é audível. Aqui previsibilidade
vale mais que vazão — é o que o §69 do AI_GUIDELINES já orientava.

## Objetivos futuros

As próximas fases estão no [ROADMAP](ROADMAP.md), e o que falta nos amps e nas caixas, em
[Pendências dos amps](docs/pendencias-amps.md).

## Requisitos

- CMake 3.20 ou superior;
- um compilador com suporte a C++20 (Clang, GCC ou MSVC recentes).

### Dependências

O CMake baixa sozinho as versões fixadas do NeuralAmpModelerCore e do Eigen e, para o
desktop, de SDL3 e Dear ImGui. O acesso à placa de som já está no repositório:

**[miniaudio](https://miniaud.io) 0.11.25** — acesso ao dispositivo de áudio
do sistema. Domínio público (ou MIT-0, à escolha), um único header em
`third_party/miniaudio/`. Não precisa ser instalada nem baixada no build.

Foi escolhida por três motivos: é um arquivo, não impõe modelo de projeto, e
fica confinada a `src/platform/`. O núcleo de DSP não a enxerga — o alvo
`ibifx_core` sequer tem o diretório dela no caminho de include, então incluí-la
por engano dentro do core quebra o build. Isso torna o princípio 1 do
ARCHITECTURE verificável pelo compilador, e não apenas uma intenção.

Trocar por JUCE ou RtAudio depois significa reescrever
`src/platform/AudioDevice.cpp`, sem tocar em uma linha de DSP.

## Como compilar

### Builds prontas no GitHub

O workflow [Build Windows and macOS](.github/workflows/build-desktop.yml) compila
as versões Release para Windows x64, macOS Intel e macOS Apple Silicon, executa
os testes e disponibiliza três pacotes na seção **Artifacts** de cada execução
em **Actions**. Ele roda a cada push na `main` ou em uma tag `v*`. Para gerar
uma build sob demanda, abra **Actions → Build Windows and macOS → Run workflow**.

Cada pacote contém o programa de terminal (`ibifx`), a interface gráfica
(`ibifx_desktop`), as pastas `presets`, `irs` e `assets`, o README e a licença. No macOS,
a interface gráfica é um executável de linha de comando; os pacotes não são
assinados nem notarizados.

Na interface desktop, abra **Biblioteca → Presets** para escolher o rig
e ajustar o **Crossfade** entre 10 e 30 ms. O padrão é 20 ms. A troca
prepara os módulos em outra thread e mantém o dispositivo ligado. O botão
**DSP** mostra o custo do processamento. Consulte [trocas de rig](docs/preset-transitions.md)
e [medições](docs/dsp-benchmarks.md).

No desktop e na web, abra **DSP → Bypass** para escolher Hard, Smooth ou
Trails. O padrão Trails mantém as repetições de delay e a reverberação ao
desligar o efeito. No desktop, **Caudas na troca de preset** é uma opção
separada. Veja [bypass e caudas](docs/bypass.md).

Na interface desktop, o seletor **Captador** ao lado dos medidores de entrada e
saída aplica **Single → Humbucker** ou **Humbucker → Single** antes da cadeia de
efeitos. **Original** desliga a conversão. O ajuste é global e não ocupa um
slot; veja [como a simulação funciona](docs/simulacao-de-captadores.md) e seus
limites com uma guitarra de saída mono.
Há também uma [apresentação do simulador](docs/apresentacao-simulador-captadores.md)
com modos, uso e estado da implementação.

### macOS / Linux

```sh
cmake -S . -B build
cmake --build build
./build/ibifx
```

### Windows — Visual Studio (MSVC)

```bat
cmake -S . -B build
cmake --build build --config Debug
.\build\Debug\ibifx.exe
```

O gerador do Visual Studio é **multi-config**: ele produz um único conjunto de
arquivos de projeto que serve para Debug e Release, e a escolha acontece no
momento do build. Por isso o `--config Debug` é obrigatório aqui e o binário sai
em um subdiretório com o nome da configuração.

### Windows — Ninja ou MinGW

```bat
cmake -S . -B build -G Ninja
cmake --build build
.\build\ibifx.exe
```

Estes geradores são **single-config**: a configuração é escolhida no momento do
`cmake -S . -B build` (o projeto usa `Debug` por padrão) e o executável fica
direto em `build/`.

## Como rodar os testes

```sh
cmake --build build
ctest --test-dir build --output-on-failure
```

O `--output-on-failure` faz o CTest mostrar a saída do teste apenas quando
ele falha. Sem essa opção você recebe só "Passed" ou "Failed", sem saber
qual verificação divergiu.

Para rodar o executável de teste direto, sem o CTest — útil para ver todas
as verificações, inclusive as que passaram:

```sh
./build/tests/test_gain_processor
./build/tests/test_clipper
./build/tests/test_soft_clipper
./build/tests/test_audio_module
./build/tests/test_module_chain
./build/tests/test_parameter
./build/tests/test_delay
./build/tests/test_smoothed_value
./build/tests/test_wav_file
./build/tests/test_offline
./build/tests/test_audio_graph
./build/tests/test_command_queue
./build/tests/test_live_engine
```

Cada módulo tem seu próprio executável de teste, e não um binário único com
todos. Assim o CTest reporta `gain_processor` e `clipper` separadamente, e uma
falha já aponta o módulo culpado. Vale lembrar que cada arquivo de teste tem
seu próprio `main()` — dois deles não caberiam no mesmo executável.

O `test_audio_module` é diferente dos que testam um módulo só: em vez de
conferir o que um módulo calcula, ele testa o mecanismo que os une — se a
chamada virtual chega na implementação certa, se uma cadeia de tipos diferentes
processa na ordem correta, se destruir por ponteiro para a base é seguro e se
o ajuste genérico de parâmetros funciona sem conhecer o tipo concreto.

## Saída esperada

```text
IbiFX starting...

1. PARAMETROS DA CADEIA — descobertos, nao codificados

MODULO        ID          VALOR     FAIXA           NORMALIZADO
Gain          gain        1.00      -8 .. 8         0.56
Clipper       threshold   1.00      0 .. 2          0.50

2. AJUSTE GENERICO — setParameter("Gain", "gain", 4.0)

cadeia: Gain -> Clipper

entrada:                    0.00    0.10    0.20    0.25    0.30    0.50   -0.40   -0.90
saida:                      0.00    0.40    0.80    1.00    1.00    1.00   -1.00   -1.00

3. FORA DA FAIXA — o teto do Clipper vai ate 2.0

pedimos 99.0 e o parametro guardou 2.00

4. BYPASS — o clipper continua na cadeia, mas e pulado

cadeia: Gain -> Clipper (bypass)

entrada:                    0.00    0.10    0.20    0.25    0.30    0.50   -0.40   -0.90
saida:                      0.00    0.40    0.80    1.00    1.20    2.00   -1.60   -3.60

5. CORTE TROCADO — o clipper sai, o softclipper entra

cadeia: Gain -> SoftClipper

entrada:                    0.00    0.10    0.20    0.25    0.30    0.50   -0.40   -0.90
saida:                      0.00    0.38    0.66    0.76    0.83    0.96   -0.92   -1.00

no hard clipping, 1.20 / 2.00 / -3.60 viraram todos o mesmo valor.
no soft, eles continuam distinguiveis entre si.


6. DELAY — um impulso e seus ecos (10 Hz, 0.3 s, feedback 0.5)

impulso:                    1.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00
ecos:                       0.00    0.00    0.00    1.00    0.00    0.00    0.50    0.00    0.00    0.25    0.00    0.00    0.12

cada eco vale metade do anterior: 1.00, 0.50, 0.25, 0.12...
e por isso que feedback >= 1.0 nunca pararia de crescer.

7. O ESTADO ATRAVESSA OS BLOCOS — agora entra so silencio

silencio:                   0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00
ecos:                       0.00    0.00    0.06    0.00    0.00    0.03    0.00    0.00    0.02    0.00    0.00    0.01    0.00

nada entrou, e mesmo assim saiu som: e a memoria do delay.

8. RESET — descarta o eco pendente

apos reset:                 0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00

silencio absoluto: o reset esvaziou o buffer circular.


9. SMOOTHING — ganho indo de 1.0 para 0.0

sem prepare:                0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00    0.00
com rampa:                  0.90    0.80    0.70    0.60    0.50    0.40    0.30    0.20    0.10    0.00    0.00    0.00

sem rampa o valor cai de 1.00 para 0.00 entre duas amostras vizinhas.
esse degrau nao estava no sinal: o ouvido escuta um clique.
com rampa a queda leva 10 amostras e a onda continua continua.


10. GRAFO — dois caminhos paralelos somados

entrada:                    1.00    0.50   -0.25    0.10
A(x2) + B(x3):              5.00    2.50   -1.25    0.50

cada caminho recebeu o sinal ORIGINAL, nao a saida do outro.
1.00 virou 2.00 + 3.00 = 5.00, e nao 1.00 x 2 x 3 = 6.00.

11. CICLO — o grafo recusa realimentacao sem atraso

conectar C -> A fecharia um ciclo? sim
recusada: AudioGraph::connect: a conexao fecharia um ciclo

ordem de processamento: Gain(1) Gain(2) Gain(3) 


uso:
  ./build/ibifx                          demonstracao no terminal
  ./build/ibifx --generate saida.wav     gera um sinal de teste
  ./build/ibifx entrada.wav saida.wav    processa um arquivo
```

O demo monta **uma única cadeia** e a manipula cinco vezes, sem recompilar.

**Etapa 1** lista os parâmetros que existem na cadeia. Nada ali está escrito no
código do demo: ele pergunta a cada módulo quantos parâmetros tem e quais são.
Um módulo novo apareceria nessa tabela sozinho.

**Etapa 2** ajusta o ganho por `setParameter("Gain", "gain", 4.0)` — dois textos
e um número, sem mencionar o tipo `GainProcessor`. O resultado é um pedal de
drive: o ganho empurra o sinal contra o teto e o clipper corta o excedente. É
por isso que o botão "gain" de um pedal de distorção não é um controle de
volume; ele controla quantas amostras batem no limite, ou seja, quanta
distorção existe.

**Etapa 3** pede um teto de `99.0` para o `Clipper` e recebe `2.00` de volta,
porque é onde a faixa termina. O parâmetro protege o módulo.

**Etapa 4** põe o clipper em bypass. Ele continua na cadeia, apenas é pulado, e
o sinal sai estourado (`2.00`, `-3.60`) porque ninguém o segura.

**Etapa 5** troca o tipo de corte. Onde a entrada valia `1.20`, `2.00` e
`-3.60`, o hard clipping devolvia `1.00`, `1.00` e `-1.00`: três valores
distintos viraram o mesmo, e a informação se perdeu. O soft clipping devolve
`0.83`, `0.96` e `-1.00`, mantendo a hierarquia entre eles — é essa preservação
da diferença que o ouvido lê como definição, e é por isso que overdrive soa
encorpado onde fuzz soa chapado.

**Etapas 6 a 8** mostram o `Delay`, e usam um sample rate de 10 Hz — absurdo
para áudio, ideal para ver o mecanismo: com `time = 0.3 s` o atraso dá
exatamente 3 amostras, e os ecos cabem numa linha de terminal.

A entrada é um **impulso**, um único `1.00` seguido de silêncio. Onde ele
reaparecer é, literalmente, o atraso do módulo — e ele reaparece na posição 3,
depois 0.50 na 6, 0.25 na 9, 0.12 na 12. Cada eco vale metade do anterior,
porque `feedback = 0.5` multiplica o sinal a cada volta. É uma progressão
geométrica, e é exatamente por isso que `feedback >= 1.0` nunca pararia de
crescer — daí a faixa do parâmetro terminar em `0.95`.

A etapa 7 é a mais reveladora: entra **só silêncio** e mesmo assim sai som. Os
ecos que continuavam guardados no buffer circular seguem saindo, agora bem mais
baixos (`0.06`, `0.03`, `0.02`, `0.01`). É a memória do módulo, atravessando a
fronteira do bloco. Nenhum dos três módulos anteriores conseguiria fazer isso.

A etapa 8 chama `reset()` e o silêncio volta a ser absoluto — o buffer circular
foi zerado, sem que nenhum parâmetro fosse alterado.

**A etapa 9** mostra o smoothing. A entrada é um sinal constante de `1.00`, o
mais simples possível de ler: qualquer coisa que apareça na saída veio do
parâmetro, não do sinal. O ganho vai de `1.0` para `0.0` nos dois casos.

Sem `prepare()`, a queda acontece **entre duas amostras vizinhas** — a saída já
começa em `0.00`. Esse degrau não estava no sinal, e é ele que o ouvido escuta
como clique. Com a rampa, a mesma queda leva 10 amostras (`0.90`, `0.80`,
`0.70`...) e a onda permanece contínua. O valor final é idêntico nos dois
casos: o erro nunca esteve em *para onde* o parâmetro foi, e sim em *quão
rápido* chegou lá.

**As etapas 10 e 11** mostram o grafo. Dois ganhos recebem o mesmo sinal de
entrada e suas saídas são somadas: `1.00` vira `2.00 + 3.00 = 5.00`. Numa
cadeia linear o resultado seria `1.00 × 2 × 3 = 6.00`, porque o segundo módulo
receberia a saída do primeiro — e é exatamente essa diferença que justifica o
grafo existir.

A etapa 11 tenta fechar um ciclo e é recusada, com a mensagem dizendo o
motivo. Em seguida o grafo imprime sua ordem de processamento, calculada por
ordenação topológica.

Note também a amostra `0.25`: com ganho 4.0 ela cai exatamente em `1.0`, o
limite. Ela **não** é cortada — valores no teto são válidos, e há um teste
dedicado a essa fronteira.

## Nota sobre `build/`

O diretório `build/` é descartável e não é versionado. Apagá-lo e reconfigurar é
sempre seguro — e é a primeira coisa a tentar quando o build se comporta de
forma estranha. Não reaproveite um `build/` gerado em outro sistema
operacional: ele contém caminhos absolutos daquela máquina.

## Documentação

- [Evolução do motor DSP](docs/plano-evolucao-dsp.md) e [progresso da implementação](docs/implementation-progress.md).
- [Segurança de áudio em tempo real](docs/realtime-safety.md) e [medições do DSP](docs/dsp-benchmarks.md).
- [Oversampling por módulo](docs/oversampling.md), [compensação de latência](docs/latency-compensation.md),
  [gabinete com dois microfones](docs/dual-mic-cabinet.md), [modelos NAM](docs/nam.md) e
  [distribuição web](docs/web-distribution.md).
- [IbiFX Studio](docs/studio.md) — a interface React numa janela nativa, com o áudio em C++.
- [Plano da aba Prática](docs/plano-pratica.md) — o que falta para tocar junto, cortar e gravar por cima.
- [Transposição](docs/transposicao.md) — afinar meio tom abaixo ou somar uma oitava, com medições.
- [Caixas de fábrica](docs/caixas-de-fabrica.md) — as seis caixas próprias e como são feitas.
- [Efeitos estéreo](docs/efeitos-estereo.md) — chorus, ping-pong e hall que não cancelam em mono.
- [Modo 3D e zoom do painel](docs/modo-3d.md) — o rig inteiro em 3D e o zoom 2D com valores nos controles.
- [Interface React e WebAssembly](docs/webassembly.md) — como compilar o áudio,
  executar a primeira tela React e estudar a ligação entre os controles e o DSP;
- [Equipamentos Blender](docs/equipamentos-blender.md) — coleção visual de pedais, amps e gabinetes,
  renders interativos e organização das fontes 3D;
- [ARCHITECTURE.md](ARCHITECTURE.md) — visão arquitetural inicial;
- [ROADMAP.md](ROADMAP.md) — fases planejadas de desenvolvimento;
- [AI_GUIDELINES.md](AI_GUIDELINES.md) — regras para assistentes de IA que
  trabalham neste repositório.
