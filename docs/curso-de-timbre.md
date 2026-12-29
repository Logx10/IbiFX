# Mini curso: montando um timbre no ibiFX

Dez aulas curtas para quem toca guitarra e quer montar o próprio som no ibiFX, do zero até um preset pronto. Cada aula tem um exercício para fazer no app. Não precisa saber teoria de áudio. Precisa de fone ou monitor e de uns 15 minutos por aula.

> Regra de ouro do curso: **mexa em uma coisa de cada vez e compare no mesmo volume.**

---

## Aula 0 · Antes de começar

1. **Afine.** Toque com o **Afinador** ligado (barra de baixo). Timbre nenhum salva uma guitarra desafinada.
2. **Ajuste a entrada.** No **IN** (canto de baixo à esquerda), palhete forte a corda mais grave. O medidor deve chegar perto do topo sem acender o vermelho. Entrada fraca deixa o amp sem vida; entrada estourada distorce antes da hora.
3. **Volume de escuta baixo e fixo.** O ouvido cansa em 20 minutos de som alto, e tudo começa a parecer igual.

**Exercício:** ajuste o IN com a guitarra que você mais usa e anote o valor. Se trocar de guitarra (single coil para humbucker), refaça.

---

## Aula 1 · A ordem da cadeia

O sinal passa pelos equipamentos da esquerda para a direita. A ordem muda o som. Esta é a ordem que quase todo mundo usa, e o motivo de cada etapa:

| Ordem | O que entra | Por quê |
|---|---|---|
| 1 | **Noise Gate**, compressor (Orange Squeeze, Iron Clamp) | Arrumam a dinâmica da guitarra antes de tudo. |
| 2 | **Chrome Wah** e filtros | O wah gosta do sinal puro da guitarra. |
| 3 | **Drives**: Clean Boost, Green Screamer, Yellow Drive, Black Rodent, fuzzes | Empurram o amp. Fuzz costuma ir **primeiro** entre os drives. |
| 4 | **Amp** | O coração do som. |
| 5 | **Loop do amp** (botão **+ LOOP**): chorus, phaser, delay, reverb | Depois da distorção, os ecos e o reverb ficam limpos. Antes dela, viram uma papa. |
| 6 | **Gabinete** | O alto-falante e o microfone. Aula 5. |
| 7 | **Pós**: Studio EQ, Channel Strip, Studio Compressor, Maximizer | Acabamento de mixagem. Aula 7. |

**Exercício:** monte Brit 45 + Brit 4×12 Closed com o **Analog Echo** antes do amp. Toque uns acordes. Agora mova o eco para o loop do amp e compare. A diferença é a razão de existir o loop.

---

## Aula 2 · Ganho: menos é mais

O erro mais comum é ganho demais. Ganho alto comprime tudo, apaga a palhetada e soa embolado quando entra o resto da banda.

- Aumente o **Gain** do amp até o som ficar como você quer… e depois **volte um pouco**.
- Para distorcer mais sem embolar, use **estágios**: um pouco de ganho no pedal, um pouco no amp. Dois ganhos médios soam melhor que um ganho no máximo.
- O truque clássico do blues e do rock: **Green Screamer com Drive baixo e Level alto** na frente de um amp já quebrando. Ele não distorce sozinho; ele aperta o grave e empurra o médio para o amp. É o preset **Texas Pride Blues**.

**Exercício:** abra o **Brit 800**, Gain no máximo, e grave um riff com **Gravar**. Depois baixe o Gain para uns 60%, ligue o Green Screamer (Drive baixo, Level alto) e grave de novo. Ouça os dois. O segundo costuma soar mais pesado na mixagem, mesmo com menos ganho.

---

## Aula 3 · O amplificador

- **Comece com tudo ao meio-dia** (os knobs apontando para cima). Mexa a partir daí.
- O EQ do amp **não é um equalizador gráfico**. Bass, Middle e Treble conversam entre si: subir um muda os outros. Por isso vale mexer de ouvido, não por número.
- **Alto ganho pede Bass contido.** Grave demais antes da distorção vira lama. Se faltar peso, ajuste o grave **depois** (no gabinete ou no Studio EQ).
- **Sag** imita a fonte do amp cedendo quando você ataca forte: mais Sag, mais "macio" e com mais resposta à palheta. Menos Sag, mais firme e rápido, bom para metal. Ele não aumenta o volume; para ouvir, toque um acorde forte e deixe soar.
- **Power Master** é o quanto a parte de potência trabalha (e distorce). **Output** é só o volume final. Se o som está bom mas alto demais, mexa no **Output**.
- Cada amp tem uma cara:
  - limpos: **American Clean**, **Chime 30** (brilho britânico), **Brit 200**;
  - crunch: **Tweed '59**, **Brit 45**, **Brit Silver**;
  - alto ganho: **Brit 800**, **Modern Hi-Gain**, **Ironheart 120**;
  - **NAM Model** carrega capturas de amp reais (arquivos `.nam`).

