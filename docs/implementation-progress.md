# Progresso da evolução do DSP

## 21/12/2026 · Fase 1

Base `bfa55e9`. A revisão inicial reproduziu uma corrida entre
`ModuleChain::applyCommand` e `isBypassed`, a aplicação de comandos no
preset seguinte, a aceitação de NaN e a perda de um impulso ao passar de
128 para 256 frames no WASM. Os testes novos de parâmetros, comandos
obsoletos e blocos variáveis falharam antes das correções.

### Mudanças

- `src/ModuleChain`, `CommandQueue` e `MidiMapping` publicam bypass,
  limitam o consumo por bloco, aplicam grupos e lotes completos e
  invalidam pedidos pendentes ao mudar índices.
- `src/platform/LiveEngine` e `AudioDevice` protegem a partida, a
  destruição, a reserva dos caminhos paralelos e a fronteira C do callback.
- `src/gui/DesktopUI`, `src/tui/PedalboardUI` e `src/main.cpp` tratam
  recusas da fila. O desktop mantém a montagem anterior durante a partida.
- `src/Parameter`, `AudioSample.h`, `NamModel.cpp`, o plugin CLAP e
  `apps/web/wasm_engine.cpp` tratam valores inválidos. O WASM conserva
  uma área fixa para a view de entrada e saída do AudioWorklet.
- Testes ampliados em `test_command_queue`, `test_live_engine`,
  `test_midi_mapping`, `test_parameter` e `web-wasm.test.mjs`.
  O CMake inclui o alvo opcional de `tools/benchmark_chain.cpp`.

### Validação

| Verificação | Resultado |
| --- | --- |
| Release macOS arm64 com desktop, CLI e CLAP | Compilação e 59/59 testes |
| AddressSanitizer + UndefinedBehaviorSanitizer, sem GUI | 59/59 testes |
| ThreadSanitizer separado, sem GUI | 59/59 testes |
| C++/WASM Release com Emscripten 7.0.3 | 5/5 testes |
| React, TypeScript, Worklet simulado e módulo WASM real | 25/25 testes e build Vite |
| Render offline do sinal gerado, 3 s mono a 44,1 kHz | WAV idêntico byte a byte ao da base |
| Estresse de comandos | 12 mil pedidos de UI e 12 mil MIDI, blocos de 32 e 128 frames |
| Medição alternada da pedaleira a 48 kHz e 128 frames | 16,07 µs antes e 16,13 µs depois |

Também repetimos os testes de fila e motor ao vivo dez vezes cada com
ThreadSanitizer. As vinte execuções passaram.

Uma sonda local temporária interceptou `operator new` e `operator delete`
escalares durante 350 chamadas a `processStereo`, com dois caminhos de ganho,
pedaleira após Merge e comandos de bypass e MIDI. Encontrou zero chamadas
entre 32 e 16.384 frames com reserva prévia. O ensaio não cobriu todos os
alocadores, modelos NAM ou o driver.

Os builds de validação usaram dependências temporárias nas revisões do CMake.
O SDK avisou sobre Binaryen 134 em vez de 133. O Vite avisou sobre um
arquivo JavaScript minificado acima de 500 kB. O artefato WASM validado foi
copiado para o diretório padrão usado pelo npm. Para refazer os builds após
a limpeza das pastas temporárias, configure diretórios novos com o CMake.

### Limites e retomada

A validação de áudio ao vivo usou o backend nulo. Faltam guitarra, interface,
controlador MIDI físico e escuta das transições. A troca de preset ainda
para o dispositivo. O bypass de delay ainda pode congelar um eco e soltá-lo
ao religar. O suporte a caudas será tratado em etapa própria.

Próximo marco do [plano](plano-evolucao-dsp.md) é medir o callback com rigs
representativos antes do crossfade. Consulte [segurança](realtime-safety.md),
[trocas](preset-transitions.md) e [medições](dsp-benchmarks.md).

## 21/12/2026 · Marco 2 do plano local, monitor de desempenho

A medição antecedeu a troca de rigs. O botão **DSP** do desktop lê a
janela do callback e habilita o perfil por módulo sob demanda. Na web o
botão abre o diagnóstico dos blocos e das estimativas fornecidas pelo
navegador. A aparência dos equipamentos permaneceu igual.

- `src/platform/CallbackMonitor`, `ModuleProfiler`, `AudioDevice`,
  `LiveEngine` e `src/gui/DesktopUI` implementam a coleta e o painel.
- `AudioModule`, `Oversampler`, os módulos com FIR e `ModuleChain`
  declaram a [latência conhecida](latency-compensation.md).
- `apps/web/wasm_engine.cpp`, `processor.js`, `scripts/prepare-audio.mjs`,
  `src/audio/engine.ts`, `DspPanel.tsx`, `App.tsx` e `styles.css` fazem
  a integração web. O CMake exporta a consulta WASM.
- `tools/benchmark_chain.cpp` e CMake acrescentam a matriz e o custo da
  coleta. `NamModel::UnsupportedRate` distingue incompatibilidade de taxa
  de outros erros de preparação.
- `tests/test_live_engine.cpp`, `web-audio.test.mjs` e `web-wasm.test.mjs`
  cobrem janela, prazos fracionários, reinício, impulso, vias em bypass,
  perfil, mensagens, blocos excessivos e respostas após a parada.

Passaram os 59 testes nativos em cada configuração (Release, ASan + UBSan
e TSan), os cinco C++/WASM e os 26 Node. O build de produção web passou.
Persistem os avisos de Binaryen e tamanho do pacote da fase anterior.
O WAV de referência continuou idêntico byte a byte. No Safari confirmamos
a abertura e o fechamento do painel com áudio desligado. O motor nativo
foi testado com backend nulo. Faltam a inspeção visual do painel ImGui,
a escuta e a medição com interface física.

As [medições](dsp-benchmarks.md) registram oito blocos acima do prazo em
420 mil. O ensaio sintético de crossfade teve um pico acima do prazo a
44,1 kHz e 128 frames. O próximo marco é preparar rigs fora do callback,
publicar e retirar a cadeia sem bloquear o áudio e validar a transição
sob carga. A troca atual ainda para o dispositivo.

## 21/12/2026 · Marco 3 do plano local, transição de rigs

O desktop troca presets e edições de cadeia com o dispositivo em execução.
O padrão é uma rampa linear de 20 ms, ajustável de 10 a 30 ms durante a
sessão. O [fluxo de troca](preset-transitions.md) detalha as decisões de
concorrência, a política de pedidos consecutivos e os limites musicais.

- `src/platform/RigTransition` prepara uma montagem isolada por vez, aceita
  o pedido pendente mais recente e só descarta a montagem anterior no
  controle, após confirmação do áudio. `LiveEngine` integra este estágio
  à DI, captador, afinador, reamp, prática e perfil por módulo.
- `src/gui/DesktopUI` adota o layout entre quadros e aguarda a confirmação
  para excluir uma IR em uso. Controles dependentes de índices ficam
  temporariamente indisponíveis. A lista permite escolher outro preset.
- `tests/test_rig_transition.cpp` e os dois arquivos CMake adicionam testes
  nativos. `tools/benchmark_chain.cpp` mede a rotina real com o modo
  `--transitions`. O contrato de presets e o DSP web permanecem iguais.

Passaram os 60 testes nativos em Release, TSan e ASan + UBSan. Também foram
feitas 15 repetições consecutivas de `rig_transition` em TSan antes da
checagem final de parâmetros e destruição. O WAV do CLI permaneceu idêntico.
Nas [duas rodadas offline](dsp-benchmarks.md) de 160 trocas cada, os 2.560
blocos ficaram dentro do prazo. O teste com miniaudio usou o backend nulo.
A janela abriu com `--null`, mas a automação do macOS não expôs a janela SDL
para validar os cliques. Faltam escuta com guitarra, teste de estabilidade
em hardware e conferência visual dos controles.

A troca de backing track ainda para o dispositivo. A rampa de rig não
preserva as caudas após seu fim. O próximo marco é bypass suave por efeito
e política de caudas, com testes de impulso, silêncio e retomada.

## 21/12/2026 · Marco 4 do plano local, bypass e caudas

O [bypass](bypass.md) da sessão oferece Hard, Smooth e Trails no desktop
e na web. A rampa é de 5 ms. O padrão Trails usa limite de 10 s. A opção de
preservar caudas entre presets vem desligada e está disponível no desktop.

- `Bypass.h`, `AudioModule`, `ModuleChain`, `Delay` e `Reverb` implementam
  as rampas, a mistura e a suspensão por silêncio ou prazo. O Delay invalida
  seu histórico em tempo constante.
- `RigTransition` mantém no máximo uma montagem anterior com cauda e libera
  os recursos no controle. `DesktopUI`, o adaptador WASM, o worklet,
  `engine.ts`, `DspPanel.tsx` e os estilos expõem a política de sessão.
- O CMake passou a compilar `test_bypass` em nativo e WASM. Ampliamos
  `test_rig_transition`, os testes Node e o benchmark com `--trails`.

Passaram os 61 testes nativos em Release, TSan e ASan + UBSan, 6 C++/WASM
e 27 Node. O build web passou com os avisos já registrados de Binaryen
e tamanho do pacote. O WAV de referência do CLI continuou idêntico.
No Safari conferimos o modo inicial e a seleção de Smooth com áudio
desligado. Os [benchmarks](dsp-benchmarks.md) registraram 160 trocas e
10.516 blocos offline dentro do prazo. Ainda faltam a escuta com guitarra,
a conferência visual do controle ImGui e medições com o driver físico.

O próximo marco do plano local é a troca de cenas sobre a mesma topologia,
com aplicação de um conjunto de controles no mesmo bloco e preservação
das instâncias de NAM e IR.

## 21/12/2026 · Marco 5 do plano local, cenas e snapshots

