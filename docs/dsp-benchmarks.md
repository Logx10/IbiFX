# Medições do DSP

## Cadeia nativa em 21/12/2026

Apple M4 arm64, Apple Clang 21.0.0, SDK macOS 26.5, C++20, Release
(`-O3 -DNDEBUG`). Entrada mono senoidal de 375 Hz com amplitude de 0,05,
saída estéreo, 48 kHz e 128 frames. Orçamento de 2.666,67 µs por bloco.

O executável mede `processStereo` sem driver ou interface. Faz 1.000 blocos
de aquecimento e cronometra 20.000 blocos. Cada coluna mostra a mediana
de cinco execuções. A cadeia vazia fica perto da resolução do relógio.
Estes números não medem a latência de entrada e saída.

| Versão | Cadeia | Média (µs) | P95 (µs) | P99 (µs) |
| --- | --- | ---: | ---: | ---: |
| bfa55e9 | Vazia | 0,021 | 0,042 | 0,042 |
| bfa55e9 | buildDefaultChain | 16,019 | 16,459 | 19,916 |
| bfa55e9, repetição alternada | Vazia | 0,021 | 0,042 | 0,042 |
| Fase 1, alternada | Vazia | 0,020 | 0,042 | 0,042 |
| bfa55e9, repetição alternada | buildDefaultChain | 16,067 | 16,250 | 19,542 |
| Fase 1, alternada | buildDefaultChain | 16,128 | 16,292 | 19,458 |

A primeira medição precedeu as alterações. Para comparar sob carga semelhante,
repetimos o binário anterior alternando com o novo. A diferença entre as
medianas das médias foi de +0,062 µs por bloco (+0,38%). As duas versões
consumiram cerca de 0,6% do orçamento por bloco. A variação entre execuções
foi maior que essa diferença. A medição exclui a conversão de entrada e
saída, a fila sob carga, os custos do driver e o restante do aplicativo.
A seção seguinte à reprodução amplia a medição para mais rigs e taxas.

## Reprodução

```sh
cmake -S . -B build-rt -DCMAKE_BUILD_TYPE=Release
cmake --build build-rt --target ibifx_benchmark_chain -j 4
for i in 1 2 3 4 5; do ./build-rt/ibifx_benchmark_chain; done
```

Para medir a revisão antiga, use apenas a rotina de referência
`baseline()` do [benchmark](../tools/benchmark_chain.cpp) com o núcleo
daquela revisão. Os modos novos dependem do monitor. A entrada é gerada antes
da medição. O percentil usa a posição inteira correspondente na lista ordenada.

## Monitor do desktop

Com o áudio ligado, abra **DSP** ao lado da taxa de amostragem. O tempo
medido vai da entrada à saída da função entregue ao dispositivo. Inclui
conversão de canais, controles e a cadeia. Ficam fora o agendamento do
sistema e o tempo gasto nos buffers do hardware.

- O prazo em ms é `1000 × frames / Hz` para o último bloco.
- A média, P95 e P99 usam até 512 blocos recentes. O percentil usa a posição
  arredondada para cima na série ordenada. A carga é 100 vezes a soma das
  durações dividida pela soma dos prazos, inclusive para blocos variáveis.
  É a fração do prazo do áudio consumida pelo callback, independente do uso
  total da CPU.
- O pico e a contagem de blocos acima do prazo abrangem a sessão desde a
  última partida. O backend atual não expõe contagem portátil de xruns.
- Entrada e saída estimam a capacidade de buffer configurada na abertura
  por `1000 × frames por período × períodos / Hz` de cada endpoint.
  O modo Null deixa ambos indisponíveis. A [latência declarada](latency-compensation.md)
  vem dos módulos da cadeia. Não medimos ida e volta.
- **Medir módulos** mostra médias de lotes de 32 blocos. Cada intervalo
  inclui o trabalho de roteamento e a leitura do relógio. Um slot em
  bypass ainda custa a passagem pelo observador. Fechar o painel encerra
  essa coleta. A [versão web](webassembly.md) mostra um subconjunto.

### Custo do monitor

Mesma máquina e configuração de 48 kHz e 128 frames. O modo `--monitor`
executa a pedaleira com três níveis de instrumentação, na mesma ordem, sem
interface nem dispositivo. Usamos a mediana das médias de cinco execuções,
cada uma com 1.000 blocos de aquecimento e 20.000 medidos por modo.

| Coleta | Média (µs) | Mínimo e máximo das médias (µs) |
| --- | ---: | ---: |
| Sem monitor | 16,003 | 15,923 a 16,284 |
| Janela e contadores | 15,957 | 15,895 a 16,633 |
| Janela e perfil por módulo | 16,062 | 16,018 a 16,918 |

