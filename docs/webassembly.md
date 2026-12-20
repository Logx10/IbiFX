# WebAssembly no navegador

A interface React monta uma cadeia linear de equipamentos usando as receitas
C++ de `GearLibrary`. O AudioWorklet processa entrada mono e copia o resultado
para os dois canais de saída. O DSP não depende do React.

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
independentes. Selecione o item na cadeia para editar seu áudio; selecionar
um card da biblioteca serve à exploração antes da adição.

A interface ocupa a janela inteira, sem rolagem vertical. A biblioteca fica
à direita, a cadeia abaixo do editor e os níveis na barra inferior. Use as
setas para paginar equipamentos e parâmetros. A cadeia pode ser enquadrada
ou ampliada. Selecionar um pedal mostra todos os pedais da cadeia juntos.
O botão Controles abre parâmetros adicionais sem mover as outras áreas.
IR é importada abaixo do gabinete; NAM, abaixo do amp NAM. A barra inferior
concentra IN, corte de graves e OUT. Em telas estreitas, o botão Biblioteca
abre o catálogo sobre o editor.

- Com o áudio parado: adicionar, remover e mover até 16 equipamentos.
- Durante a reprodução: ajustar parâmetros, energia e bypass da instância.
- Brit 4×12 e Open 1×12: cada uma usa sua própria IR sintética de fábrica.
- V30 e Studio: exigem uma IR WAV importada, com até 4 MB.
- NAM Model: exige uma captura NAM mono de até 32 MB e solicita 48 kHz.

Cada instância guarda seu arquivo, permitindo IRs e capturas NAM diferentes
no mesmo rig. Importar uma IR em uma caixa de fábrica substitui sua IR original;
remover o arquivo restaura a IR de fábrica. Troque arquivos com
o áudio parado. Uma cadeia vazia passa o sinal pelos controles globais e pelo
limitador. A opção de mostrar falantes muda somente a imagem do gabinete.

## Contrato e ciclo de vida

`wasm_engine.cpp` fornece a ABI C: catálogo, criação, snapshot inicial,
parâmetros, bypass, buffer, processamento e destruição. A inicialização lê
`/rig.json`, valida IDs e valores, expande as receitas, carrega arquivos,
prepara módulos e resolve ponteiros estáveis para os controles.

O frontend atribui um caminho exclusivo a cada arquivo (`/item-N.nam` ou
`/item-N.wav`) e envia `filePath` no equipamento correspondente. O binding C++
aplica esse caminho ao módulo NAM ou Cabinet da receita. Tudo é carregado
antes da reprodução, sem alterar o callback DSP.

`processor.js` grava os arquivos no FS virtual e prepara o motor antes de
emitir ready. O snapshot relaciona `instanceId` aos índices internos e cada
chave `module:id` ao binding do parâmetro. As mensagens `parameter` e `bypass`
alteram somente essa ocorrência. `control` ajusta os três controles globais.

Mensagens e process() executam serializados no mesmo AudioWorklet. A cadeia
não é reconstruída enquanto processa. O callback copia amostras para o buffer
preparado, chama os módulos e copia o resultado. Não lê JSON nem arquivos e
não resolve nomes de parâmetros a cada bloco. A memória WASM é fixa em 128 MiB;
o limite de upload não garante que toda arquitetura NAM caiba nela.

`src/audio/engine.ts` possui o contexto e o microfone. Falhas na inicialização
liberam os recursos; ao parar, os tracks são encerrados e o contexto é fechado.
React consulta medidores a cada 50 ms. Valores e limites são exportados do
mesmo binário do áudio; os assets fornecem posições e imagens. Veja
[Equipamentos Blender](equipamentos-blender.md) para os vínculos visuais.

## Validar e estudar

```sh
npm test
npm run build
npm run preview
```

Os 23 testes Node cobrem ciclo de vida com APIs simuladas e integração com o
WASM real: 36 equipamentos, áudio finito, parâmetros, bypass, instâncias
repetidas, IRs e NAMs distintos por instância, substituição de IR de fábrica,
reordenação preservando estado, configuração inválida e mensagens do worklet.
Os cinco testes C++/WASM existentes também passaram. O build verifica tipos
e gera `apps/web/dist`, incluindo os recursos de áudio e imagens.

A integração nova ainda precisa de validação manual com guitarra e interface
de áudio reais, incluindo latência e estabilidade. Ainda faltam presets,
roteamento paralelo e posicionamento de microfone no frontend web. A janela
desktop existente continua independente.

Para estudar, siga `RigItem → setParameter → postMessage → binding → Parameter`.
A montagem dos módulos acontece antes da reprodução; ajustar um knob não
recria o processador nem executa DSP na thread React.