A [troca de cenas](scenes.md) está disponível no desktop. A inspeção
encontrou agrupamento de equipamentos e vias de mixer, sem um seletor
A/B/C separado. Ambos os recursos foram mantidos. Quatro posições
opcionais pertencem a cada preset. O exemplo de fábrica Quatro Cenas
usa American Clean, Green Screamer 808, a IR Brit 4x12 e efeitos de rack.

- Scene, CommandQueue e ModuleChain validam e publicam cada lote no
  controle. A fila da UI cresce no prepare para comportar uma cena. O
  consumidor libera o lote depois de aplicar todos os alvos no bloco.
- AudioModule, SmoothedValue, GainProcessor, ParallelMarker e Delay
  permitem definir a duração das rampas de ganho, mixer, mix e feedback.
  O volume global segue a mesma duração. Mudo prevalece sobre Solo.
- Preset, Serialization, PresetManager, ChainArgs e os dois pontos de
  entrada preservam o banco em disco e ao regravar pelo CLI. A validação
  acontece antes de truncar o arquivo. O formato atual tem campos opcionais.
- DesktopUI e SceneMidi oferecem captura, edição, teclas de 1 a 4,
  footswitches, solo e Program Change opcional via CoreMIDI no macOS 12+.
  Inserção, movimento e remoção de módulos atualizam as cenas em conjunto.
- O CMake inclui test_scenes em nativo e WASM. Foram ampliados os testes
  de preset, argumentos do CLI e presets de fábrica.

Passaram 62/62 em Release, TSan e ASan + UBSan, 7/7 C++/WASM e 27/27
Node. O build web passou com os avisos anteriores de Binaryen e tamanho.
O WAV de referência do CLI permaneceu idêntico. Salvar e reabrir o exemplo
pelo CLI preservou as quatro cenas e reproduziu o mesmo WAV. O desktop
carregou o exemplo com o dispositivo nulo.

O teste concorrente fez 10 mil trocas sem bloco parcial. O teste com o
LSTM do NAM e a IR de fábrica manteve as instâncias e o histórico da
referência após 16 mudanças de saída. Uma sonda temporária de new/delete
mediu zero chamadas durante process e processStereo nos casos de cenas.
O teste cobre lotes de 301 comandos, fila quase cheia, eco, reverb, solo,
pan, dois trechos paralelos e pacotes CoreMIDI em memória. No sinal de
220 e 440 Hz do teste de fábrica a 48 kHz, os RMS de A a D foram 0,0820,
0,0813, 0,0818 e 0,0969. O maior pico foi 0,161.

Faltam escuta com guitarra e controlador físico, inspeção visual dos
controles ImGui e integração das cenas à interface React. O próximo
marco é o contrato comum dos motores nativo e WASM, antes da expansão
do roteamento estéreo na web.

## 21/12/2026 · Marco 6 do plano local, contrato comum dos motores

O React passa a depender de `AudioEngine` e `AudioSession`, e não mais do
WASM diretamente. Os motores web e nativo aceitam os mesmos comandos,
consultas e medições. Nenhuma amostra de áudio passa pela UI.

- `apps/engine/RigBindings` concentra o catálogo, a montagem do rig a partir
  de `items`, os bindings por instância, os controles globais e quatro
  cenas de sessão. Parâmetros, bypass e controles globais seguem pela fila
  de comandos, e as cenas por `pushScene`. Antes, o WASM escrevia direto
  nos parâmetros.
- `apps/web/wasm_engine.cpp` usa esses bindings. Também copia a entrada para um
  vetor de trabalho, limpa amostras inválidas, acumula picos e exporta
  estado, cenas e comandos pendentes. `processor.js` responde `state`,
  `saveScene` e `setScene` com `requestId` e mede os picos no WASM.
- `apps/engine/native_main.cpp` gera `ibifx_native_engine`, uma ponte de
  JSON por linha sobre o `LiveEngine`, com `--null` ou `--duplex`. O host
  resolve arquivos locais, e a ponte valida extensão, tamanho e tipo.
  `stdio.mjs` é a referência de host Node.
- `apps/web/src/audio/contract.ts`, `engine.ts` e `native.ts` definem e
  implementam o contrato. `App.tsx` recebe o motor, e `main.tsx` mantém o WASM.
- `tests/engine-contract.test.mjs` executa o mesmo roteiro nos dois motores
  e compara os estados. Também cobre erros e reabertura da ponte e mostra
  que caminhos locais não aparecem no estado. O CMake registra
  `native_engine_contract` quando há Node 22.12 ou superior.

Passaram 63/63 em Release, TSan e ASan + UBSan, incluindo o contrato
nativo, além de 7/7 C++/WASM. Os testes Node somaram 29/29, ou 32/32 com
`IBIFX_NATIVE_ENGINE`. O build web passou com o aviso conhecido de tamanho
do pacote. O WASM validado é mais novo que todas as fontes e igual ao de
`apps/web/public/audio`. O SDK temporário foi removido, então recompilar o
WASM exige um emsdk novo.

Faltam a escuta com guitarra, um host real para a ponte nativa (Tauri,
Electron ou outro) e os controles de cena no React. O WAV de referência do
CLI não foi refeito neste marco. O próximo
marco é o estéreo no WASM a partir de `processStereo`.

## 22/12/2026 · Marco 7 do plano local, estéreo no WASM

O WASM passou a processar com `processStereo`, e o worklet entrega L e R
separados. Split, Caminho e Merge entram no catálogo e nos bindings comuns
dos dois motores, com os controles do `ParallelMarker`.

- `apps/engine/RigBindings` aceita os itens `route.*` e recusa estruturas
  malformadas antes de montar a cadeia: Caminho ou Merge sem Split, Split
  aninhado e trecho sem Merge. A ponte nativa herda a mesma validação.
- `apps/web/wasm_engine.cpp` expõe `ibifx_right_buffer`, processa com
  `processStereo` em vetores reservados, limpa os dois canais e mede o pico
  de saída como o maior entre L e R. O CMake exporta a função nova, e
  `prepare-audio.mjs` recusa um WASM que não a tenha.
- `processor.js` copia L e R para a saída. Um destino mono recebe
  `(L + R) / 2`.
- `web-wasm.test.mjs` passou a cobrir L igual a R sem rotas, pan, nível
  e mudo sem vazamento, eco de delay depois do Merge restrito a L, saída
  em −6 dB nos dois canais, soma mono no segundo Split, rotas inválidas
  e o catálogo. `engine-contract.test.mjs` compara um rig com rotas nos dois
  motores e confirma a recusa de um Split sem Merge na ponte nativa.

Passaram 63/63 em Release, TSan e ASan + UBSan, 7/7 C++/WASM, 34/34 Node
e 37/37 com `IBIFX_NATIVE_ENGINE`. O build web passou com o aviso de
tamanho do pacote. O Emscripten 7.0.3 emitiu o aviso de Binaryen 134 em vez
de 133, como nas fases anteriores. O WASM validado está em
`build-wasm-stereo/web`, idêntico ao de `apps/web/public/audio`.

As fontes temporárias do NAM Core usadas antes tinham sido apagadas. Por
isso, a validação nativa do marco 6 rodou sem os modelos de exemplo. O
CMake de `build-rt` passou a baixar o commit fixado para `build-rt/_deps`.
TSan, ASan + UBSan e o build WASM usam essa cópia. Todas as suítes acima
foram repetidas com os modelos presentes.

O bypass de um caminho silencia sem rampa, como no desktop. Faltam a escuta
em fones e monitores, a conferência de correlação com sinal real e os
controles de rotas no React. O próximo marco do plano são as rotas no React
sobre o motor estéreo.

## 22/12/2026 · Marco 8 do plano local, rotas no React

A cadeia React passou a montar caminhos paralelos sobre o motor estéreo,
com as regras de edição do desktop.

- `apps/web/src/audio/routes.ts` reúne a lógica pura. Split entra com um
  Caminho mudo e o Merge, nunca dentro de outro trecho. Um trecho aceita no
  máximo três caminhos. Um equipamento que cai num caminho vazio e mudo liga
  esse caminho. Remover o Split leva o trecho, remover um Caminho leva a
  via, e o Merge fica. Marcadores não se movem, e um movimento que geraria
  estrutura inválida é descartado. `routeError` espelha
  `RigBindings::validateRoutes` com as mesmas mensagens.
- `contract.ts` recusa estrutura inválida antes de abrir o dispositivo.
- `gear/chainLayout.ts` empilha os caminhos e calcula um ponto por índice
  de inserção. `ChainCanvas` solta e move pelo ponto mais próximo, em vez
  da coordenada x, e ganhou o botão **Split**. As ligações do Split descem
  até o marcador de cada caminho.
- `gear/RouteEditor.tsx` é o mixer do trecho, com Level, Pan, Ø, Mudo,
  restauração, novo caminho e remoção do trecho. `GearBrowser` abre o mixer
  quando uma rota é selecionada. `catalog.ts` lê do motor os controles das rotas.
- `web-chain.test.mjs` cobre inserção, despertar do caminho, limite,
  remoção, movimento e layout. `web-wasm.test.mjs` compara a regra da UI
  com o núcleo em 600 cadeias aleatórias e monta no WASM o resultado de 40
  sequências aleatórias de edição.

Passaram 45/45 testes Node com `IBIFX_NATIVE_ENGINE`, ou 42 sem ele, além do
typecheck, do build web e do `native_engine_contract`. O WASM e o núcleo C++
não mudaram neste marco. No Chrome, com o servidor de desenvolvimento,
conferimos a inserção do Split, as vias empilhadas, o arraste de um amp
da biblioteca para o Caminho B mudo, que o religou, o Merge fixo, o mudo
pelo mixer e a remoção do trecho. Não houve erros no console. O áudio não foi
iniciado nessa conferência, porque a sessão exige permissão do microfone.

Faltam o solo por caminho, a escuta com guitarra e o ajuste fino do
enquadramento, que encosta os cards nas bordas do painel. O próximo marco
do plano são presets versionados com cenas e rotas.

## 22/12/2026 · Usabilidade do editor web após a fase 8