As diferenças entre medianas ficaram abaixo da variação entre rodadas.
A leitura e a ordenação na interface ficaram fora deste ensaio.

## Matriz de rigs em 21/12/2026

Apple M4 arm64, Apple Clang 21.0.0, SDK macOS 26.5, C++20, Release
`-O3 -DNDEBUG`. O alvo do NeuralAmpModelerCore usa `NAM_SAMPLE_FLOAT`
e `-O2` como última opção de otimização. Revisão do NAM
`d3189ed482ded880c128bf312941266c4fa5ceec`.

Cada combinação processa uma senoide contínua de 375 Hz com amplitude
0,05. São 100 blocos de aquecimento e 1.000 medidos. O intervalo inclui
`processStereo` e, no crossfade, a cópia para o segundo rig, o segundo
processamento e a mistura. Preparação, geração de sinal, verificação de
saída finita e estatísticas ficam de fora. É uma medição offline do DSP.

Executamos duas rodadas a 44,1, 48 e 96 kHz com 32, 64, 128, 256 e
512 frames. O [CSV completo](dsp-benchmarks.csv) identifica a rodada em
`run` e o modelo selecionado para os três cenários NAM em `matrix_model`.
As cinco outras cadeias se repetem em cada matriz, sem carregar NAM.

- O padrão é `example_models/wavenet_a1_standard.nam` da dependência.
  O arquivo não declara taxa e o motor aceitou as 120 combinações.
  A aceitação não certifica a fidelidade do timbre em todas as taxas.
