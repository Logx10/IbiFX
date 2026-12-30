# Trazer a revisão de amps, pedais e reverbs para outra máquina

Instruções para o Claude (ou outro assistente) que for atualizar uma cópia do
IbiFX que ainda não tem a revisão de 28 e 29/12/2026. A parte dos amps e das distorções
já está na `main`. Modulação, wah, eco, oitava, Saturator, Bit Crusher e os reverbs Room,
Hall e Stereo Hall, além dos ecos de rack, das caixas de fábrica novas, da aba Prática e do plugin
CLAP, estão na branch `feat/pedais-restantes`, que contém tudo.

**Ordem do trabalho no PC de casa:**

1. Salvar num commit local o que só existe lá, incluindo o Studio no Windows (seção 1).
2. Trazer a `feat/pedais-restantes` e juntar com esse trabalho (seção 2).
3. Recompilar e rodar os testes (seção 3).
4. Tocar com a guitarra, já no Studio do Windows (seção 5).
5. PR para a `main`, versão estável e download (seção 7).
6. Limpar as branches antigas do git, por último (seção 8).

## 1. Proteger o que só existe nessa máquina

O IbiFX Studio já roda no Windows com a interface nova, mas esse código só existe no PC de
casa. O `docs/studio.md` ainda diz que só o macOS foi validado: atualize junto com o envio.

A cópia pode ter código que nunca foi para o git. Antes de qualquer coisa:

```sh
git status --short --ignored
git stash list
git branch -vv
```

- Mostre à pessoa o que aparecer fora do git. Builds, `node_modules` e `dist` podem
  ser ignorados; código, não.
- Não use `git clean`, `git reset --hard`, `git checkout -- .` nem `git stash -u` para
  "limpar" a pasta.
- Se houver trabalho local, combine com a pessoa um commit numa branch própria, sem
  enviar ao GitHub. O repositório é público: confira se não há chaves nem dados pessoais.
  Nome sugerido: `feat/studio-windows`.
- Mostre a lista antes do commit. Ferramentas pessoais que estiverem na pasta só entram se a
  pessoa disser que podem ficar públicas.

## 2. Atualizar

```sh
git fetch origin
git log --oneline origin/main -5
```

Para testar tudo, inclusive o que ainda não entrou na `main`:

```sh
git switch feat/pedais-restantes
git pull --ff-only
```

Depois que a branch entrar na `main`:

```sh
git switch main
git pull --ff-only
```

Se o `--ff-only` recusar, há commits locais. Pare e mostre quais são, sem forçar.
Para juntar o trabalho local, vá para a branch dele e faça o merge da versão
atualizada. Resolva os conflitos com a pessoa.

Com o trabalho salvo em `feat/studio-windows`:

```sh
git switch feat/studio-windows
git merge origin/feat/pedais-restantes
```

Os conflitos mais prováveis são no `CMakeLists.txt`, em `apps/engine/` (as caixas de fábrica
agora vêm de uma tabela em `RigAssembly.cpp`) e em `apps/web/src/`. Fique com os dois lados: o
que faz o Studio rodar no Windows e as caixas novas.

A aba Prática e o plugin mexeram em mais arquivos. Ao juntar:

- **`apps/engine/NativeHost.cpp`:** a sessão recebe o próprio `NativeHost`, e trocar o rig ou a faixa
  chama `silence()` no lugar de `live.stop()`. Se o código de casa tiver um `live.stop()` seguido de
  `run()`, troque também; sem isso o plugin pode ler o rig no meio da troca.
- **`apps/studio/main.cpp`:** não mudou aqui de propósito. Parte dele foi copiada para
  `apps/studio/PageFiles.h`, usado pela janela do plugin. Depois do merge, faça o `main.cpp` incluir
  esse arquivo e apague a cópia, levando junto o que o Windows precisou mudar nela.
- **`apps/web/src/audio/PracticePanel.tsx` e `styles.css`:** a Prática foi refeita. Em conflito,
  parta da versão desta branch e reaplique só o que for do Windows.
- **`apps/web/src/audio/desktop.ts`:** `isPluginHost` separa o plugin do Studio. No Studio, a tela
  continua ligando e parando o áudio.

## 3. Recompilar tudo

A interface web recusa um motor de outro build. Recompile os dois:

```sh
cmake -S . -B build
cmake --build build -j 4
ctest --test-dir build --output-on-failure

source /caminho/para/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-wasm-release -DCMAKE_BUILD_TYPE=Release -DIBIFX_BUILD_DESKTOP=OFF
cmake --build build-wasm-release -j 4
cd apps/web
npm ci
npm test
npm run dev
```

