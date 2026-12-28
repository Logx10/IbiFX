# WebAssembly no navegador

A interface React monta uma cadeia de equipamentos, com caminhos paralelos
opcionais, usando as receitas C++ de `GearLibrary`. O AudioWorklet processa
a entrada mono e entrega L e R. O DSP não depende do React.

## Executar

Com o [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html)
ativado, compile o motor. A validação atual usou Emscripten 7.0.3.

```sh
source /caminho/para/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-wasm-release -DCMAKE_BUILD_TYPE=Release -DIBIFX_BUILD_DESKTOP=OFF
cmake --build build-wasm-release -j 6
ctest --test-dir build-wasm-release --output-on-failure
cd apps/web
npm install
npm run dev
```

O frontend requer Node.js 22.12 ou superior. Abra o endereço exibido pelo Vite
(normalmente `http://127.0.0.1:5173/`). Use fones ao monitorar a guitarra.

O SDK deve continuar ativado ao compilar; o Python antigo do sistema pode
não atender ao Emscripten. O CMake baixa a revisão fixada do NAM. Para uma
cópia local, use `-DFETCHCONTENT_SOURCE_DIR_NAM_CORE=/caminho/para/NAM`.

`prepare:audio`, executado antes de dev, build e testes, copia os recursos de
`build-wasm-release/web` e o worklet atual para `public/audio`. Também consulta
o WASM no Node para exportar `gear-catalog.json`. Outro build pode ser usado
com `IBIFX_WASM_DIR=build-wasm/web npm run dev`, relativo à raiz do repositório.
Depois de alterar C++ ou o worklet, recompile, execute prepare:audio e recarregue
a página; uma sessão existente mantém o motor com que foi iniciada.

## Montar e tocar

O rig inicial contém Brit 800 e Brit 4×12. A cadeia é:

```text
Corte de graves → ganho de entrada → equipamentos → ganho de saída → limitador
```

Os 36 equipamentos das coleções Blender podem ser arrastados da biblioteca
para a cadeia React Flow ou adicionados pelo botão +. Arrastar um item da
cadeia muda sua posição na ordem de processamento. Cada ocorrência possui
`instanceId`, valores, bypass e arquivo
independentes. Selecionar um bloco da cadeia abre o editor e revela o modelo
na página correspondente da biblioteca. Trocar de categoria ou buscar por
nome e família preserva o editor. A busca aceita `distorcao` e `4x12`.

Clicar no cartão abre uma **Prévia** fora do áudio. Use **Voltar ao rig**
para recuperar a seleção. **Adicionar ao rig** insere os ajustes da prévia.
Na cadeia, **Duplicar** copia a ocorrência selecionada para o fim do rig,
com seus parâmetros, bypass e arquivo. Em telas estreitas, o botão mostra
apenas **+**. Cada pedal tem posição, caminho e bypass na faixa inferior.

Passe o ponteiro ou use Tab para conferir o valor junto ao controle da arte.
Arraste para cima ou para a direita para aumentar, segure Shift para ajuste
fino e use duplo clique para restaurar o valor original de um knob. Veja o
[estudo de usabilidade](usabilidade-amplitube.md) para os demais fluxos.

A interface ocupa a janela inteira, sem rolagem vertical. A biblioteca fica
à direita, a cadeia abaixo do editor e os níveis na barra inferior. Use as
setas para paginar equipamentos e parâmetros. A cadeia pode ser enquadrada
ou ampliada. Selecionar um pedal mostra todos os pedais da cadeia juntos.
O botão Controles abre parâmetros adicionais sem mover as outras áreas.
IR é importada abaixo do gabinete; NAM, abaixo do amp NAM. A barra inferior
concentra IN, corte de graves e OUT. Em telas estreitas, o botão Biblioteca
abre o catálogo sobre o editor.

- Com o áudio parado: adicionar, remover e mover até 16 itens, contando
  Split, caminhos e Merge, e escolher o oversampling (**OS**) dos
  equipamentos que distorcem: 1×, 2×, 4× ou 8×. Veja
  [Oversampling](oversampling.md).
- Durante a reprodução: ajustar parâmetros, energia e bypass da instância.
- Brit 4×12 e Open 1×12: cada uma usa sua própria IR sintética de fábrica.
- V30 e Studio: exigem uma IR WAV importada, com até 4 MB.
- Qualquer gabinete aceita um segundo microfone em **Carregar mic B**, outra
  IR WAV de até 4 MB. Com ele, os controles Mic B, Atraso B e Fase B
  aparecem no painel (veja [Gabinete com dois microfones](dual-mic-cabinet.md)).
