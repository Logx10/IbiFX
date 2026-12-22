# Distribuição web e paridade com o motor nativo

Marco 16 do [plano de evolução do DSP](plano-evolucao-dsp.md). O risco é
publicar uma interface com um motor de outro build, ou ter um motor nativo
que soa diferente do WASM. Este documento descreve o que impede cada caso.
O ImGui continua sendo a interface do desktop; veja a
[matriz de paridade](interface-desktop.md#paridade-antes-de-substituir-o-imgui).

## Identidade do build

Os dois motores respondem com a mesma identidade:

```json
{ "engine": "0.0.1", "presetFormat": 4, "catalogHash": "6b241b0829802c39" }
```

- `engine` vem de `project(... VERSION)` no `CMakeLists.txt`
  (`IBIFX_VERSION`).
- `presetFormat` é `preset::kFormat`.
- `catalogHash` é o FNV-1a de 64 bits do catálogo de equipamentos em JSON.
  Qualquer equipamento, controle ou faixa diferente muda o valor.

`RigBindings::buildInfo()` monta a identidade. O WASM a exporta em
`_ibifx_build_info`; o `ibifx_native_engine` responde a `{"type":"info"}`,
sem precisar de sessão.

## Manifesto e handshake

`npm run prepare:audio` copia o motor para `public/audio/` e grava
`build-manifest.json`: a identidade e o sha256 de cada arquivo de áudio
(`ibifx-core.mjs`, `ibifx-presets.mjs`, `processor.js`, catálogo e IRs de
fábrica). O manifesto é gerado e fica fora do git.

`main.tsx` importa o manifesto (via `src/audio/manifest.ts`) e entrega a
identidade aos motores:

- **WASM:** o worklet compara a identidade recebida com a do módulo carregado
  antes de criar o motor. Se forem diferentes, a sessão falha com
  “A interface e o motor de áudio vêm de builds diferentes”. Isso pega o
  navegador que guardou um `ibifx-core.mjs` antigo em cache.
- **Nativo:** `NativeAudioEngine.start()` pede `info` antes da partida e
  recusa um executável de outro build com a mesma mensagem.

A comparação fica em `src/audio/build.ts`, sem importar o JSON, para que o
teste de contrato rode também no CTest do desktop, onde o manifesto não
existe.

## Conferir o pacote

```sh
cd apps/web
npm run build
npm run verify:dist
```

`scripts/verify-dist.mjs` falha quando:

1. `index.html` aponta para um arquivo ausente ou usa caminho absoluto
   (o pacote precisa abrir em qualquer subpasta);
2. um arquivo de `dist/audio` falta ou não tem o sha256 do manifesto;
3. nenhum script da interface traz o `catalogHash` do manifesto, ou seja,
   a interface foi empacotada com outro motor;
4. o `ibifx-core.mjs` empacotado diz outra identidade, exporta outro catálogo,
   não monta um amp com gabinete ou devolve amostra não finita ou silêncio;
5. algum arquivo de texto contém um caminho da máquina de build
   (`/Users/`, a raiz do repositório, `/home/runner/`…) ou há source map;
6. faltam as licenças ou o pacote passa do orçamento: 96 MB no total e
   16 MB para o áudio. Hoje são 59,6 MB, quase tudo arte PNG, e 2,3 MB de
   áudio.

Para conferir o próprio verificador, alterei uma cópia do `dist` (um byte no
`processor.js`, outro hash no manifesto e um `src` absoluto). Ele apontou os
quatro problemas e saiu com código 1.

## Paridade de áudio

`ibifx_native_engine --offline` não abre dispositivo. A partida é a mesma
dos outros modos, e o pedido `render` processa um trecho de
qualquer tamanho, até 480 000 amostras:

```json
{"id":2,"type":"render","input":[0.1,0.2]}
→ {"id":2,"ok":true,"result":{"left":[...],"right":[...]}}
```

Por baixo, `LiveEngine::prepareOffline` e `renderOffline` chamam o mesmo
`processBlock` do callback, em blocos de 128 amostras.

`tests/engine-parity.test.mjs` toca o mesmo pluck de 1,5 s no WASM (o
`ibifx-core.mjs` rodando no Node) e no nativo, e compara amostra a amostra.
O pior erro precisa ficar 80 dB abaixo do RMS do sinal. Resultado em
22/12/2026, no macOS:

| Rig | Erro máximo em relação ao RMS |
| --- | --- |
| Drive, Brit 800, gabinete e delay | −93,8 dB |
| Ironheart 120 a 8× com gabinete aberto | −103,1 dB |
| Split estéreo, eco e hall (esquerda / direita) | −105,3 / −104,5 dB |
| Loop do amp com gabinete de dois microfones | −110 dB |
| Modelo NAM linear | −113,7 dB |

A diferença restante vem do arredondamento em ponto flutuante entre os
compiladores. Para provar que o teste pega uma divergência real, somei
0,1 dB na saída só do nativo: o erro subiu para −26,8 dB e o teste falhou.

O teste também confere que `info` do nativo é igual ao manifesto. Ele só
roda com `IBIFX_NATIVE_ENGINE` apontando para o executável.

## CI

`.github/workflows/build-web.yml` roda em pull requests, em push na `main`,
em tags `v*` e manualmente:

1. instala o Emscripten 7.0.3 pelo `emsdk` oficial;
2. compila `ibifx_native_engine`;
3. compila o WASM e roda os testes C++/WASM;
4. `npm ci` e `npm test` com o motor nativo (contrato e paridade);
5. `npm run build` e `npm run verify:dist`;
6. publica `apps/web/dist` como artefato `IbiFX-Web`;
7. só em push na `main`: o job `site`, em Linux, refaz o WASM, os testes
   web e o `verify:dist`, e o job `pages` põe esse pacote no ar em
   <https://logx10.github.io/IbiFX/>. O GitHub Pages serve com HTTPS, que o
   navegador exige para liberar a entrada de áudio.

O job usa `macos-15`, onde tudo foi validado. O motor nativo ainda não foi
compilado em Linux.

O GitHub Actions não roda localmente. Para validar os passos, copiei só os
arquivos versionados ou novos (sem builds, `node_modules` e arquivos
ignorados) para uma pasta limpa e rodei a sequência do workflow. Isso
mostrou que `web-presets.test.mjs` e `test_preset_bridge` liam um preset
pessoal de `presets/`, que é ignorado pelo git; o preset agora está dentro
dos testes. Depois disso a cópia limpa passou: 67/67 no CTest, 7/7 no WASM,
76/76 no `npm test` e o `verify:dist`.

## O que ainda não é coberto

- A paridade é medida offline. O tempo real (latência e prazos do worklet
  contra o dispositivo nativo) continua sem comparação automática.
- O handshake confere a versão do projeto. Ele não pega duas builds
  diferentes com a mesma versão e o mesmo catálogo; os hashes do manifesto
  cobrem esse caso só dentro do mesmo pacote.