**Exercício:** com o **Chime 30**, toque arpejos. Gire só o Treble de 0 ao máximo, depois só o High Cut. Repare que o Treble muda o caráter (antes da distorção) e o High Cut só corta o chiado (no final).

---

## Aula 4 · Comparar no mesmo volume

O ouvido sempre prefere o som **mais alto**, mesmo quando ele é pior. Então:

- Ao comparar dois ajustes, iguale o volume pelo **Output** do amp ou pelo **OUT** (canto de baixo à direita).
- O medidor de **LUFS** mostra o volume que o ouvido sente. Os presets de fábrica ficam todos em **−18 LUFS**: dá para trocar de um limpo para um distorcido sem susto.

**Exercício:** suba o Output de um preset em 3 dB e compare com o original. Provavelmente o mais alto vai parecer "melhor". Agora iguale e compare de novo.

---

## Aula 5 · Gabinete e microfone

O gabinete é o filtro **mais forte** da cadeia inteira. Trocar a caixa muda mais o som do que trocar o pedal.

- **Brit 4×12 Closed** e **V30 4×12**: fechados, para rock e metal. O Brit é macio em cima; o V30 tem grave fundo e mais presença.
- **Open 1×12 American**: aberto, grave solto, ótimo para limpos.
- **Chime 2×12**: aberto, grave leve e agudo aberto, para limpos com brilho e blues no limite.
- **Tweed 4×10**: aberto, médio-grave cheio e topo escuro.
- **Studio 2×12**: compacto, grave curto e topo discreto.
- **Carregar IR**: troque a caixa por uma IR `.wav` sua. IR é a "foto" de uma caixa gravada com um microfone num ponto. Bibliotecas de IR costumam vir com o nome do falante e do microfone ("V30 SM57 cap edge").
- **Carregar mic B**: um segundo microfone na mesma caixa, como em estúdio. Comece com **Mic B** em 30 a 50%. Se o som ficar fino ou oco, os dois microfones estão brigando na fase: mexa no **Atraso B** ou ligue a **Fase B**.
- **Timbre do mic**: para IRs que medem **só o microfone**, sem alto-falante (como as da biblioteca MicIRP). Ele entra **depois** da caixa e muda o "microfone" que gravou o som. Um microfone de fita escurece; um dinâmico de bumbo, como o D12, corta grave e empurra o médio.

> IR de caixa vai em **Carregar IR** ou **mic B**. IR só de microfone vai em **Timbre do mic**. Trocar os lugares deixa o som áspero.

**Exercício:** com o mesmo amp e o mesmo riff, passe pelas quatro caixas. Depois escolha uma e teste um mic B. Anote qual combinação você preferiu.

---

## Aula 6 · Delay e reverb sem embolar

- **Mix baixo.** Se você **percebe** o reverb sozinho, provavelmente está alto demais. Ele deve fazer falta quando desliga, não aparecer quando liga.
- **Delay no tempo da música.** Conta rápida:
  - semínima: `60000 ÷ BPM` (a 120 BPM, 500 ms);
  - colcheia pontuada: semínima × 0,75 (a 120 BPM, 375 ms). É o eco "galopando" do preset **Streets Dotted Eighth**.
- **Pre-Delay** no reverb (Plate Reverb, Hall) separa a nota do reverb: 20 a 40 ms deixam a palhetada clara.
- **Low Cut** no reverb tira o grave da cauda, e o som fica limpo mesmo com reverb longo.
- Estéreo: **Ping-Pong Delay**, **Stereo Hall**, **Stereo Chorus** e **Auto Pan** abrem o som para os lados. Ouça de fone.

**Exercício:** abra o **Streets Dotted Eighth**, ligue o metrônomo em 125 BPM e toque colcheias simples. O eco preenche os buracos. Mude o tempo do delay para 500 ms e sinta a diferença.

---

## Aula 7 · Pós-produção: o acabamento

Os presets de fábrica terminam como numa mixagem. Você pode fazer o mesmo:

1. **Studio EQ** ou **Channel Strip**:
   - **corte o subgrave** (HPF em 80 a 100 Hz): a guitarra não precisa dele, e ele só ocupa espaço;
   - **tire a lama** com um corte suave entre 200 e 400 Hz;
   - **abra a presença** em 2 a 4 kHz, se o som estiver escondido;
   - **feche o chiado** com corte acima de 8 a 10 kHz.

   Corte antes de reforçar: cortar o que sobra soa mais natural do que reforçar o que falta.