O [estudo do AmpliTube 5](usabilidade-amplitube.md) registra os fluxos
observados e as prioridades para o IbiFX. A biblioteca segue a seleção da
cadeia e pode ser explorada sem trocar o equipamento em edição. A prévia
ganhou retorno ao rig. Adicionar usa o rascunho e duplicar usa a instância
selecionada. A pedaleira identifica posição, caminho e bypass por ocorrência.
Os controles da arte mostram o valor local e aceitam arraste relativo,
ajuste fino e restauração individual. O DSP e as artes permaneceram iguais.

O Chrome foi usado com áudio desligado para conferir seleção da caixa,
busca por família, retorno da prévia, inserção com o ajuste preservado,
bypass e restauração de um único knob em dois pedais iguais. Os testes
automatizados cobrem também paginação, identificação de vias, limites do
arraste, ajuste fino e independência das cópias. Passaram os 50 testes Node
com WASM estéreo e motor nativo, o teste CTest native_engine_contract e o
build web com TypeScript. O Vite continua avisando sobre o tamanho do JS
principal. Presets versionados e cenas continuam como próximo marco.

## 22/12/2026 · Loop de efeitos do amp

Os amps com potência ganharam o loop de efeitos (FX Send/Return). Os
efeitos do loop tocam entre o pré e a potência do mesmo amp.

- `ModuleChain::pushCommandBatch` valida e enfileira vários comandos que
  o DSP aplica no mesmo bloco. O bypass de um amp com loop usa esse lote para
  desligar pré e potência juntos.
- `RigBindings` aceita a lista `loop` num item de amp. A receita é dividida
  antes da potência: antes do volume de potência e do `PowerAmp`, ou antes do
  `IronheartMaster`. Cada binding guarda uma ou duas faixas de módulos. O
  catálogo exporta `loop` e `loopable`. Amp sem potência, efeito proibido,
  loop aninhado, arquivo no loop e loop que não é lista são recusados com
  mensagens próprias. O limite de 16 e a unicidade das identidades contam os
  efeitos do loop.
- Na web, `rig.ts` ganhou `loop` e funções para percorrer o rig nos dois
  níveis. `routes.ts` insere, move e remove dentro e fora do loop, com as
  regras do catálogo. `chainLayout.ts` desenha o loop na linha do amp, com
  moldura, volta para a potência e a aba **＋ LOOP** nos loops vazios.
  `ChainCanvas`, `GearBrowser`, a pedaleira e o mixer de rotas reconhecem os
  efeitos do loop. `contract.ts`, `engine.ts` e `native.ts` validam o loop e
  o enviam sem arquivos.

Testes novos: `test_module_chain` cobre o lote de comandos. Os testes Node
cobrem os sinais do catálogo, a diferença audível entre delay antes do amp,
no loop e depois do amp, o bypass de efeito e de amp, as recusas,
a edição, o layout, 40 sequências aleatórias de edição com loops montadas
no WASM e a paridade web e nativo do estado com loop. Passaram 63/63 no
CTest Release, TSan e ASan+UBSan, 7/7 no WASM, 61/61 testes Node com
`IBIFX_NATIVE_ENGINE` (58 sem ele), o typecheck e o build web. No Chrome,
com o servidor de desenvolvimento, confirmamos que um efeito solto na aba
**＋ LOOP** entra no loop. Também conferimos as ligações amp → efeito →
potência → gabinete, a posição `01.1 · Loop`, o gabinete solto perto do
loop caindo na cadeia principal e a remoção do efeito, que devolve a
seleção ao amp. O console não mostrou erros. A captura de tela do Chrome
travou, então a conferência foi feita pelo DOM. O áudio não foi iniciado,
porque a sessão exige permissão do microfone.

Ainda faltam a escuta com guitarra, um nível de send/return e a mistura em
paralelo no loop. O desktop ainda não mostra o loop: lá, o mesmo efeito vem
da divisão manual Ironheart Preamp → efeitos → Ironheart Master.


## 22/12/2026 · Marco 9 do plano local, presets versionados

Os presets ganharam versão, loop de efeitos e caminhos portáteis. A web abre
e salva o mesmo arquivo do desktop, com cenas.

- `Serialization` grava `format 2` e lê arquivos sem a linha como formato 1.
  Só o formato 1 passa pelas migrações de equipamentos. Formato repetido,
  inválido ou mais novo que o do IbiFX é recusado. A linha `item` aceita
  `loop N`, validado contra os itens seguintes e sem aninhamento.
- `PresetManager::save` grava IR e NAM relativos à pasta mais próxima que
  contém o preset e o arquivo, excluindo a raiz do disco. A leitura continua
  procurando a partir da pasta do preset.
- `Preset::apply` aceita uma lista de ausentes. Com ela, um IR ou NAM que não
  existe é anotado, e o `Cabinet` ou o `NamModel` passa o sinal direto,
  guardando o caminho pedido. `RigTransition` devolve a lista, e o status do
  desktop mostra os nomes. Arquivo existente e inválido continua sendo erro.
  O CLAP continua estrito.
- `apps/engine/RigAssembly` reúne a montagem de itens compartilhada.
  `RigBindings` aceita `outputDb` e cenas na partida e exporta `scenes`.
  `PresetBridge` converte entre preset e rig, com notas para capturas de
  itens desconhecidos e erros para módulos sem equivalente. O alvo
  `ibifx_presets` compila o conversor para a thread principal.
- No React, a barra de presets abre, salva e opera as quatro cenas. Arquivos
  pedidos pelo preset aparecem no campo do equipamento. Equipamentos sem
  arte usam o nome do motor e um editor simples de parâmetros.

Testes novos: `test_preset` cobre versões, loop e caminhos relativos.
`test_rig_transition` cobre arquivos ausentes em passagem direta.
`test_preset_bridge` faz a ida e volta do preset de fábrica 07, de um rig
com loop, de presets do desktop e de cenas pelo motor. Os testes Node cobrem
o conversor, a partida com saída e cenas e a paridade das cenas entre web e
nativo. Passaram 64/64 no CTest Release, TSan e ASan+UBSan, 7/7 no WASM,
69/69 testes Node com `IBIFX_NATIVE_ENGINE` (66 sem ele), o typecheck e o
build web. No Chrome, o Quatro Cenas abriu com suas cenas, o Hall Reverb
apareceu com nome e editor, e **Salvar** gerou `format 2` com o valor
editado. O console ficou sem erros. O áudio não foi iniciado.

Os presets de fábrica não foram regenerados e seguem no formato 1. O desktop
mostra presets com loop como lista de módulos. A barra de presets some
abaixo de 760 px. Ainda faltam o navegador por tags e a escuta com guitarra.

## 22/12/2026 · Marco 10 do plano local, NAM com diagnóstico por modelo

Os arquivos `.nam` passam por uma validação própria antes do core. Taxas
diferentes são convertidas, e cada modelo tem um diagnóstico com o custo
medido. Veja [Modelos NAM](nam.md).

- A sondagem com ASan achou falhas no core com arquivos malformados. Com
  pesos a menos, ele lê fora do vetor. Pesos a mais disparam um `assert` no
  LSTM. Uma config vazia ou um submodelo sem `version` cai no `assert` do
  nlohmann. Uma dimensão gigante pede uma alocação que derruba o processo.
- `src/NamFile` confere tipos, versão, taxa, dimensões, campo receptivo e a
  contagem exata de pesos de WaveNet, LSTM e ConvNet, com recursão em
  contêineres, sequências e `condition_dsp`. `src/JsonAssert.h` entra em
  todo arquivo e transforma o `assert` do nlohmann em exceção.
- `src/StreamResampler` faz a conversão em fluxo com razão racional exata.
  `RateAdapter` roda o modelo na taxa dele, com atraso fixo e declarado.
  `NamModel::UnsupportedRate` deixou de existir. `NamModel` também limita
  a saída bruta a ±16 e conta as correções.
- `src/NamDiagnostics` mede o custo numa instância própria. O relatório
  aparece em `ibifx --nam-info`, no painel NAM do desktop, em segundo
  plano, e na faixa do arquivo na web, via `ibifx_nam_report` no módulo
  da interface.

Testes novos: `test_stream_resampler` cobre ida e volta em quatro pares de
taxas, impulso, DC, aliasing e taxas recusadas. `test_nam_model` cobre a
igualdade com o core oficial em todos os modelos de exemplo e a comparação
de harmônicos a 44,1 kHz contra o core a 48 kHz. Também cobre 30 arquivos
inválidos, a saída limitada e o diagnóstico. Os testes Node cobrem o
diagnóstico web e o worklet com conversão. Passaram 65/65 no CTest Release,
TSan e ASan+UBSan, 7/7 no WASM, 71/71 testes Node com
`IBIFX_NATIVE_ENGINE` (68 sem ele), o typecheck e o build web. No Chrome,
um LSTM de 44,1 kHz mostrou o selo e o relatório com a conversão. Um
arquivo com pesos a menos apareceu como **Modelo inválido**, com o motivo.
O console ficou sem erros. O painel ImGui não foi inspecionado na tela, e
o áudio não foi ligado.

Ficam pendentes a escolha do tamanho menor de um contêiner, a normalização
pelo loudness, a calibração da entrada em dBu e a escuta com guitarra.

## 22/12/2026 · Marco 11 do plano local, oversampling por módulo com medição

Cada módulo com curva sobreamostrada escolhe 1×, 2×, 4× ou 8×. O padrão
continua 4×, idêntico bit a bit à versão anterior. Veja
[Oversampling](oversampling.md).

- `src/Oversampler` escolhe o fator em tempo de execução, com um laço
  compilado por modo. O FIR tem 32 × F coeficientes, então o atraso fica
  em 31 amostras em qualquer modo ligado.
- `src/OversampledModule.h` concentra o atraso, o fator e a troca nos 16
  módulos que tinham um `Oversampler`. O `IronheartMaster` expõe o da seção
  de potência. Os filtros internos usam a taxa do fator escolhido.
  `setOversampling(bool)` deu lugar a `AudioModule::setOversampling(int)`.
