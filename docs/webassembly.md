# WebAssembly no navegador

O alvo Emscripten compila o `ibifx_core` C++ e o DSP do NAM sem mudar a
implementação nativa. Cinco testes existentes rodam no Node: ganho de áudio,
leitura/escrita de WAV em memória, cadeia de módulos, FFT e cabinet/IR. Esta
etapa valida o núcleo.

O protótipo em `apps/web/` recebe uma entrada mono pelo navegador, processa
blocos de áudio no `AudioWorklet` com o DSP C++ em WASM e envia a saída aos dois
canais. A cadeia atual é **corte de graves → ganho de entrada → modelo NAM ou
saturação interna → cabinet/IR → ganho de saída → limitador**. Os controles e os
medidores ficam na página. Presets e a pedaleira completa ainda não estão
ligados; a tecnologia da interface web final continua em avaliação.

## Reproduzir

Instale o [emsdk](https://emscripten.org/docs/getting_started/downloads.html)
e ative a versão desejada. A primeira validação usou Emscripten 7.0.3.
No terminal em que fizer o build, carregue o ambiente do SDK:

```sh
source /caminho/para/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DIBIFX_BUILD_DESKTOP=OFF
cmake --build build-wasm -j 6
ctest --test-dir build-wasm --output-on-failure
python3 -m http.server 8765 --bind 127.0.0.1 --directory build-wasm/web
```

Abra `http://127.0.0.1:8765/` e clique em **Iniciar áudio**. O navegador
pedirá acesso à entrada de áudio. Use fones ao monitorar a guitarra. A página
usa a IR `Brit 4x12` de fábrica; é possível escolher outra IR WAV de até 4 MB
antes de iniciar. Também é possível escolher um modelo `.nam` mono de até 32 MB.
Com o modelo selecionado, ele substitui a saturação interna e o controle de
drive fica inativo. O navegador solicita áudio a 48 kHz nesse modo; modelos
que exigem outra taxa informam erro na página. Para trocar IR ou modelo durante
uma sessão, pare o áudio e inicie de novo. O endereço `localhost` permite o
acesso ao microfone sem configurar HTTPS durante o desenvolvimento.

O CMake baixa a revisão fixada do NeuralAmpModelerCore no primeiro configure.
Se ela já estiver disponível localmente, pode-se passar
`-DFETCHCONTENT_SOURCE_DIR_NAM_CORE=/caminho/para/NeuralAmpModelerCore`.

O ambiente do emsdk precisa continuar carregado durante a compilação. O
Emscripten exige Python 3.10 ou superior; invocar `cmake --build` em outro
terminal sem esse ambiente pode escolher o Python antigo do sistema.

## Fronteira atual

`apps/web/wasm_engine.cpp` expõe criação, destruição, buffer de amostras,
processamento e os quatro controles por uma ABI C. A página transfere a IR ao
worklet, que a grava no sistema de arquivos virtual e prepara o `Cabinet`
antes de enviar `ready`. Quando há modelo NAM, seus bytes também são gravados
nesse sistema e `NamModel` é carregado antes da preparação da cadeia. Falhas de
carregamento são devolvidas à página pela ABI C. O buffer é preparado antes de
iniciar o áudio; o callback apenas copia as amostras para o WASM, processa o
bloco e copia a saída, sem `fetch` ou alocação do lado C++.
O arquivo `.mjs` gerado incorpora o WASM para que o worklet não precise baixar
um arquivo durante a inicialização.

O teste no Chromium cobriu o modo de drive interno, o carregamento de dois
modelos NAM de referência, sinal de oscilador processado e erro de modelo
inválido. O limite de 32 MB é de upload, não uma garantia de que toda arquitetura
caiba na memória fixa de 128 MiB do WASM. Ainda faltam presets, seleção de
módulos e medições de latência e estabilidade em hardware real. A interface
React pode consumir o mesmo contrato depois.