No Windows, veja as variações no [README](../README.md). A versão do Emscripten usada no
CI está em `.github/workflows/build-web.yml`. No Mac de origem deram 85 testes no CTest e
110 no Node, com `IBIFX_NATIVE_ENGINE` e `IBIFX_CLAP_HOST` (o caminho do `test_clap_plugin`)
definidos; sem eles, alguns são pulados.

## 4. O que pode quebrar em código que conversa com o motor

Confira aqui qualquer ferramenta local que use ids, faixas ou presets.

- **Gain dos amps:** o id passou de `drive` para `gain` no módulo 2 do Tweed '59, Brit 45,
  Chime 30, Brit 800, Modern Hi-Gain, Brit 200 e Brit Silver. Mudou também o curso: o meio
  é 0,5.
- **Controles novos:** `channel` nos mesmos amps, menos o Brit 800. `channel` e `bright` no
  módulo 0 do American Clean. `lead` no módulo 2 do Brit Silver.
- **Faixas:** o volume de saída mudou de faixa nos oito amps, a entrada da potência em três
  deles, e o High Cut do Chime 30 desce até 450 Hz. Leia a faixa do catálogo, sem fixar números.
- **Brit Plexi agora se chama Brit 45.** O id continua `amp.brit-plexi`.
- **Presets no formato 5.** Os antigos são convertidos ao abrir, mas uma versão anterior do
  IbiFX não abre um preset salvo nesta.
- **Noise Gate:** com `voice` = 1, `threshold` e `release` são posições do botão, não mais
  amplitude e segundos. Veja [Noise Gate](noise-gate.md).
- **Room e Hall são estéreo** com `voice` diferente de 0: o que vem depois deles na cadeia
  roda nos dois canais.
- **Padrões novos:** Saturator (Drive 12), Bit Crusher (6 bits), os três reverbs, Ping-Pong
  Delay (Mix 0,31), Iron Clamp (Sensitivity 0,78) e Studio Compressor (Makeup 1,5). Leia do catálogo.
- **Parâmetros internos** (`voice`, `taper`, `load`): não aparecem no painel. Sem eles, vale
  o som antigo. Para o som novo, monte o pedal ou o amp pela receita do `GearLibrary`.

## 5. Ouvir com a guitarra

Falta a audição de tudo o que mudou. Amp ou pedal salvo em preset mantém a versão antiga:
tire da cadeia e coloque de novo para ouvir a nova.

1. Noise Gate antes da distorção: subir o Threshold até o ruído sumir com as cordas
   abafadas, depois tocar uma nota longa e ver se ela morre cedo.
2. Bakersfield Fuzz, que agora corta as notas fracas, e o Dist do Orange Turbo.
3. Sag de 0 a 100% e Gain de ponta a ponta em cada amp.
4. Os canais de cada amp.
5. Room, Hall e Stereo Hall de fone: a cauda quando a guitarra para. Ela deve sumir lisa,
   sem som metálico.
6. Saturator: girar o Drive de ponta a ponta. O som satura e o volume quase não muda.
7. Slapback, Digital Delay e Long Echo: agora cada um tem um som. Girar o Time tocando.
   O mesmo no Ping-Pong Delay.
8. Chrome Wah, Oitava Abaixo com acordes, Analog Echo e os pedais de modulação.

9. As seis caixas novas com o Brit 800, e depois cada amp limpo na caixa dele. Conferir se a
   Tweed 4×10 não ficou abafada e se o grave da V30 não embola com ganho alto. Veja
   [Caixas de fábrica](caixas-de-fabrica.md).
