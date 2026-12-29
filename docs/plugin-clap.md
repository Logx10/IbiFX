# IbiFX como plugin CLAP

O IbiFX inteiro dentro de um DAW: qualquer cadeia de pedais, amps, caixas, racks, NAM e IR, com a
mesma tela do Studio. O DAW grava, corta e mixa; o IbiFX faz o timbre.

## Compilar e instalar no macOS

```sh
npm --prefix apps/web run build          # a tela
cmake -S . -B build
cmake --build build --target ibifx_guitar_clap
cp -R build/IbiFX.clap ~/Library/Audio/Plug-Ins/CLAP/
```

O pacote leva a tela e as IRs de fábrica (cerca de 160 MB, quase tudo arte). Coloque-o numa pista
**mono** com a guitarra seca; a saída é estéreo. Formatos: só CLAP. GarageBand e Logic usam Audio
Unit e não abrem este plugin.

No Windows e no Linux o plugin compila sem a janela: som, automação e estado funcionam pelos
controles genéricos do DAW. A janela depende de juntar o Studio do Windows, que ainda está fora do
git ([Trazer para outra máquina](atualizar-outra-maquina.md)).

## O que ele faz

- **Taxa e bloco:** de 8 a 384 kHz e qualquer tamanho de bloco. O motor anda em pedaços de até 512 amostras.
- **Automação:** todos os botões da cadeia, o bypass de cada equipamento, entrada, corte de graves,
  saída e cena. Uma mudança no meio do bloco vale no lugar dela, com folga de até 32 amostras.
- **Projeto:** o rig vai no projeto do DAW: cadeia, valores, cenas, nome e o caminho dos NAM e IR.
- **Cenas:** pela tela, pelo parâmetro "Cena" ou por Program Change. Sem números gravados nas cenas,
  os programas 0 a 3 chamam as cenas 1 a 4.
- **Latência:** declarada ao DAW, que alinha as pistas.
- **Trocar a cadeia tocando:** o som desce, o rig é trocado e volta em cerca de 50 ms, sem estalo.
  O DAW recebe um pedido para reiniciar o plugin e então relê a lista de botões.

A Prática, o metrônomo e as gravações não aparecem no plugin: isso é papel do DAW. O afinador fica.

## Arquivos

- NAM e IR escolhidos na tela são copiados para `~/Library/Application Support/IbiFX/arquivos`.
  O projeto guarda o caminho, não o conteúdo: em outra máquina, leve os arquivos junto.
- Se um deles sumir, o rig não abre, o plugin toca o rig inicial e a tela diz o que faltou. Salvar o
  projeto assim **não** apaga o rig original; ele só é trocado quando você muda a cadeia.
- "Salvar" grava o preset em `~/Music/IbiFX/Presets`, a mesma pasta do Studio.

## Plugins no pacote

| ID | O que é |
|---|---|
| `com.ibifx.studio` | O IbiFX completo |
| `com.ibifx.guitar.major421`, `.jubilee421`, `.dual421` | Os três timbres fixos de antes, para projetos antigos. Só 48 kHz |

IDs e a conta que dá o número de cada botão (`src/clap/PluginParams.h`) não podem mudar: a automação
gravada nos projetos depende deles.

## Por dentro

- `src/clap/IbiFXPlugin.cpp`: o plugin. O motor é o `NativeHost` do Studio, sem dispositivo de áudio.
- `apps/engine/AudioGate.h`: a passagem entre a thread do DAW e a de controle. O áudio nunca espera.
- `src/clap/PluginWindow.cpp`: a janela (WebKit). `src/audio/native.ts` se liga ao rig com `attachTo`.
- `tests/test_clap_plugin.cpp` e `tests/MiniClapHost.h`: um host mínimo. `tests/web-plugin.test.mjs`
  liga a tela a ele.
- `ibifx_clap_window build/IbiFX.clap` abre a tela numa janela, sem DAW e sem som.

Variáveis para desenvolver: `IBIFX_STUDIO_LOG=1` mostra a conversa com a tela,
`IBIFX_PLUGIN_INSPECTOR=1` liga o inspetor, `IBIFX_RESOURCES` e `IBIFX_PLUGIN_FILES` trocam as pastas.

## O que falta

- **Abrir num DAW de verdade.** Em 29/12/2026 ele só rodou no host mínimo e na janela de teste: a
  máquina não tinha DAW com CLAP nem Rust para compilar o SoundCraft.
- Janela no Windows e no Linux.
- Nível, pan e fase por caminho num rig de dois amps (marco 4 do
  [Plano de unificação](plano-unificacao-soundcraft-ibifx.md)).
- Assinatura e instalador.