- NAM Model: exige uma captura NAM mono de até 32 MB e solicita 48 kHz.
  Ao escolher o arquivo, a faixa mostra arquitetura, taxa e CPU, e um
  clique abre o [diagnóstico](nam.md#diagnóstico). Modelos de outra taxa
  rodam com conversão.

Cada instância guarda seu arquivo, permitindo IRs e capturas NAM diferentes
no mesmo rig. Importar uma IR em uma caixa de fábrica substitui sua IR original;
remover o arquivo restaura a IR de fábrica. Troque arquivos com
o áudio parado. Uma cadeia vazia passa o sinal pelos controles globais e pelo
limitador. A opção de mostrar falantes muda somente a imagem do gabinete.

## Contrato e ciclo de vida

`wasm_engine.cpp` fornece a ABI C: catálogo, criação, snapshot inicial,
parâmetros, bypass, buffer, processamento e destruição. A inicialização lê
`/rig.json`, valida IDs e valores, expande as receitas, carrega arquivos,
prepara módulos e resolve os índices de módulo e parâmetro de cada controle.
Essa montagem fica em `apps/engine/RigBindings`, compartilhada com o motor
nativo. Parâmetros, bypass, controles globais e cenas entram pela fila de
comandos da cadeia e são aplicados na fronteira do bloco seguinte.

O frontend atribui um caminho exclusivo a cada arquivo (`/item-N.nam` ou
`/item-N.wav`) e envia `filePath` no equipamento correspondente. O binding C++
aplica esse caminho ao módulo NAM ou Cabinet da receita. Tudo é carregado
antes da reprodução, sem alterar o callback DSP.

`processor.js` grava os arquivos no FS virtual e prepara o motor antes de
emitir ready. O snapshot relaciona `instanceId` aos índices internos e cada
chave `module:id` ao binding do parâmetro. As mensagens `parameter` e `bypass`
alteram somente essa ocorrência. `control` ajusta os três controles globais.

Mensagens e process() executam serializados no mesmo AudioWorklet. A cadeia
não é reconstruída enquanto processa. O callback copia as amostras para uma área
fixa compartilhada com o WASM. O C++ redimensiona um segundo vetor dentro
da capacidade reservada antes de copiar a entrada, processa e devolve o
resultado à área fixa. Não lê JSON nem arquivos e
não resolve nomes de parâmetros a cada bloco. A memória WASM é fixa em 128 MiB;
o limite de upload não garante que toda arquitetura NAM caiba nela.

## Saída estéreo e caminhos paralelos

O motor recebe a entrada mono e processa com `processStereo`. A entrada e
L usam a área de `ibifx_buffer`. R usa a área de `ibifx_right_buffer`. O
worklet copia L e R para os dois canais de saída. Se o destino tiver um
único canal, recebe `(L + R) / 2`. Sem Split, R é uma cópia exata de L.

Os itens `route.split`, `route.branch` e `route.merge` vêm do mesmo
catálogo do desktop. Split e Caminho controlam Level de 0 a 2, Polaridade
e Pan L/R. Ligar o bypass de um deles silencia aquele caminho na
fronteira do bloco seguinte, sem rampa, como no desktop. Merge não tem
controles. Depois do Merge, cada módulo processa L e R com instâncias
próprias. Saída e limitador também ficam depois do Merge. Um segundo Split
reduz L/R a mono antes de abrir outros caminhos.

`RigBindings` exige um trecho bem formado: todo Caminho e todo Merge dentro
de um Split aberto, nenhum Split aninhado e um Merge antes do fim. Sem essa
regra, saída e limitador entrariam no último caminho.

### Caminhos na tela

Com o áudio parado, **Split** na barra da cadeia insere Split, Caminho B e
Merge depois do item selecionado, ou depois do trecho que o contém. O
Caminho B começa mudo e liga quando recebe o primeiro equipamento, como no
desktop. Os caminhos aparecem empilhados entre o Split e o Merge. Arrastar
um equipamento da biblioteca ou da cadeia o solta no ponto mais próximo,
inclusive dentro de um caminho. As setas também atravessam os caminhos.

Selecionar o Split, um Caminho ou o Merge abre o mixer do trecho, com até
três caminhos. Level, Pan, Ø e Mudo valem durante a reprodução. **＋ Caminho**
acrescenta um caminho mudo. ↺ restaura Level, centro e polaridade sem mudar
o mudo. Remover o Split leva o trecho inteiro, com os equipamentos. Remover
um Caminho leva a via dele. O Merge e os marcadores não se movem sozinhos.

`src/audio/routes.ts` aplica essas edições e espelha a regra de estrutura
do núcleo. A partida recusa um rig malformado antes de pedir o microfone.
O núcleo valida de novo ao montar a cadeia. Dois testes de propriedade
comparam as duas regras em 600 cadeias aleatórias e montam no WASM o
resultado de 40 sequências aleatórias de edição. O solo por caminho continua
só no desktop.

### Loop de efeitos do amp

Um amp com potência tem um loop de efeitos, como o FX Send/Return de um
amp real. O sinal sai do pré, passa pelos efeitos do loop e volta para a
potência. Não é realimentação: o sinal percorre o loop uma única vez.

No rig, o loop é a lista `loop` dentro do item do amp:

```json
{ "instanceId": "amp", "gearId": "amp.brit-800", "values": {}, "bypassed": false,
  "loop": [{ "instanceId": "dly", "gearId": "rack.digital-delay", "values": {}, "bypassed": false }] }
```

`RigBindings` divide a receita do amp no ponto do loop e monta pré, efeitos
do loop e potência, nessa ordem. Nas receitas com `PowerAmp`, o ponto fica
antes do volume de potência que o precede, quando ele existe. No Ironheart
120, o ponto fica antes do `IronheartMaster`. NAM e Ironheart Preamp não
têm potência e, portanto, não têm loop. Só entram no loop pedais, racks e
equalizadores sem potência, caixa, captura ou rota. Um efeito do loop não
tem loop próprio nem arquivo. Os itens do loop contam no limite de 16, e
as identidades são únicas em todo o rig.

O catálogo do motor informa `loop` (o amp tem loop) e `loopable` (o
equipamento pode entrar num loop). O estado e o snapshot listam o amp e,
logo depois, os efeitos do seu loop. O bypass do amp desliga o pré e a
potência no mesmo bloco, com `ModuleChain::pushCommandBatch`, e mantém os
efeitos do loop ligados. Um efeito do loop tem bypass e parâmetros próprios.

Na tela, um amp com loop vazio mostra a aba **＋ LOOP** embaixo do card.
Soltar ali um efeito da biblioteca o coloca no loop. Com efeitos, o loop
aparece na linha do amp, numa moldura, seguido de **POTÊNCIA**, que é a
volta para o amp. Arrastar move efeitos para dentro e para fora do loop.
As setas movem o efeito só dentro do loop. Mover ou remover o amp leva o
loop junto. Um gabinete ou amp solto perto do loop entra na cadeia
principal. A pedaleira mostra também os pedais do loop, na posição
`02.1 · Loop`.

`src/audio/engine.ts` possui o contexto e o microfone. Falhas na inicialização
liberam os recursos; ao parar, os tracks são encerrados e o contexto é fechado.
React consulta medidores a cada 50 ms. Valores e limites são exportados do
mesmo binário do áudio; os assets fornecem posições e imagens. Veja
[Equipamentos Blender](equipamentos-blender.md) para os vínculos visuais.

## Presets

A barra do cabeçalho tem o nome do preset, **Abrir** e **Salvar**. Os
arquivos `.ibifxpreset` são os mesmos do desktop e do CLI. Nenhum segundo
formato foi criado. A conversão roda em C++ (`apps/engine/PresetBridge`),
num módulo à parte, `ibifx-presets.mjs`, que o React carrega na primeira
abertura ou gravação. O módulo roda na thread principal e não toca áudio.
O mesmo módulo confere e mede os arquivos `.nam` escolhidos (veja
[Modelos NAM](nam.md)).

- **Abrir** lê os itens do arquivo e monta o mesmo rig da tela, com loops,
  bypass, valores de todos os parâmetros, saída em dB e cenas. Um preset
  antigo, sem itens, é aceito quando cada módulo corresponde a um equipamento
  do catálogo. Um módulo avulso sem equivalente é recusado com o nome do
  tipo. Um item desconhecido com um único `Cabinet` vira uma caixa por IR.
  Um item desconhecido com um único `NamModel` vira um NAM. Nos dois casos,
  uma nota explica a troca.
- O navegador não lê o disco. Os arquivos de IR e NAM pedidos pelo preset
  aparecem na mensagem e no campo do equipamento como **Preset pede
  `nome.wav`**. Escolha cada arquivo antes de iniciar. As caixas de fábrica
  usam as IRs embutidas.
- **Salvar** baixa o arquivo com o rig atual. Com o áudio ligado, as cenas
  vêm da sessão. Com ele desligado, ficam as cenas abertas, desde que a
  estrutura do rig não tenha mudado. Se ela mudou, a mensagem avisa que as
  cenas ficaram de fora. Os arquivos do usuário entram pelo nome.
- **Cenas**: os botões 1 a 4 aplicam uma cena com o áudio ligado.
  **Gravar** arma a gravação: o próximo número guarda ali o som atual.
  Cenas abertas de um preset entram na partida do motor. A barra some
  abaixo de 760 px de largura.

Equipamentos sem arte, como o Hall Reverb de um preset de fábrica, aparecem
na cadeia com o nome do motor. Ao selecioná-los, abre um editor simples com
um controle deslizante por parâmetro, bypass e restauração dos valores.

### Formato e compatibilidade

Os arquivos novos têm a linha `format 5`, logo depois de `preset`. Um
arquivo sem essa linha é do formato 1 e passa pelas migrações de
equipamentos que já existiam. Os formatos 2 a 5 não passam por elas. O
formato 3 acrescentou a linha `oversampling N` nos módulos que distorcem
(veja [Oversampling](oversampling.md)). O formato 4 acrescentou `ir2`, a IR
do segundo microfone de um gabinete (veja
[Gabinete com dois microfones](dual-mic-cabinet.md)). O formato 5 mudou o
Gain e o Sag dos amps; arquivos até o 4 são convertidos ao abrir (veja
[Sag e Gain](sag-e-gain.md)).
Um formato mais novo que o do IbiFX é recusado com o pedido de atualização,
em vez de abrir pela metade. O loop de efeitos vai na linha do amp, como
`item amp.brit-800 7 loop 1`. O número final conta os itens seguintes que
estão no loop. Loops exigem o formato 2 ou mais novo, cabem nos itens e não se aninham.

Ao salvar no desktop ou no CLI, os caminhos de IR e NAM ficam relativos à
pasta mais próxima que contém o preset e o arquivo. A raiz do disco não
conta como pasta comum. Uma pasta com o preset, `irs/` e `models/` pode
ser movida inteira. Ao abrir, um arquivo ausente não impede o preset: o
desktop avisa no status quais arquivos faltam, e a caixa ou o NAM passam
o sinal direto até a troca do arquivo. O plugin CLAP continua exigindo
os arquivos.

O desktop abre presets com loop como lista de módulos, sem o desenho do
loop. Os presets de fábrica do repositório estão no formato 1 e não foram
regenerados. Abri-los usa as migrações e os valores padrão dos parâmetros
novos.

## Painel DSP

O botão **DSP** abre o diagnóstico no cabeçalho. Com áudio ligado e painel
aberto, o React solicita uma leitura a cada 500 ms, com no máximo um pedido
pendente. O worklet conta os blocos recebidos pelo motor, o tamanho do último
bloco e as falhas que exigiram silêncio. Apenas o tratador da mensagem
`stats` monta a resposta. Recompile o WASM para incluir `ibifx_latency_samples`.

No mesmo painel, **Bypass** escolhe Hard, Smooth ou Trails. O padrão é
Trails com limite de 10 s. O controle pode ser ajustado antes de iniciar.
A mensagem `bypassPolicy` define modo e limite. O bypass de um equipamento
é um único comando com todos os módulos da receita. A próxima fronteira
de bloco inicia a rampa. O teste de Slapback verifica a primeira repetição
a 90 ms nos três modos. A web ainda não troca rigs durante a reprodução.

O prazo vem dos frames e da taxa do contexto. A entrada vem de
`getSettings().latency`, se disponível. As estimativas `baseLatency` e
`outputLatency` aparecem separadas. Nenhum desses campos é uma medição de
ida e volta. O diagnóstico deixa de fora carga, duração, percentis, perdas
de prazo e xruns. O relógio do fluxo de áudio não cronometra o trabalho
do callback. Consulte também as [medições nativas](dsp-benchmarks.md).

## Contrato comum com o motor nativo

`src/audio/contract.ts` define `AudioEngine` e `AudioSession`, usados pelo
React. `WebAssemblyAudioEngine` (`engine.ts`) e `NativeAudioEngine`
(`native.ts`) implementam a mesma interface. `App` recebe o motor por
propriedade. `main.tsx` continua entregando o WASM.

A sessão aceita só comandos escalares (`control`, `parameter`, `bypass`,
`bypassPolicy`) e consultas (`state`, `scenes`, `saveScene`, `setScene`), além de
medidores e estatísticas. A estrutura do rig e os arquivos fazem parte da
partida. Nenhuma amostra de áudio passa pela UI.

`ibifx_native_engine --null | --duplex | --offline` atende o mesmo protocolo em
JSON por linha na entrada e saída padrão, sobre o `LiveEngine`. O host local
resolve arquivos NAM e IR para caminhos no disco. A ponte valida extensão,
tamanho e tipo de equipamento. `apps/engine/stdio.mjs` é uma referência de
host Node e não entra no bundle. A sessão tem quatro posições de cena,
gravadas a partir do estado atual. A partida aceita `outputDb` e as cenas
de um preset, e `getScenes` devolve as cenas no formato do preset. Os dois
motores validam as cenas contra o rig montado.

Na web, `getState` lê os valores atuais no worklet. No nativo, a leitura
acontece na thread de controle, sobre parâmetros atômicos. `saveScene`
recusa a gravação enquanto houver comandos pendentes. Os percentis e as
perdas de prazo só existem no nativo. `failedBlocks` só existe na web.

Os dois motores se identificam (versão, formato de preset e hash do
catálogo) e recusam uma interface de outro build. Em `--offline`, o nativo
processa áudio pelo pedido `render`, sem dispositivo, e o teste de paridade
compara a saída dele com a do WASM. Veja [Distribuição web](web-distribution.md).

## Validar e estudar

```sh
npm test
npm run build
npm run verify:dist
npm run preview
```

Os 82 testes Node (87 com `IBIFX_NATIVE_ENGINE`) cobrem ciclo de vida com APIs simuladas e integração com o
WASM real: 36 equipamentos, áudio finito, parâmetros, bypass, instâncias
repetidas, IRs e NAMs distintos por instância, substituição de IR de fábrica,
o segundo microfone do gabinete,
reordenação preservando estado, configuração inválida, mensagens do worklet,
blocos de tamanho variável, amostras não finitas, estimativas opcionais,
descarte de respostas após parar o áudio, o contrato da sessão com cenas e
rotas, além do estéreo: pan, nível e mudo sem vazamento entre canais, estado
próprio depois do Merge, saída nos dois canais e soma mono no segundo Split.
Também cobrem as edições de caminhos, o layout empilhado e a paridade entre
a regra da UI e a do núcleo. No loop de efeitos, conferem que um delay no
loop soa diferente de antes e de depois do amp, que um efeito do loop com
bypass soa como o loop vazio e que o bypass do amp deixa o loop sozinho.
Também conferem as recusas do motor, a edição, o layout e sequências
aleatórias de edição com loops montadas no WASM. Nos presets, conferem a
abertura do Quatro Cenas com suas cenas, a ida e volta de um rig com loop,
a recusa de formato futuro, os arquivos pedidos e a partida com saída e
cenas. No NAM, conferem o diagnóstico de um modelo de 44,1 kHz e de
um contêiner, as recusas com mensagem e o worklet convertendo a taxa. No
oversampling, conferem o atraso de cada modo no motor, a gravação e a
leitura de `oversampling 8` e a recusa de um fator inválido.
Para comparar também com o motor nativo, compile `ibifx_native_engine` e
aponte `IBIFX_NATIVE_ENGINE` para o executável. Com isso entram mais cinco
testes: o mesmo roteiro, com rotas e loop, deve produzir estados idênticos
nos dois motores, cinco rigs devem soar iguais nos dois e a ponte do
[IbiFX Studio](studio.md) deve tocar o motor nativo:

```sh
IBIFX_NATIVE_ENGINE="$PWD/../../build/ibifx_native_engine" npm test
```

O `ctest` nativo roda esse contrato quando encontra Node 22.12 ou superior.
Os sete testes C++/WASM também passaram. O build verifica tipos
e gera `apps/web/dist`, incluindo os recursos de áudio e imagens;
`verify:dist` confere esse pacote antes de publicar.

A integração nova ainda precisa de validação manual com guitarra e interface
de áudio reais, incluindo latência e estabilidade. Ainda faltam o navegador
de presets com tags, o solo por caminho e o posicionamento de microfone no
frontend web. A janela
desktop existente continua independente.

Para estudar, siga `RigItem → setParameter → postMessage → RigBindings → fila de comandos → Parameter`.
A montagem dos módulos acontece antes da reprodução; ajustar um knob não
recria o processador nem executa DSP na thread React.