- O preset passou ao formato 3, com a linha `oversampling N` no módulo.
  `capture`, `apply` e `cloneModule` levam o fator. O item da web ganhou
  `oversampling`, que vale para os módulos do equipamento. O catálogo
  exportado marca os 22 equipamentos que aceitam o modo.
- A web ganhou o seletor **OS** na barra do equipamento, com o áudio
  parado. O desktop ganhou o combo **Oversampling** no painel, que
  reconstrói o rig com crossfade e avisa sobre 8× acima de 48 kHz.
- `tools/oversampling_audit.cpp` mede aliasing, resposta, atraso e custo
  de cada modo. O [CSV](oversampling.csv) cobre 44,1, 48 e 96 kHz.

Na medição, o atraso medido ficou a até 1,2 amostra do declarado. Nos
amps, 4× já chega ao piso de cada modelo. Nos drives e fuzz, 8× tira mais
10 a 30 dB de aliasing. O custo dobra a cada passo. A 96 kHz, o Ironheart
120 em 8× usa 102% do prazo do bloco.

Validação: `test_oversampler` cobre os quatro modos e os 17 tipos de
módulo com curva. `test_preset` cobre o arquivo, e `web-presets.test.mjs`
o motor WASM e a ponte de presets. Uma comparação fora da suíte confirmou
o 4× igual ao anterior em 200 mil amostras. Passaram 65/65 no CTest
Release, ASan+UBSan e TSan, 7/7 no WASM, 72/72 testes Node com
`IBIFX_NATIVE_ENGINE` (69 sem ele), o typecheck e o build web. No Chrome,
o seletor apareceu no Brit 800, trocou para 8× e não apareceu no
gabinete, sem erros no console. O combo do desktop não foi inspecionado na
tela, e nenhum modo foi escutado.

Ficam pendentes o padrão por equipamento, o modo na CLI e a escuta.

## 22/12/2026 · Marco 12 do plano local, compensação de latência por caminho

A cadeia agora alinha o que tem latência declarada. Veja
[Compensação de latência](latency-compensation.md).

- `src/FixedDelay.h` é um atraso inteiro em anel. A `ModuleChain` usa um
  por via paralela e um por canal em cada módulo com latência.
- Cada via de um trecho Split/Merge recebe o atraso que falta para a mais
  longa. O alinhamento é recalculado no domínio de controle.
- Um módulo em bypass solta o seco com o atraso do módulo, inclusive na
  rampa suave. A latência da cadeia fica constante com bypass, mute e solo.
  Com o Brit 800 em bypass, a cadeia declarava 0 e agora declara 62.
- Só a latência declarada entra. Tempo de voo da IR, ecos e reverberação
  ficam como estão.
- O plugin CLAP passou a informar a latência ao DAW (`CLAP_EXT_LATENCY`).

Validação: o novo `test_latency_alignment` confere com impulsos as vias,
o atraso acústico, os trechos sem Merge, bypass, mute, a rampa suave sem
queda, o estéreo depois do Merge e um Brit 800 contra uma via limpa. Com o
alinhamento desligado, esses testes falham. `test_live_engine`,
`test_amp_models`, `engine-contract.test.mjs` e `web-wasm.test.mjs` foram
ajustados para a latência constante. Passaram 66/66 no CTest Release,
ASan+UBSan e TSan, 7/7 no WASM, 72/72 testes Node com
`IBIFX_NATIVE_ENGINE` (69 sem ele), o typecheck e o build web. Um host
CLAP mínimo leu a latência dos três presets do plugin: 0, porque usam NAM
a 48 kHz e gabinete. Nada foi escutado.

Fica pendente alinhar a troca de rig com crossfade quando os dois rigs têm
latências diferentes.

## 22/12/2026 · Marco 13 do plano local, gabinetes com dois microfones

Um gabinete soma uma segunda IR, o mic B. Veja
[Gabinete com dois microfones](dual-mic-cabinet.md).

- O `Cabinet` ganhou `loadSecondImpulseResponseFile` e três controles: Mic B
  (mistura), Atraso B (±1 ms, por `src/FractionalDelay.h`) e Fase B. Os
  três têm rampa. Sem mic B, nada muda e o custo é o de antes.
- `src/MicBlend.h` mede a mistura: perda por terço de oitava contra a soma
  em fase, correlação e o atraso e a polaridade que alinham os dois.
  `ibifx_mic_blend_audit` mede os pares de uma pasta de gabinete.
- O preset passou ao formato 4, com a linha `ir2`. Cenas salvas antes de um
  módulo ganhar parâmetros passam a receber o valor do preset
  (`preset::completeScenes`); sem isso, os presets com cenas deixavam de
  abrir.
- O desktop ganhou o combo **Mic B**, a medida de fase e o botão
  **Alinhar**. A web ganhou **Carregar mic B**; os controles B aparecem com
  o arquivo, e o preset guarda o nome dele.

Com o pacote JCM800 da Tone Factor, os três pares perdem no máximo 1,5 dB
numa banda e já vêm alinhados. Por isso o botão Alinhar só aparece quando a
correlação sobe pelo menos 0,02.

Validação: o novo `test_dual_mic_cabinet` cobre a mistura, o cancelamento
do par invertido, o alinhamento de um mic mais longe, a banda do pente, a
rampa sem estalo (o teste falha sem ela), o preset e as cenas antigas.
`test_gear_library`, `test_preset`, `test_preset_bridge`,
`web-wasm.test.mjs` e `web-presets.test.mjs` foram ajustados ou ganharam
casos. Passaram 67/67 no CTest Release, ASan+UBSan e TSan, 7/7 no WASM,
74/74 testes Node com `IBIFX_NATIVE_ENGINE` (71 sem ele), o typecheck e o
build web. No Chrome, o gabinete mostrou **Carregar mic B** e só o Mix no
painel, sem erros no console; um arquivo de mic B não foi carregado pela
tela. O painel do desktop não foi inspecionado na tela, e nada foi
escutado.

Ficam pendentes a medida de fase na web, um par de IRs de fábrica e a
escuta.

## 22/12/2026 · Marco 16 do plano local, distribuição web e integração desktop