- Também testamos uma captura local `Marshall Major 200W.nam` do tipo
  SlimmableContainer, fora do Git. O motor aceita esse modelo a 48 kHz.
  Em cada rodada 90 combinações rodaram e as outras 30 receberam
  `unsupported_rate`, sem dados numéricos. Desde o marco 10 do plano, essas
  combinações rodam com [conversão de taxa](nam.md#taxas-diferentes) e a
  matriz não emite mais esse estado; as rodadas acima são anteriores.
- Pedaleira usa `buildDefaultChain`. O amplificador é o Brit 800 e a IR é
  `irs/Factory/Brit 4x12.wav`. As duplas usam duas instâncias independentes,
  uma por lado, com Split, Branch e Merge, sem gabinete.
- Crossfade mantém Brit 800 com IR e pedaleira processando continuamente
  e alterna a mistura estéreo com rampas lineares de 20 ms. Esse cenário
  mede a sobreposição. O ensaio da implementação real está na seção seguinte.

### Recorte de 48 kHz e 128 frames

Segunda rodada, prazo de 2.666,67 µs. Para os rigs sem NAM, a tabela usa a
matriz padrão. Todos os tempos estão em microssegundos.

| Rig | Média | P95 | P99 | Pior | Carga média | Acima do prazo |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Vazia | 0,021 | 0,042 | 0,042 | 0,042 | 0,0008% | 0 |
| Pedaleira | 16,25 | 16,63 | 20,71 | 26,58 | 0,61% | 0 |
| Brit 800 + IR | 51,72 | 55,17 | 59,04 | 75,71 | 1,94% | 0 |
| WaveNet + IR | 140,06 | 146,63 | 155,54 | 186,42 | 5,25% | 0 |
| WaveNet + IR + Delay + Reverb | 141,65 | 148,29 | 156,71 | 167,00 | 5,31% | 0 |
| Dois Brit 800 | 82,08 | 85,88 | 92,71 | 101,67 | 3,08% | 0 |
| Dois WaveNet | 259,18 | 270,00 | 282,50 | 314,33 | 9,72% | 0 |
| Dois Marshall Major | 175,54 | 190,50 | 663,88 | 5.064,63 | 6,58% | 2 |
| Crossfade simulado | 67,96 | 71,33 | 76,75 | 104,63 | 2,55% | 0 |

A primeira rodada teve zero blocos acima do prazo e a segunda teve oito,
totalizando oito em 420.000 blocos medidos. O maior pico foi de 19,714 ms
com WaveNet + IR + Delay + Reverb a 44,1 kHz e 128 frames. O crossfade
teve um bloco de 5,031 ms nessa mesma configuração de taxa e tamanho,
com prazo de 2,902 ms. A maior carga média foi de 23,09% com dois WaveNet
a 96 kHz e 32 frames na primeira rodada.

O relógio mede tempo decorrido e inclui possíveis pausas de agendamento.
O ensaio não isola a causa dos picos nem confirma falhas do driver.
A margem média sozinha é insuficiente para decidir se o motor pode
sobrepor dois rigs ao vivo.

### Reproduzir os novos modos

Após compilar o alvo opcional acima, execute na raiz do projeto.

```sh
for i in 1 2 3 4 5; do ./build-rt/ibifx_benchmark_chain --monitor; done
for i in 1 2; do
  ./build-rt/ibifx_benchmark_chain --matrix > "padrao-$i.csv"
  ./build-rt/ibifx_benchmark_chain --matrix "models/Marshall Major 200W.nam" > "major-$i.csv"
done
```

O segundo comando de matriz requer a captura local. Para outro modelo,
substitua o caminho. Os arquivos individuais saem sem as duas colunas de
identificação adicionadas ao consolidar o CSV no repositório.

## Transição implementada no desktop

O modo `--transitions` mede a rotina real `RigTransition::process` em vez da
mistura contínua usada na matriz inicial. Na mesma máquina e com as mesmas
flags Release, processamos uma senoide de 375 Hz a 48 kHz, 128 frames e
amplitude 0,05. A rampa de 20 ms ocupa 960 amostras. A medição inclui os
oito blocos completos de cada troca, com prazo de 2.666,67 µs por bloco.

Cada execução começa com NAM, Brit 4x12, Delay e Reverb. Percorre os seis
presets de fábrica em ordem de arquivo e carrega duas instâncias sucessivas
do rig NAM. Assim a última troca sobrepõe dois NAM com IR e efeitos.
Repetimos a sequência dez vezes por execução. Os percentis incluem as 80
trocas do conjunto inteiro. Os modelos da tabela identificam o rig NAM.

| Rodada | Modelo | Média (µs) | P95 (µs) | P99 (µs) | Pior (µs) | Blocos acima do prazo |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | WaveNet A1 Standard | 224,561 | 388,500 | 490,375 | 524,250 | 0 de 640 |
| 1 | Marshall Major 200W | 167,637 | 272,708 | 467,167 | 615,250 | 0 de 640 |
| 2 | WaveNet A1 Standard | 222,201 | 385,958 | 489,417 | 623,625 | 0 de 640 |
| 2 | Marshall Major 200W | 168,406 | 268,541 | 314,166 | 431,417 | 0 de 640 |

A segunda rodada inclui a validação final dos parâmetros antes da publicação.
Uma sonda temporária repetiu a segunda rodada com contagem de operadores
escalares `new` e `delete` somente durante `process`. Encontrou zero chamadas
nos 1.280 blocos instrumentados. A sonda não cobre todos os alocadores.

```sh
cmake --build build-rt --target ibifx_benchmark_chain
./build-rt/ibifx_benchmark_chain --transitions
./build-rt/ibifx_benchmark_chain --transitions "models/Marshall Major 200W.nam"
```

A última linha depende do modelo local. A preparação, a espera pela
publicação e o descarte ficaram fora da cronometragem. O ensaio offline
não mede o driver, a concorrência com o carregamento durante a execução
do rig anterior ou os demais serviços do callback. A margem observada
depende da máquina, do tamanho do bloco e dos modelos escolhidos.

## Trocas com caudas ativadas

O modo `--trails` usa o mesmo conjunto de presets e a configuração da
transição implementada, com caudas de até 10 s e rampa de 20 ms. Depois de
cada troca, mede até 64 blocos adicionais com a cauda anterior ativa antes
de solicitar a próxima. Inclui os blocos de encerramento antecipado da
cauda quando o pedido seguinte está pronto. As médias incluem esses blocos
adicionais e representam um intervalo diferente do modo `--transitions`.

| Modelo | Trocas | Blocos | Média (µs) | P95 (µs) | P99 (µs) | Pior (µs) | Acima do prazo |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| WaveNet A1 Standard | 80 | 5.258 | 123,952 | 259,208 | 308,875 | 778,458 | 0 |
| Marshall Major 200W | 80 | 5.258 | 113,996 | 259,500 | 273,833 | 347,209 | 0 |

```sh
cmake --build build-rt --target ibifx_benchmark_chain
./build-rt/ibifx_benchmark_chain --trails
./build-rt/ibifx_benchmark_chain --trails "models/Marshall Major 200W.nam"
```

Na repetição com sonda temporária de `new` e `delete` escalares, foram zero
chamadas dentro de `RigTransition::process` nos 10.516 blocos, com buffers
de entrada e saída pré-alocados. A mesma sonda no teste de bypass detectou
duas alocações e uma liberação ao entregar um vetor de saída direito vazio
e depois aumentá-lo. O teste passou a reservar o canal antes da medição,
como o LiveEngine já faz. A repetição registrou zero chamadas. Outros
alocadores, agendamento do driver e escuta não são cobertos pela sonda.
