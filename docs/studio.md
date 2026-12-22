# IbiFX Studio

O IbiFX Studio abre a interface React numa janela própria e processa o
áudio em C++. A tela é a mesma do navegador (`apps/web/dist`). O som sai do
mesmo motor do `ibifx_native_engine`, que já tem paridade medida com o WASM
(veja [Distribuição web](web-distribution.md)).

## Por que um WebView do sistema

A tela fica em React, que é mais fácil de deixar bonita, e o processamento
fica em C++. A janela usa o navegador que já vem no sistema: WebKit no
macOS, WebView2 (Edge) no Windows e WebKitGTK no Linux. A ligação é feita
pela biblioteca [choc](https://github.com/Tracktion/choc) (licença ISC, só
headers, fixada por commit no `CMakeLists.txt`).

| Opção | Por que não foi a escolhida |
| --- | --- |
| Tauri | exige Rust; o motor rodaria em outro processo; não serve para a tela de um plugin |
| Electron | leva um Chromium inteiro (+100 MB) sem ganho, porque o áudio já é nativo |

Com o WebView, o programa é um executável C++ só, o motor roda no mesmo
processo, e a mesma ponte pode virar a tela do plugin CLAP.

## Como funciona

```
React (WebView)  ──ibifxNative(linha JSON)──▶  NativeHost  ──filas──▶  LiveEngine (callback)
                 ◀──────── resposta JSON ─────
```

- `apps/engine/NativeHost` tem o protocolo inteiro. O `ibifx_native_engine`
  o atende por stdin/stdout; o Studio, pela função `ibifxNative` da página.
  É o mesmo código, por isso os testes de contrato e de paridade valem
  para os dois.
- A página é servida direto dos arquivos do pacote, sem servidor de rede.
  A navegação para fora do pacote é bloqueada.
- `main.tsx` usa `NativeAudioEngine` quando encontra as funções do Studio
  (`src/audio/desktop.ts`) e o WASM quando não encontra. O handshake de
  build continua valendo.
- O WebView entrega o conteúdo de um NAM ou IR escolhido na tela, não o
  caminho. `ibifxStoreFile` guarda uma cópia em `~/Library/Caches/IbiFX/arquivos`
  (macOS), `%LOCALAPPDATA%\IbiFX\arquivos` (Windows) ou `~/.cache/IbiFX`
  (Linux) e devolve o caminho ao motor. Os limites são os do motor: 32 MB
  para NAM e 4 MB para IR.
- O áudio usa o modo Duplex: entrada e saída padrão do sistema. No macOS,
  o `Info.plist` pede permissão de microfone na primeira vez.

## Compilar e abrir

```sh
cd apps/web && npm run build && cd ../..
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target ibifx_studio
open "build/IbiFX Studio.app"
```

O build copia `apps/web/dist` e `irs/Factory` para dentro do `.app`. Sem o
`dist`, a janela abre e explica como compilar a interface. Opções:

- `--web PASTA` usa outra interface (por exemplo, um `dist` recém-gerado);
- `--inspector` abre as ferramentas de desenvolvedor do WebView;
- `IBIFX_STUDIO_LOG=1` mostra no terminal cada pedido da página e a
  resposta, menos os medidores.

## Situação

Validado no macOS, em 22/12/2026:

- a janela abre com a tela inteira, renderizada pelo WebKit;
- com **Iniciar áudio**, a tela montou o rig no motor nativo a 48 kHz e
  mandou controles, bypass e política de bypass, conforme o log;
- `tests/web-desktop.test.mjs` cobre a ponte da página: as funções do
  host, resultados e erros, um arquivo de 70 KB chegando inteiro e uma
  sessão com o motor nativo de verdade (com `IBIFX_NATIVE_ENGINE`);
- o `.app` tem 62 MB, quase tudo arte PNG;
- afinador, metrônomo, Prática (faixa, trecho A–B, loop de DI, captador),
  gravação de take e de sessão, solo por caminho, custo por módulo e troca
  de cena por MIDI funcionam no motor nativo. O teste da ponte liga o
  afinador, grava um take numa pasta temporária, remonta o rig sem perder
  metrônomo e afinador, e confere que uma cadeia inválida mantém a anterior;
- recarregar a página não prende o motor: a tela encerra a sessão que sobrou
  antes de iniciar outra.

Falta:

- ouvir o resultado com guitarra e interface reais (o log mostra que a
  sessão abriu, não como soou) e carregar um NAM escolhido na tela;
- compilar e testar no Windows (`-DIBIFX_BUILD_STUDIO=ON`); hoje o padrão
  é ligado só no macOS;
- instalador: `.dmg` assinado e notarizado no macOS e instalador no
  Windows, para abrir com dois cliques;
- o que ainda difere do ImGui (pastas de NAM e IR, fase do mic B). Veja a
  [matriz de paridade](interface-desktop.md#paridade-antes-de-substituir-o-imgui).