2. **Studio Compressor**: em som limpo, segura a dinâmica. Em som distorcido, use **Mix baixo** (o amp já comprime).
3. **Maximizer** por último, com teto em **−1 dB**, para nada estourar.

**Exercício:** monte um som sem nenhum pós. Grave. Adicione Studio EQ (só HPF em 90 Hz e corte de 3 dB em 300 Hz). Grave de novo e compare no mesmo volume.

---

## Aula 8 · Dois amps e caminhos paralelos

Com **Split**, **Caminho** e **Merge** dá para rodar dois sons ao mesmo tempo. Uso clássico: um amp de alto ganho num caminho e outro mais médio no outro, para um completar o que falta no outro. É o preset **Sandman Dual Amp**.

- Comece com os dois caminhos no mesmo volume.
- Se somar e o som afinar, é fase entre as caixas: troque a caixa de um lado.

**Exercício:** abra o Sandman Dual Amp e use o solo de caminho para ouvir cada amp sozinho. Depois os dois juntos.

---

## Aula 9 · Cenas e presets

- **Salvar** guarda a cadeia inteira, com os nomes das IRs usadas.
- **Cenas** (teclas **1 a 4**) mudam valores dentro do mesmo preset, sem trocar a cadeia. Exemplo: Limpo, Crunch, Base e Solo no mesmo rig. Veja o preset **Quatro Cenas**.
- Solo costuma pedir: um pouco mais de ganho, **+2 a 3 dB de volume** e mais delay.

**Exercício:** monte um preset com duas cenas, base e solo. Na cena de solo, suba o Level do drive e o Mix do delay.

---

## Receitas para começar

Pontos de partida, não regras. Ajuste ao seu ouvido e à sua guitarra.

| Som | Cadeia | Dicas |
|---|---|---|
| **Limpo brilhante** | Orange Squeeze → Chime 30 → (loop: Analog Echo) → Open 1×12 → Studio EQ | Treble alto, Bass contido. Delay em colcheia pontuada, Mix baixo. |
| **Limpo encorpado** | Orange Squeeze → American Clean → (loop: Spring Room) → Open 1×12 | Bass e Middle ao meio-dia. Compressor leve. |
| **Crunch blues** | Green Screamer → Tweed '59 ou Brit 45 → Open 1×12 | Drive baixo, Level alto no pedal. Ganho do amp onde a palheta forte quebra e a leve limpa. |
| **Rock clássico** | Brit 45 → (loop: Analog Echo) → Brit 4×12 Closed → Studio EQ | Gain alto, Middle alto. Eco curto (100 a 150 ms) com uma repetição. |
| **Metal moderno** | Noise Gate → Green Screamer → Modern Hi-Gain → Brit 4×12 Closed ou V30 4×12 → Studio EQ | Pedal com Drive zero e Level alto. Bass do amp baixo. HPF em 90 a 100 Hz. Sag baixo. |
| **Ambiente** | Clean Boost → American Clean → (loop: Stereo Chorus, Ping-Pong Delay, Plate Reverb) → Studio 2×12 | Reverb longo com Pre-Delay e Low Cut. Delay com mais repetições, Mix baixo. |
| **Lo-fi e esquisito** | Bit Crusher ou Ring Modulator → Brit 200 → Spring Room | Mix do efeito pela metade para não perder a nota. |

---

## Erros comuns

- **Ganho demais.** Volte 20%.
- **Grave demais antes da distorção.** Corte antes, compense depois.
- **Reverb e delay altos demais.** Se você nota, está alto.
- **Comparar em volumes diferentes.** O mais alto sempre engana.
- **Ajustar sozinho e alto demais.** O som que brilha sozinho muitas vezes some na banda. Toque junto com uma faixa (**Prática**) antes de decidir.
- **Mexer em tudo de uma vez.** Uma coisa por vez.

## Checklist de um timbre pronto

- [ ] Guitarra afinada e IN ajustado.
- [ ] Palhetada leve limpa e palhetada forte quebra (quando a ideia é crunch).
- [ ] Notas graves firmes, sem lama.
- [ ] Agudos sem chiado nem "abelha".
- [ ] Delay e reverb que fazem falta quando desligam.
- [ ] Testado junto com uma faixa, não só sozinho.
- [ ] Volume perto de −18 LUFS, igual aos outros presets.
- [ ] Salvo, com cenas se precisar.
