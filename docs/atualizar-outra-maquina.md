# Trazer a revisão de amps, pedais e reverbs para outra máquina

Instruções para o Claude (ou outro assistente) que for atualizar uma cópia do
IbiFX que ainda não tem a revisão de 28 e 29/12/2026. A parte dos amps e das distorções
já está na `main`. Modulação, wah, eco, oitava, Saturator, Bit Crusher e os reverbs Room,
Hall e Stereo Hall, além dos ecos de rack e das caixas de fábrica novas, estão na branch `feat/pedais-restantes`, que contém tudo.

## 1. Proteger o que só existe nessa máquina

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
CI está em `.github/workflows/build-web.yml`. No Mac de origem deram 80 testes no CTest e
98 no Node (com `IBIFX_NATIVE_ENGINE` definido; sem ele, alguns são pulados).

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

1. Teste com a guitarra (seção 5) e correções.
2. PR de `feat/pedais-restantes` para a `main`. O merge publica o
   [site](https://logx10.github.io/IbiFX/) e coloca o README novo na página do projeto.
3. Versão nova para Windows. A 0.0.1, de 22/11/2026, não tem os amps e pedais revisados nem as
   caixas novas. Suba a versão no `CMakeLists.txt`, gere o pacote e tire do README o aviso sobre
   a versão antiga.
4. Textos de divulgação, só depois disso.

Abrir PR, publicar versão e divulgar dependem de um pedido da pessoa.

**Build web vermelha:** a de 29/12/2026 na `main` falhou porque o GitHub não tinha máquina macOS
livre ("job was not acquired by Runner"), sem rodar nenhum teste. O site saiu normalmente. Nesse
caso, basta rodar o job de novo.

O histórico está em [Progresso](implementation-progress.md), e a arte que falta, em
[Amps: pendências](pendencias-amps.md). As páginas de comparação e as medidas com o
AmpliTube ficam em `audio/`, fora do git, só na máquina de origem.