A web e o motor nativo agora provam que vêm do mesmo build e que soam
iguais. Veja [Distribuição web](web-distribution.md). O ImGui não foi
substituído; a [matriz de paridade](interface-desktop.md#paridade-antes-de-substituir-o-imgui)
lista o que a interface React ainda não tem.

- `RigBindings::buildInfo()` dá a identidade: versão do projeto, formato de
  preset e hash do catálogo. O WASM exporta `_ibifx_build_info`; o nativo
  responde a `info`.
- `prepare:audio` grava `build-manifest.json` com a identidade e o sha256
  dos arquivos de áudio. O worklet e o `NativeAudioEngine` recusam um motor
  de outro build com uma mensagem para o usuário.
- `LiveEngine` ganhou `prepareOffline` e `renderOffline`; o
  `ibifx_native_engine --offline` processa áudio pelo pedido `render`. A
  ponte nativa passou a validar também o caminho do mic B.
- `tests/engine-parity.test.mjs` toca cinco rigs nos dois motores. O pior
  erro ficou em −93,8 dB do RMS; o limite é −80 dB.
- `npm run verify:dist` confere o pacote: arquivos, hashes, identidade, um
  render de teste, caminhos locais vazados e orçamento de tamanho.
- `.github/workflows/build-web.yml` compila o WASM e o nativo, roda os
  testes com paridade, gera e confere o `dist` e o publica como artefato.
- `web-presets.test.mjs` e `test_preset_bridge` liam um preset pessoal de
  `presets/`, ignorado pelo git; o preset passou para dentro dos testes.

Validação: 67/67 no CTest Release, ASan+UBSan e TSan, 7/7 no WASM, 76/76
testes Node com `IBIFX_NATIVE_ENGINE` (72 sem ele), typecheck, build e
`verify:dist`. A sequência do workflow rodou numa cópia limpa, só com os
arquivos versionados ou novos, e passou. As mutações foram pegas: 0,1 dB a
mais no nativo derrubou a paridade; um `dist` adulterado fez o verificador
falhar com quatro erros. O workflow ainda não rodou no GitHub, e o motor
nativo não foi compilado em Linux.

## 22/12/2026 · IbiFX Studio, a interface React como app nativo

A tela React passou a abrir numa janela nativa, com o áudio em C++. Veja
[IbiFX Studio](studio.md).

- O protocolo do `ibifx_native_engine` saiu para `apps/engine/NativeHost`
  (biblioteca `ibifx_native_host`). O executável de linha de comando e o
  Studio usam o mesmo código.
- `ibifx_studio` gera `IbiFX Studio.app`: WebView do sistema via choc
  (ISC, fixada por commit), página servida da memória, navegação externa
  bloqueada, permissão de microfone no `Info.plist`. O build copia o `dist`
  e as IRs de fábrica para dentro do pacote.
- `src/audio/desktop.ts` liga a página ao host; `main.tsx` usa o motor nativo
  dentro do Studio e o WASM no navegador. Arquivos NAM e IR escolhidos na
  tela vão para o cache do usuário.
- `apps/engine/stdio.mjs` agora mata um motor que não sai em 5 s. Numa
  rodada completa, o teste de paridade travou no quarto rig e segurou a
  suíte por 13 minutos. A causa não apareceu: o mesmo teste passou em 43
  rodadas depois, 40 delas em paralelo. Com a mudança, um travamento desses
  falha em segundos em vez de prender o CI.

Validação: 67/67 no CTest Release, ASan+UBSan e TSan; 80/80 testes Node com
`IBIFX_NATIVE_ENGINE` (75 sem ele, mais 1 pulado); typecheck, build e
`verify:dist`. A janela abriu com a tela inteira e, pelo **Iniciar áudio**,
montou o rig no motor nativo a 48 kHz. Ainda não foi escutado, nem
compilado no Windows.

## Ferramentas e usabilidade no Studio (22/12/2026)

- O Studio ganhou o que só o ImGui tinha: afinador, metrônomo com tap,
  Prática (faixa .wav, trecho A–B, loop de DI, captador), gravação de take
  e de sessão em `~/Music/IbiFX`, solo por caminho, custo por módulo e
  troca de cena por MIDI (CoreMIDI). Tudo pelo `NativeHost`.
- Trocar a cadeia com o áudio ligado remonta o rig na mesma sessão
  (`rebuild`); uma cadeia inválida devolve o erro e mantém a anterior.
- A cadeia saiu do React Flow: é um quadro fixo como no AmpliTube, com uma
  cor por caminho, arrasto próprio e sem seleção de texto. O pacote ficou
  sem `@xyflow/react` e as dependências dele.
- Navegador de presets (busca, favoritos, recentes, filtro por timbre,
  aviso de alterações não salvas) e modo **Ao vivo** (cenas grandes e
  pedais). Depois de uma cena, a tela lê do motor valores e bypass.
- Letras maiores em toda a interface.

Validação: 67/67 no CTest Release, ASan+UBSan e TSan; 86/86 testes Node com
`IBIFX_NATIVE_ENGINE` (81 sem ele, mais 1 pulado); typecheck, build e
`verify:dist`. A tela foi conferida no navegador, ligada ao motor nativo em
modo silencioso, e no Studio. Ainda falta tocar com guitarra de verdade.

## 22/12/2026 · Marco 14 do plano local, transposição

- `src/PitchShifter.h/.cpp`: duas cabeças de leitura num atraso que varre
  20 ms, com troca sen²/cos² e salto alinhado por correlação (até 4 ms).
  Funciona com acordes. Latência declarada de 14,1 ms, igual em qualquer
  ajuste; com 0 semitons é um atraso fixo.
- Receitas `stomp.transpose` (Transpositor, −1, mix 1) e
  `stomp.octave-down` (Oitava Abaixo, −12, mix 0,5).
- O catálogo do motor agora exporta categoria, família e descrição. A
  biblioteca da tela mostra os efeitos sem arte como cards de texto: os
  dois novos e também delays, reverbs, EQs e o limitador, que antes só
  chegavam por preset.
- Detalhes, medições e o que se ouve: [Transposição](transposicao.md).

Validação: 68/68 no CTest Release, ASan+UBSan e TSan; 7/7 WASM; 87/87
testes Node com `IBIFX_NATIVE_ENGINE` (82 sem ele, mais 1 pulado), com o
rig de transposição no teste de paridade (−111 dB); typecheck, build e
`verify:dist`. Ainda não foi escutado com guitarra.

## 22/12/2026 · Marco 15 do plano local, efeitos estéreo, e cores da marca

- `src/StereoEffects.h/.cpp`: Stereo Chorus (LFOs opostos), Ping-Pong Delay
  (ecos alternados) e Stereo Hall (caudas com comprimentos diferentes). A
  largura vem só de diferenças de tempo, nunca de fase invertida, então a
  soma mono não cancela.
- `AudioModule` ganhou `isStereo()` e `processStereo()`. Fora de um caminho
  paralelo, um efeito estéreo abre L e R na cadeia, como o Merge; dentro de
  um caminho, usa a versão mono.
- Receitas `rack.stereo-chorus`, `rack.ping-pong` e `rack.stereo-hall`. O
  catálogo exporta `stereo`, e a biblioteca mostra a etiqueta L·R.
- Interface React com as cores da marca: carvão, marfim, cinza quente e
  dourado vintage, rótulos em pílula na Unbounded e as quatro listras ao lado
  do logo. Ver [identidade visual](identidade-visual.md).
- Detalhes e medições: [Efeitos estéreo](efeitos-estereo.md).

Validação: 69/69 no CTest Release, ASan+UBSan e TSan; 7/7 WASM; 87/87
testes Node com `IBIFX_NATIVE_ENGINE` (82 sem ele, mais 1 pulado), com o
rig estéreo no teste de paridade (−112 dB); typecheck, build e
`verify:dist`. Conferido no navegador ligado ao motor nativo. Ainda não foi
escutado com guitarra.

## 22/12/2026 · Merge do main no branch

O main trouxe grupos de pedais (A/B/C), o Green Screamer unificado, novos
modelos de chorus, eco, molas, Orange Squeeze e Iron Clamp. A linha `item`
dos presets agora aceita os dois extras: `item <id> <n> [loop N] [grupos]`.
O Orange Squeeze usa o fator do oversampler novo e declara a latência dele.
O preset Quatro Cenas virou `08-quatro-cenas` (o main criou outro `07`) e
passou para a receita nova do Green Screamer, no formato 4.

Validação: 69/69 no CTest Release, ASan+UBSan e TSan; 7/7 WASM; 87/87
testes Node com `IBIFX_NATIVE_ENGINE` (82 sem ele, mais 1 pulado);
typecheck, build e `verify:dist`.

## 23/12/2026 · Série 03, modo 3D e zoom do painel

- Arte da Série 03 (`assets/gear/serie-03`): os 14 equipamentos que eram
  cards de texto (Transpositor, Oitava Abaixo, delays e reverbs de rack, os
  três estéreo, Tape Finish, Output Limiter, High Pass e Tone Stack), com
  PNGs, GLBs e a cena Blender. Os racks e EQs trazem um visor ao vivo: um
  worker com cópia isolada do DSP mede a resposta a cada ajuste, fora da
  thread de áudio. O ID antigo `stomp.green-screamer-808-circuit` usa a arte
  do Green Screamer e não aparece mais duplicado na biblioteca.
- Modo 3D no editor: o rig inteiro com os GLBs das três séries, knobs que
  giram e controlam o som. Ver [Modo 3D e zoom do painel](modo-3d.md).
- Zoom do painel 2D até 400 %, mirando os controles, com pinça e arrasto, e
  valores em texto embaixo de cada controle. Resolve os knobs pequenos do
  Ironheart 120.

Validação: 89/89 testes Node com `IBIFX_NATIVE_ENGINE` (inclui
`web-models`), typecheck, build e `verify:dist` (78 MB + 35 MB de modelos
3D). Conferido no Chrome: 2D com zoom e valores, 3D com o preset Quatro
Cenas, ajuste de knob, bypass pelo acionador e build de produção. O IbiFX
Studio nativo foi recompilado com o pacote novo, mas o 3D ainda não foi
aberto nele.

## 23/12/2026 · Cadeia no estilo rack de estúdio

- Amp e caixa são lugares fixos (`audio/routing.ts`). Eles não se arrastam
  e só trocam de modelo: arrastando outro da biblioteca para cima, pelas
  setas ▲▼ ao lado do nome ou pelo botão "Trocar no rig" da prévia. Trocar
  o amp troca a caixa junto enquanto ela for a do par (1×12 aberta para os
  amps limpos, 4×12 para os outros).
- Quatro roteamentos prontos na barra da cadeia: uma linha, dois amps, um
  amp em duas caixas e duas cadeias inteiras. Na linha única, as setas "→"
  antes do amp e antes da caixa dividem ali. Cada caminho nasce com cópias
  do amp e da caixa do caminho A, e um caminho novo também.
- Arrastar um pedal abre espaço ao vivo onde ele vai entrar e acende os fios
  do destino. Soltar fora da cadeia tira o pedal, e o bloco mostra
  "Remover" antes de soltar. Esc cancela.
- Tirar o Split, ou o caminho B quando só há dois, volta à linha única com
  o caminho A. Presets antigos com trechos paralelos sem amp continuam
  tocando como antes, sem ganhar amp.

Validação: 92/92 testes Node (3 novos para roteamentos, lugares fixos e
troca de modelo), typecheck, build e `verify:dist`. Conferido no Chrome:
divisão antes do amp, pedal da biblioteca no caminho B, arraste com espaço
ao vivo, remoção ao soltar fora, amp sobre amp e ▲▼.

## 23/12/2026 · Presets de fábrica novos e Studio EQ

- Studio EQ (`eq.studio`, `src/StudioEQ.*`): EQ de canal de mesa portado do
  EQ 7-Band do SoundCraft (licença MIT em `third_party/`). Low Cut, Low,
  Low Mid, Mid e High Mid com frequência e Q, High, High Cut e Level, com
  rampas de ~20 ms. Aparece na biblioteca em Rack, como card de texto.
- Os sete presets por música foram trocados por oito novos, pesquisados e
  com fontes em `presets/factory/README.md`: Texas Pride Blues, Numb Sky
  Lead, Streets Dotted Eighth, Brown Phase Rock, Puppets Thrash Rhythm, Teen
  Spirit Grunge, Sandman Dual Amp (dois amps em paralelo) e Gravity Smooth
  Clean. Todos terminam com Studio EQ e Output Limiter. O Quatro Cenas fica.
- O gerador confere cada parâmetro contra o módulo real e iguala o volume
  dos oito pelo Output do amp.

Validação: `test_studio_eq` novo, 70/70 no CTest (com `factory_presets`
atualizado), 92/92 testes Node com o WASM recompilado.

## 23/12/2026 · Pós-produção do SoundCraft: medidor, gráfico do EQ e dinâmica

- `OutputAnalyzer` (`src/OutputAnalyzer.*`), portado do medidor do
  SoundCraft: loudness BS.1770 (Momentary, Short-term e Integrated em LUFS,
  com gate), true peak com interpolação 4x e espectro em 60 bandas de 1/6
  de oitava. Roda na saída do app (LiveEngine) e do navegador (WASM).
  O rodapé mostra Short-term, Integrated e true peak; clicar zera.
- Gráfico do Studio EQ: curva calculada na tela com as mesmas fórmulas do
  motor e o espectro ao vivo por baixo. Os pontos arrastam frequência e
  ganho; a roda do mouse e Alt+setas mudam o Q; setas no teclado também.
- Studio Compressor (`rack.studio-compressor`) e Maximizer
  (`rack.maximizer`), em `src/StudioDynamics.*`, portados da dinâmica do
  SoundCraft: detecção estéreo ligada, compressão paralela e limitador
  com 1,5 ms de antecipação.
- Os oito presets agora terminam com Studio EQ → Studio Compressor →
  Maximizer e saem todos em -18 LUFS.

Validação: `test_studio_dynamics` novo (compressor, maximizer, LUFS, true
peak e espectro), 71/71 no CTest, 94/94 testes Node (curva da tela contra o
som do WASM, medidor no WASM e no contrato nativo), typecheck, build e
`verify:dist`. No Chrome: gráfico, arraste do Mid e os editores novos, sem
erros no console. O espectro e o LUFS com áudio ao vivo não foram vistos no
navegador (pede microfone); estão cobertos pelos testes.

## 23/12/2026 · Série 04: arte dos racks de pós-produção

- `assets/gear/serie-04/`: Studio EQ (3U), Studio Compressor e Maximizer
  (1U, L·R), com PNGs, GLBs, catálogo e a cena Blender. A base do
  compressor sem ponteiro e o ponteiro em SVG vieram dos extras do pacote.
- O gráfico do Studio EQ (curva arrastável e espectro ao vivo) passou a ser
  desenhado no visor da arte (`screen`), sobre a grade pintada nela.
- O ponteiro do VU do compressor e a barra de redução do Maximizer andam
  com a redução de ganho real do motor: `takeGainReductionDb()` guarda o
  maior valor entre duas leituras, e os medidores (`meters`) trazem
  `reduction` por item, no app e no WASM. O visor de saída do Maximizer
  mostra o LUFS de curto prazo e o true peak.
- 3D: os GLBs entram no palco como os da Série 03; os visores ficam
  apagados no 3D por enquanto.

Validação: 71/71 no CTest, 95/95 testes Node (vínculos da arte com o motor,
redução de ganho no WASM e raízes dos GLBs), typecheck, build e
`verify:dist`. No Chrome: EQ com gráfico no visor e arraste girando os
knobs da arte, ponteiro do compressor e barra/visor do Maximizer com
leituras simuladas, 3D com os três racks, sem erros no console.

## 23/12/2026 · Arte da Série 05 integrada

- Pacote `ibiFX-Serie-05.zip` copiado para `assets/gear/serie-05/`. O validador do pacote passou contra `docs/pedido-serie-05/motor-serie-05.json`: 8 equipamentos, 64 controles (54 knobs, 10 chaves).
- Chime 30, Saturator, Bit Crusher, Ring Modulator, Plate Reverb, Auto Pan, Frequency Shifter e Channel Strip saem dos cards de texto e ganham painel 2D e modelo 3D.
- Ajustes do `serie-05-react.patch` aplicados à mão:
  - registro da série no catálogo;
  - seletores com uma imagem por posição (3, 4 e 7 posições);
  - o ponteiro do Channel Strip usa o mesmo medidor do Studio Compressor.
- A arte da série imprime o nome embaixo do knob: nela a etiqueta de valor fica em cima (`chipAbove`). As alavancas Off/On não têm etiqueta.
- Pacote web: o `preview.png` só entra na Série 02, a única que o usa como miniatura (−24 MB). O orçamento dos modelos 3D subiu de 48 para 72 MB.

Validação: 76/76 no CTest, 97/97 testes Node (novo: a arte da Série 05 cobre cada controle do motor e o Channel Strip mede a redução), `verify:dist` com 92,4 MB + 61,1 MB de modelos. No Chrome, os oito em 2D, o Channel Strip em 3D, chaves avançando e nenhum erro no console.

## 23/12/2026 · Série 05: mais do SoundCraft, prática e Chime 30

- Módulos novos portados do SoundCraft (MIT):
  - `PlateReverb` (rede de 8 linhas da variante Plate);
  - `Saturator` e `BitCrusher` (`HarmonicEffects.h`);
  - `RingModulator` (`ModulationEffects.h`);
  - `FrequencyShifter` (estéreo);
  - `AutoPan` (estéreo);
  - `ChannelStrip` (gate, compressor, EQ de 4 bandas; publica a redução de ganho).
- Na biblioteca:
  - entram como `stomp.saturator`, `stomp.bit-crusher`, `stomp.ring-modulator`, `rack.plate-reverb`, `rack.auto-pan`, `rack.frequency-shifter` e `rack.channel-strip`;
  - as chaves nomeadas vêm de `nameChoices()`;
  - o Auto Pan esconde os controles de disparo.
- Amp `amp.chime-30`:
  - nova rede `AmpToneNetwork::TopBoost`, a FMV sem Middle com 10k fixos, com os valores mais citados (R 100k, 50 pF, 2 × 22 nF, pots 1M log);
  - os desenhos de fábrica variam, então é uma aproximação;
  - EL84 sem realimentação, sem Presence; o Cut do original virou um High Cut depois da potência;
  - o Streets Dotted Eighth passou a usar ele;
  - amps sem arte agora aparecem na biblioteca e trocam o amp do rig ao clicar.
- Prática (motor do app):
  - **velocidade da faixa** de 50 % a 125 % sem mudar o tom: WSOLA do SoundCraft em `TimeStretch.h`; o cálculo roda com o som ligado e o dispositivo só reinicia para a troca; posição e trecho A–B são reescalados;
  - **bateria de estudo**: `DrumMachine`, kit sintetizado do drums.rs, com seis grooves (Rock, Pop, Blues shuffle, Funk, Metal, Balada) no tempo do metrônomo.
- Gravações em 16 bits com **dither TPDF** (`wav::write(..., true)` no Recorder).
- O afinador já usava YIN; nada mudou nele.
- 3D: as telas da Série 04 desenham ao vivo (`three/displays.ts`): a curva e o espectro do EQ, a barra e o LUFS do Maximizer, e o ponteiro do compressor gira com a redução real.
- Arte pedida em `docs/assets-serie-05.md`.
- **Timbre do microfone** no gabinete: IR só do microfone (como as da MicIRP), em série depois da caixa.
  - `Cabinet::loadMicImpulseResponseFile`: a IR é aparada no que tem energia (até 50 ms), convolvida uma vez com a do mic A e a do mic B e normalizada de novo; o áudio não ganha custo.
  - Preset nativo com a linha `irmic`; no app, `micColorPath`/`micColorName` e o botão "Timbre do mic" abaixo do mic B.

Validação: 76/76 no CTest (testes novos de plate, harmônicos, efeitos criativos, channel strip, bateria, velocidade, dither, timbre do microfone e o Top Boost no teste dos amps), 96/96 testes Node (bateria e velocidade pelo motor nativo; timbre do microfone pelo WASM). No Chrome:
- os cards novos na biblioteca;
- o Chime 30 trocando o amp e puxando a caixa aberta;
- a lista de presets mostrando "Chime 30 · Limpo";
- os visores 3D com leituras simuladas;
- nenhum erro no console.

## 28/12/2026 · Sag e Gain dos amps

- **Sag:** a queda da fonte agora vem da saída da potência e tira volume da sustentação, em vez de somar drive. Cada amp tem queda, tempo e carga próprios (`sagLoad`, `sagTime`).
- **Gain:** potenciômetro logarítmico entre o primeiro e o segundo estágio. A chave do painel passou de `drive` para `gain`; a arte continua ligada por `visual-bindings.json`.
- **Presets:** formato 5, com conversão dos anteriores (cenas, loop e rig antigo). Os oito de fábrica gerados foram refeitos em -18 LUFS.
- O timbre de fábrica mudou no máximo 0,23 dB. Fontes, valores e confiança em [Sag e Gain](sag-e-gain.md).

Validação: 76/76 no CTest, 93 testes Node (92 na rodada comum e o de paridade com o motor nativo) e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Pré próprio no Brit Plexi e no Brit 800

- Novo `BritPreamp`, com os estágios do 1959 e do 2203: bright no Gain, cold clipper no 800, corrente de grade e seguidor de cátodo. Valores, fontes e escolhas em [Pré do Plexi e do 800](pre-plexi-800.md).
- Os presets antigos dos dois amps são convertidos ao abrir. Brown Phase Rock e Sandman Dual Amp foram refeitos.
- A distância média de timbre entre os sete amps com EQ separado subiu de 4,8 para cerca de 7 dB no ajuste de fábrica.
- Custo igual ao do pré anterior: cerca de 1,6% de um núcleo.

Validação: 77/77 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste do pré e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Pré próprio no Brit 200 e no Chime 30, Bright no American Clean

- `BritPreamp` ganhou os circuitos do Major 1967 e do AC30 com Top Boost. As tensões do modelo ficaram a menos de 10% das anotadas no esquema do AC30 nas placas. Valores e fontes em [Pré do Brit 200 e do Chime 30](pre-brit200-chime30.md).
- American Clean com chave Bright no painel, ligada por padrão. Presets antigos abrem com ela desligada.
- High Cut do Chime 30 vai de 450 Hz a 12 kHz.
- Numb Sky Lead, Streets Dotted Eighth e Teen Spirit Grunge refeitos.

Validação: 77/77 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste do pré e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Ironheart mais leve e sem estalos em ganho alto

- O Ironheart 120 caiu de 26,9% para 11,3% de um núcleo, e o American Clean de 6,7% para 3,2% (48 kHz, 4×, blocos de 128). O circuito é o mesmo: a curva das válvulas passou para tabela, e divisões e curvas de botão deixaram de ser refeitas a cada amostra.
- Defeito corrigido: com ganho alto, o solver às vezes não aceitava corrente zero no corte da válvula e repetia a amostra anterior. Num sinal forte de teste, isso atingia 9.443 de 60 mil amostras em V2A. Agora são zero, com teste em `test_ironheart_gain_stages`.
- Conferência contra bisseção pura com a fórmula exata, em 40 trechos (três canais, ganhos, Boost, botões girando e troca de canal): diferença de até −132 dB do pico. A versão anterior chegava a −13 dB em amostras isoladas.

Validação: 77/77 no CTest, 97/97 testes Node, ASan+UBSan em cinco testes do Ironheart e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Canais do Brit Silver

- O Brit Silver ganhou a chave Channel (Lead, Rhythm e Rhythm Clip) e o Lead Master. Rhythm e Rhythm Clip seguem o esquema do 2555, no módulo novo `JubileePreamp`. Valores, fontes e medidas em [Canais do Brit Silver](canais-jubilee.md).
- O Lead começou como a receita de antes. Depois da escuta, passou ao esquema: de 0,5 a 1,1 dB da referência, contra 2,0 a 6,6. Presets antigos abrem nele, convertidos.
- `BritPreamp::commonCathode` e `BritPreamp::Stage` ficaram públicos, para o pré novo usar as mesmas curvas.

Validação: 78/78 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste do pré e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Canais em seis amps e pré próprio no Modern e no Tweed

- Chave Channel no Modern Hi-Gain (Clean, Vintage, Modern), Chime 30 (Top Boost, Normal, Brilliant), American Clean (Normal, Vibrato), Brit Plexi, Brit 200 e Tweed '59 (Both, Bright, Normal). Valores, fontes e medidas em [Canais dos amps](canais-amps.md).
- O Modern Hi-Gain saiu do `Preamp` genérico e usa o `ModernPreamp`, do esquema de três canais. A distância de timbre até a referência caiu de 5,9 para 0,8 dB no canal Modern com o Gain em 5.
- O Tweed '59 passou ao `BritPreamp`, com o circuito do 5F6-A.
- Rhythm e Rhythm Clip do Brit Silver com mais corpo: +2 dB em 120 Hz e agudo fechando em 5,5 kHz.
- Depois da segunda escuta (fim das notas rasgado): Rhythm sujando mais tarde, Modern e Vintage com menos grave antes da distorção, Modern e Clean mais baixos na entrada da potência.
- American Clean, Plexi, Brit 200, Chime 30, Brit 800 e Ironheart saem iguais, amostra por amostra, no canal de fábrica.
- Puppets Thrash Rhythm e Sandman Dual Amp refeitos com o Modern novo.

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan nos testes dos prés e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · American Clean, Brit 200 e Tweed ajustados por medição

- American Clean: Middle e Treble com curso linear. O botão agia só no fim. Bass, Middle e Treble de fábrica em 5.
- Brit 200: menos grave e mais agudo antes de distorcer, mais entrada. Gain de fábrica em 3, com a sujeira e o volume de antes.
- Tweed '59: mais médio-agudo e menos médio-grave.
- A distância de timbre até a referência caiu nos 11 sons comparados: de 2,1–7,8 dB para 0,8–2,3 dB. Tabela em [Canais dos amps](canais-amps.md).
- Presets salvos abrem idênticos, conferidos amostra por amostra nos 18 do repositório. Os de fábrica seguem com o som de antes.
- American Clean de fábrica cerca de 4 dB mais alto que antes, pelo agudo que faltava.
- Dois testes de alcance dos botões mudaram: o Middle do American é medido em 500 Hz, onde fica a cava com os botões no meio, e o Brit 200 com um tom 2,6 vezes menor.

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste dos canais e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Brit Plexi vira Brit 45, e Chime 30 ajustado

- O Brit Plexi passou ao circuito do JTM45 e se chama Brit 45. O id não mudou, e presets salvos continuam com o circuito do Plexi. Placa refeita na arte 2D e no modelo 3D.
- Chime 30: distorce mais tarde nos três canais, e o Top Boost tem o médio cavado e o agudo aberto do original.
- Distância de timbre até a referência: Brit 45 de 2,9–8,8 para 0,6–1,9 dB, e Top Boost de 2,5–3,9 para 1,3–1,4 dB. Tabela em [Canais dos amps](canais-amps.md).
- Os 18 presets do repositório saem iguais, amostra por amostra.

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste dos canais e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Carga do falante no Chime 30, e Brilliant ajustado

- O PowerAmp ganhou o parâmetro interno `load`: a curva de impedância do falante depois da distorção. Só o Chime 30 usa. Zero, o padrão, é a saída de antes.
- Brilliant: o volume passou a sentir a carga da mistura e perdeu o capacitor de brilho, que é do Top Boost. Com o Gain no máximo, a distância até a referência caiu de 4,1 para 0,9 dB.
- Top Boost e Normal usam a mesma potência e tiveram a voz refeita: ficaram entre 0,3 e 1,1 dB.
- De fábrica, 1,7 dB mais baixo que no primeiro ajuste, com o mesmo Output.
- Presets salvos com as vozes 0 e 1 continuam iguais. Os 18 do repositório saem idênticos, amostra por amostra.

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan nos testes dos canais e da potência, e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Carga do falante no Tweed '59 e no Brit 45

- Os dois ganharam a carga do falante em 0,2 (a realimentação negativa segura o resto) e uma voz nova.
- A régua do Tweed mudou: o Bassman da referência tem um Volume que o original não tem, e ele agora fica em 10. Com ele em 5, a potência da referência quase não satura, e o nosso parecia distorcer demais.
- O V2 trabalha com metade do sinal, e a potência faz mais da distorção.
- Brit 45: o brilho do Bright não sobra mais com Gain baixo, e o Normal sozinho sai uns 5 dB mais alto. O Both não tem referência.
- Distância até a referência: Tweed de 0,7–1,4 para 0,3–0,7 dB; Brit 45 de 0,5–2,8 para 0,2–1,1 dB. De fábrica, os dois ficam 0,8 dB mais altos.
- Presets salvos continuam iguais. Os 18 do repositório saem idênticos, amostra por amostra.

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste dos canais e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Segundo ajuste do Brit 200 e do American Clean

- Brit 200: voz 2, sem a carga do falante, porque a saída saturada da referência é plana. O Normal ganhou grave e agudo, e o Bright engrossa quando o Gain passa do 7.
- American Clean: carga do falante em 0,2 e um parâmetro interno novo, `voice`, no `BlackfacePreamp`, com a cava do médio mais funda.
- O botão Volume do Twin da referência só muda o nível: a comparação antiga valia. No Showman, a régua continua no 5.
- Distância até a referência: Brit 200 de 0,9–2,4 para 0,4–0,9 dB; American Clean de 1,3–2,7 para 0,9–2,2 dB. O volume de fábrica fica a menos de 0,3 dB do anterior.
- Presets salvos continuam iguais. Os 18 do repositório saem idênticos, amostra por amostra.
- Assets a gerar e adaptações possíveis em [Amps: pendências](pendencias-amps.md).

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste dos canais e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Volume dos fuzzes e voz do Black Rodent

- Round Fuzz, Green Siberian e Bakersfield Fuzz: saída 10, 12,5 e 16 dB mais alta. Antes, o Bakersfield e o Green Siberian saíam mais baixos que a guitarra sem pedal.
- Black Rodent: Distortion gradual, som mais cheio e Filter com curso linear. Com o Distortion no meio, a diferença até a referência caiu de 5,6 para 0,9 dB dentro do amp.
- Presets salvos continuam iguais. Os 18 do repositório saem idênticos, amostra por amostra.
- Números e pendências em [Revisão dos pedais](plano-revisao-pedais.md#volume-dos-fuzzes-e-voz-do-black-rodent).

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste do catálogo e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Mais sustain no Round Fuzz e no Green Siberian

- Round Fuzz: voz 2, com a entrada 5 dB mais forte.
- Green Siberian: voz 2, com até 19 dB a mais no Sustain e o grave saturando junto com o resto. A diferença até a referência, com o pedal sozinho, caiu de 2,9 para 1,0 dB no meio do curso.
- Presets salvos continuam iguais. Os 18 do repositório saem idênticos, amostra por amostra.

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan no teste do catálogo e `tsc`. Falta a audição com guitarra.

## 28/12/2026 · Noise Gate novo, Bakersfield Fuzz e Orange Turbo

- Noise Gate: voz nova, com limiar de abrir e de fechar e silêncio total na pausa. O antigo não cortava ruído de −50 dBFS no ajuste de fábrica. Threshold e Release agora usam o curso todo do botão.
- Bakersfield Fuzz: voz 2, que corta a nota fraca como a referência. A diferença caiu de até 5,5 para até 0,8 dB dentro do amp.
- Orange Turbo: o Dist cresce devagar até o meio.
- Presets salvos continuam iguais. Os 18 do repositório saem idênticos, amostra por amostra.
- Números em [Revisão dos pedais](plano-revisao-pedais.md#noise-gate) e uso em [Noise Gate](noise-gate.md).

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan nos testes do catálogo e do gate, e `tsc`. Falta a audição com guitarra.

## 29/12/2026 · Pedais de modulação pela referência

- O módulo `Chorus` ganhou a voz 1, com atraso de 1,27 a 2,80 ms. O atraso antigo, do CE-2, tirava quase 9 dB das cordas graves.
- O volume não cai mais ao ligar o pedal. A diferença de timbre até a referência caiu de 4,3 para 0,6 dB.
- Stereo Chorus: cópia de 8 a 16 ms por lado e mistura que mantém o volume. O grave voltou, e a diferença de timbre caiu de 4,4 para 0,5 dB.
- Blue Chorus: a cópia ganhou os filtros do CE-2. Entre 70 e 90 Hz, a perda caiu de 7,4 para 0,4 dB.
- Rotovibe: a voz 1 segue a referência medida, com realce de 1 a 2 kHz, prancha linear de 0,3 a 8 Hz e o volume da referência: no ajuste de fábrica, +6,8 dB ao ligar, contra −1,2 dB antes. A diferença de timbre caiu de 2,1 para 0,3 dB com Intensity no máximo.
- Orange Swirl: a voz 1 soma seco e cópia inteiros e realimenta por três estágios. O volume ao ligar passou de −3,7 para +2,7 dB, e a diferença de timbre caiu de uns 3 dB para menos de 1.
- Silver Siren: a voz 1 guarda o grave, satura a cópia e realimenta a saída inteira. Com Color no máximo, a diferença de timbre caiu de 4,2 para 0,7 dB.
- Presets salvos continuam iguais. Os 18 do repositório saem idênticos, amostra por amostra.
- Números em [Revisão dos pedais](plano-revisao-pedais.md#ensemble-chorus-com-o-atraso-do-ce-1).

Validação: 79/79 no CTest, 97/97 testes Node (com a paridade entre WASM e nativo), ASan+UBSan nos testes do chorus, dos efeitos estéreo, do Rotovibe, do phaser, do flanger e do catálogo, e `tsc`. Falta a audição com guitarra.

## 29/12/2026 · Pedais restantes ao lado da referência

- Seven Band EQ: a voz 1 soma os sinos, como na referência. A maior diferença com uma banda no máximo caiu de 4,9 para 0,5 dB. Presets salvos continuam iguais.
- Orange Squeeze: já acompanhava a referência em compressão, ataque e volta. Ficou como estava.
- Chrome Wah: a referência tem um pedal do mesmo tipo, fora dos presets de fábrica. A voz 1 segue as curvas dele: corta o que fica longe do pico, com Q de 5,9 no calcanhar a 2 na ponta. A diferença média caiu de 8,6 para 0,13 dB. Presets salvos continuam iguais.
- Analog Echo: a voz 1 usa os filtros medidos nos dois ecos analógicos da referência. As repetições ficam a até 0,1 dB dela.
- Oitava Abaixo e Transpositor: a voz 1 emenda os trechos em vez de misturar duas leituras. O tremor em oitavas quase some em notas e power chords. A latência foi de 14 para 19 ms.
- Chapel Reverb: o hall da referência é um rack mais longo e brilhante, de outro tipo. O pedal ficou como estava.
- Spring Room: o módulo de mola da referência não carrega na versão de teste. Sem comparação.
- Números em [Revisão dos pedais](plano-revisao-pedais.md#seven-band-pela-referência-medida).

Validação: 79/79 no CTest, 97/97 testes Node, ASan+UBSan nos testes do equalizador, do wah, da afinação e do catálogo, e `tsc`. Os 18 presets do repositório e os de fábrica saem idênticos. Falta a audição com guitarra.

## 29/12/2026 · Saturator e Bit Crusher

- Saturator: a voz 1 mantém o volume ao girar o Drive (antes, +20 dB com Drive 24) e não faz mais aliasing nas notas agudas.
- Bit Crusher: a voz 1 mede os bits a partir do nível da guitarra. Os ajustes de 1 a 3 bits, que quase emudeciam o som, passam a tocar.
- Ring Modulator: já fazia a mesma conta da referência. Ficou como estava.
- Presets salvos continuam iguais.
- Números em [Revisão dos pedais](plano-revisao-pedais.md#saturator-bit-crusher-e-ring-modulator).

Validação: 79/79 no CTest, 97/97 testes Node, ASan+UBSan nos testes dos efeitos harmônicos e do catálogo, e `tsc`. Os 18 presets do repositório saem idênticos, e a voz antiga dos dois pedais também. Falta a audição com guitarra.

## 29/12/2026 · Reverbs Room, Hall e Stereo Hall

- Motor novo `SpaceReverb`, estéreo, com reflexões iniciais e rede de 16 linhas. Room, Hall e Stereo Hall de fábrica passam a usá-lo.
- A cauda perdeu o som metálico: a aspereza do espectro caiu de 12 a 15 dB para uns 6 dB, o valor da referência.
- O Room agora tem cauda de sala, 1,6 s no ajuste de fábrica. Antes acabava em 0,2 s.
- Presets salvos continuam no reverb antigo, com o mesmo som. Os de fábrica também.
- Plate Reverb e Chapel Reverb já tinham cauda lisa. Ficaram como estavam.
- Números em [Revisão dos pedais](plano-revisao-pedais.md#room-hall-e-stereo-hall).

Validação: 80/80 no CTest, 97/97 testes Node, ASan+UBSan nos testes do motor novo, dos efeitos estéreo e do catálogo, e `tsc`. Os 18 presets do repositório e os 8 de fábrica gerados saem idênticos. Falta a audição com guitarra.

## 29/12/2026 · Ecos Slapback, Digital Delay e Long Echo

- Os três racks tinham o mesmo som. O módulo `Delay` ganhou uma voz para cada: fita no Slapback, cópia exata no Digital Delay e repetições filtradas no Long Echo.
- Ligar o eco quase não baixa mais a guitarra, e girar o Time não estala.
- Presets salvos continuam no eco antigo, com o mesmo som. Os de fábrica também.
- Números em [Revisão dos pedais](plano-revisao-pedais.md#slapback-digital-delay-e-long-echo).

Validação: 80/80 no CTest, 97/97 testes Node, ASan+UBSan nos testes do delay e do catálogo, e `tsc`. Os 18 presets do repositório e os 8 de fábrica gerados saem idênticos. Falta a audição com guitarra.

## 29/12/2026 · Ping-Pong, Frequency Shifter, Iron Clamp e revisão dos racks

- Ping-Pong Delay e Frequency Shifter: ligar o efeito quase não baixa mais a guitarra. Girar o Time do Ping-Pong não estala.
- Iron Clamp: o Sensitivity passa a agir nas notas tocadas. Antes, girar o botão não mudava nada.
- Studio Compressor: Makeup de fábrica em 1,5 dB, para não baixar o volume ao ligar.
- Auto Pan, Tape Finish, Channel Strip, Maximizer, Output Limiter e os EQs foram medidos e ficaram como estavam.
- Carga do falante: medida no Brit 800, no Brit Silver e no Modern. Não entra em nenhum.
- Presets salvos e de fábrica continuam com o som que tinham.
- Números em [Revisão dos pedais](plano-revisao-pedais.md#ping-pong-compressores-racks-e-eqs).

Validação: 80/80 no CTest, 97/97 testes Node, ASan+UBSan nos testes dos efeitos estéreo, dos efeitos criativos e do catálogo, e `tsc`. Os 18 presets do repositório e os 8 de fábrica gerados saem idênticos. Falta a audição com guitarra.

## 29/12/2026 · Seis caixas de fábrica com som próprio

- Brit 4×12 Closed, V30 4×12, Studio 2×12, Open 1×12 American, Chime 2×12 e Tweed 4×10. As duas que havia eram filtros quase iguais entre si.
- A distância média entre duas caixas passou de 0,6 para 3,3 dB, o valor da referência.
- Na web, cada amp puxa a caixa do seu tipo, e o rig inicial usa a Brit 4×12 Closed.
- As duas antigas continuam iguais para os presets que as usam. Os lugares de IR própria viraram "Sua IR 4×12" e "Sua IR 2×12".
- Falta a arte da Chime e da Tweed: ver [Pendências dos amps](pendencias-amps.md#caixas-de-fábrica).
- Como são feitas e as medidas: [Caixas de fábrica](caixas-de-fabrica.md).

Validação: 80/80 no CTest, 98/98 testes Node e `tsc`. Os 18 presets do repositório e os 8 de fábrica gerados saem idênticos. Falta a audição com guitarra.

## 30/12/2026 · Arte das caixas (Série 06A)

- Chime 2×12, Tweed 4×10, Brit 4×12 Closed e Open 1×12 American têm o desenho e o modelo 3D delas. As duas "Sua IR" ganharam placa própria.
- No 3D, o amp apoia na tampa da caixa. Antes ele flutuava na altura da alça, também na Open 1×12 antiga.
- A Série 02 ganhou `thumb.png`. A biblioteca usava a imagem inteira de cada amp como miniatura, 14 MB ao todo.
- O pacote do site ficou com 95,3 MB, para um limite de 96 MB no `verify:dist`. A Parte B da Série 06 vai precisar de imagens mais leves ou de um limite maior.
- O som não mudou.

Validação: 84/84 no CTest e o contrato entre a web e o motor, 110/110 testes Node, `tsc` e `verify:dist`.

## 30/12/2026 · Humbucker da ponte e do braço

- Dois modos novos no Captador, para tocar com uma Strat e soar mais perto de uma Les Paul. Eles somam à conversão antiga o efeito médio da posição e das duas bobinas.
- Ajustes de Brilho e Volume no Studio, que também valem na exportação da guitarra gravada.
- Os modos antigos continuam com o mesmo som.
- Como é calculado, com as medidas e os limites: [Simulação de captadores](simulacao-de-captadores.md#posição-e-duas-bobinas).

Validação: 84/84 no CTest e o contrato entre a web e o motor, 110/110 testes Node, ASan+UBSan no teste do captador, `tsc` e `verify:dist`. Falta a audição com guitarra.

## 30/12/2026 · Preset Under Bridge Dual Amp

- Rig completo com dois amps em paralelo (Brit 200 e Brit Silver) e quatro cenas nas teclas 1 a 4: Limpo, Crunch, Solo e Fuzz.
- Afinado com frases de guitarra gravada direto: saturação, equilíbrio entre os amps, brilho, volume e soma em mono.
- `ibifx_factory_presets 10` gera só esse arquivo. Os outros presets não mudaram.
- As referências e o que foi escolha nossa: [Presets de fábrica](../presets/factory/README.md).

## 30/12/2026 · Preset Jungle Half Stack

- Dois amps de épocas diferentes, um por cena: Brit 800 na Base e no Solo, Brit Silver no Limpo e na Balada. O amp que não toca fica mudo e desligado.
- Os knobs de tom são os publicados em matérias. O resto foi afinado por medição, com frases de guitarra e o Captador em humbucker da ponte.
- Conferido: o gate não corta o fim das notas e a troca de amp não estala.

Validação dos dois presets: 84/84 no CTest e o contrato entre a web e o motor, 110/110 testes Node, `tsc`, `verify:dist` e as cenas trocadas na web. Falta a audição com guitarra.