10. Aba Prática: gravar a guitarra por cima de uma música (R), cortar (C), desfazer (Ctrl+Z) e
    ouvir se ela ficou no tempo. O "Adiantar" acerta o que sobrar, e depende da interface. Os atalhos
    estão no [Plano da aba Prática](plano-pratica.md#atalhos).
11. Captador, na aba Prática: com uma Strat, só o captador da ponte e "Single → humbucker da ponte";
    depois o mesmo no braço. Ouvir limpo e com ganho, e ver se ficou abafado ou alto demais. O
    Brilho e o Volume corrigem; anote os valores para virarem o padrão. Veja
    [Simulação de captadores](simulacao-de-captadores.md).

### Plugin CLAP

Nunca foi aberto num DAW de verdade, só num host mínimo de teste. Se o PC de casa tiver um DAW que
aceite CLAP (REAPER e Bitwig aceitam), confira nesta ordem:

1. Compile `ibifx_guitar_clap` e copie o `ibifx_guitar_clap.clap` para
   `C:\Program Files\Common Files\CLAP`. No Windows ele procura `irs/Factory` nas pastas acima dele:
   fora do repositório, defina `IBIFX_RESOURCES` com a raiz do IbiFX.
2. No Windows ainda não há janela: aparecem os controles genéricos. Veja se há som, se um botão
   automatizado anda e se o projeto reaberto traz o mesmo timbre.
3. A janela no Windows é o próximo passo, depois do merge do Studio: `src/clap/PluginWindow.cpp` só
   tem a versão do macOS. O WebView2 que o Studio usa lá é o mesmo; falta prender a janela com
   `CLAP_WINDOW_API_WIN32` e ligar `IBIFX_CLAP_WINDOW` no `CMakeLists.txt`.

Detalhes em [Plugin CLAP](plugin-clap.md).

## 6. IRs do overdriven.fr

- **Uso local, sim. No repositório, não.** Os termos proíbem hospedar os arquivos e distribuí-los
  com um programa sem acordo escrito. Resumo e links em [irs/README.md](../irs/README.md).
- Uma mensagem pedindo autorização para três ou quatro IRs foi preparada em 29/12/2026. Antes
  de incluir qualquer uma, confirme com a pessoa que a resposta chegou por escrito.
- Se a autorização vier: aviso de licença separado, porque a MIT do código não vale para as IRs,
  e crédito com link no app, no README e na página de download.
- Baixadas para uso próprio, ficam em `irs/<nome da caixa>/`, que o git ignora.

## 7. Antes de divulgar o IbiFX

A pessoa pretende divulgar o projeto em breve. A ordem combinada como sugestão:

1. Juntar o Studio do Windows, testar com a guitarra (seção 5) e corrigir o que aparecer.
2. PR para a `main`. O merge publica o [site](https://logx10.github.io/IbiFX/) e coloca o README
   novo na página do projeto.
3. Arte dos sete amps com chave de canal (Parte B da Série 06,
   [Pendências dos amps](pendencias-amps.md#assets-a-gerar)). Os prompts estão em
   [Prompts da Série 06](pedido-serie-06/PROMPTS.md). A das caixas já entrou. Não impede a
   divulgação: os controles funcionam no painel lateral.
4. Versão estável. A 0.0.1, de 22/11/2026, não tem os amps e pedais revisados nem as caixas
   novas. Suba a versão no `CMakeLists.txt` e tire do README o aviso sobre a versão antiga.
5. Executáveis para download. A sugestão é distribuir o Studio, que tem a mesma tela do site:
   - o workflow do GitHub e o `tools/package_windows.sh` hoje empacotam o `ibifx_desktop`, com a
     interface antiga, e precisam passar a montar o Studio;
   - falta o instalador do Windows e o `.dmg` do macOS;
   - sem assinatura digital, o Windows mostra um aviso e o macOS bloqueia a abertura. Decidir com
     a pessoa se vale pagar ou se a página explica como abrir.
6. Landing page, que a pessoa vai fazer. Os botões apontam para os arquivos da página de versões
   do GitHub. O link `releases/latest/download/<arquivo>` sempre baixa a versão mais nova, desde
   que o nome do arquivo não mude. Incluir o botão para tocar no navegador.
7. Textos de divulgação.

A [aba Prática](plano-pratica.md) está pronta. O que falta do lado do estúdio é o plugin num DAW de
verdade e a janela dele no Windows.

Abrir PR, publicar versão e divulgar dependem de um pedido da pessoa.

**Build web vermelha:** a de 29/12/2026 na `main` falhou porque o GitHub não tinha máquina macOS
livre ("job was not acquired by Runner"), sem rodar nenhum teste. O site saiu normalmente. Nesse
caso, basta rodar o job de novo.

## 8. Limpar o git

Só depois que tudo estiver na `main` e funcionando. Apagar branch no GitHub não tem botão de
desfazer garantido: mostre a lista e espere a pessoa confirmar.

```sh
git fetch --prune
git branch -r --merged origin/main
```

Em 29/12/2026, estas já estavam inteiras na `main` e podem sair: `Interface`, `amps`,
`di-loop`, `ir`, `motor`, `pedais`, `performance`, `ui`, `feat/amp-sag-gain`,
`feat/amp-tone-networks`, `feat/artificial-red-preset`, `feat/ironheart-complete`,
`feat/ironheart-simple-panel`, `feat/nam-integration`, `feat/serie-03-3d` e
`feat/serie-05-soundcraft`.

- `feat/chorus` está inteira dentro da `feat/pedais-restantes`. As duas saem depois do merge.
- Confira a lista de novo no dia: alguém pode ter enviado algo depois.
- Nas cópias locais, use `git branch -d`, que recusa branch com commit fora da `main`. Não use
  `-D`.
- Não apague a `feat/studio-windows` nem arquivos fora do git antes de tudo estar na `main`.

O histórico está em [Progresso](implementation-progress.md), e a arte que falta, em
[Amps: pendências](pendencias-amps.md). As páginas de comparação e as medidas com o
AmpliTube ficam em `audio/`, fora do git, só na máquina de origem.
