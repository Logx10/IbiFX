# Gabinete com dois microfones

Em estúdio, é comum gravar o mesmo alto-falante com dois microfones, por
exemplo um dinâmico colado na tela e um de fita ou condensador mais longe.
O `Cabinet` faz o mesmo com duas IRs: o mic A, que já existia, e um mic B
opcional.

    molhado = (1 − Mic B) · A + Mic B · (±B atrasado)

| Controle | Faixa | O que faz |
| --- | --- | --- |
| Mix | 0 a 1 | Quanto do gabinete entra na saída, como antes. |
| Mic B (`blend`) | 0 a 1 | 0 é só o mic A, 1 é só o mic B. Padrão 0,5. |
| Atraso B (`offset`) | −1 a 1 ms | Positivo atrasa B; negativo atrasa A. 1 ms ≈ 34 cm. |
| Fase B (`invert`) | Normal ou Invertida | Inverte a polaridade de B. |

Sem mic B, os três controles novos não fazem nada, ficam escondidos nas
interfaces e o custo é o de antes. Com mic B, o gabinete faz duas
convoluções. Os controles têm rampa de 20 ms; a troca de polaridade passa
por zero, sem estalo.

Cada IR é normalizada sozinha (`normalizeImpulseResponseLevel`), então os
dois microfones chegam no mesmo volume, e cada uma é convertida para a taxa
do motor como a IR principal.

## O risco: cancelamento de fase

Dois microfones captam o mesmo som com tempos e fases diferentes. Somados,
reforçam algumas frequências e cancelam outras, como um filtro pente. Um
pouco disso é o timbre de um par. Muito deixa o som magro.

`micblend::analyze` (`src/MicBlend.h`) mede a mistura:

- **Perda por banda.** Em terços de oitava de 80 Hz a 8 kHz, compara a
  mistura real com a soma ideal das magnitudes, (1 − b)·|A| + b·|B|, que é o
  que se teria se os dois chegassem sempre em fase. Mostra a pior banda.
- **Correlação**, de −1 a 1, na mesma faixa. Cada bin pesa 1/f, para que
  cada oitava conte o mesmo e o grave, onde o cancelamento mais se ouve, não
  perca para os agudos.
- **Sugestão.** O atraso (em passos de 0,01 ms, dentro de ±1 ms) e a
  polaridade de B que dão a maior correlação.

O desktop mostra a medida embaixo do gabinete, calculada numa thread de
fundo a partir dos arquivos. Até 3 dB de perda na pior banda aparece como
"fase ok". O botão **Alinhar** aplica a sugestão e só aparece quando ela
sobe a correlação em pelo menos 0,02. Às vezes o pente é o timbre que se
quer; alinhar é uma opção, não uma correção automática.

`ibifx_mic_blend_audit` mede todos os pares de uma pasta de gabinete:

```sh
build-rt/ibifx_mic_blend_audit "irs/Marshall JCM800 G12-65 4x12A"
```

## Medição com IRs reais

Pares do pacote JCM800 G12-65 4x12A da Tone Factor, a 48 kHz, mistura
50/50, sem ajuste:

| Par | Pior banda | Correlação | Sugestão | Correlação alinhada |
| --- | --- | --- | --- | --- |
| 017 Tube + 421 | −1,5 dB em 80 Hz | 0,74 | B +0,03 ms | 0,75 |
| 017 Tube + 57 | −1,4 dB em 80 Hz | 0,77 | B +0,03 ms | 0,79 |
| 421 + 57 | −0,1 dB em 5,1 kHz | 0,99 | nenhuma | 0,99 |

O pacote já vem alinhado: nenhum par perde mais que 1,5 dB numa banda, e a
sugestão ganha no máximo 0,02 de correlação. No primeiro par, alinhar pela
correlação piora a banda de 80 Hz em 0,4 dB. Por isso o botão exige um
ganho real. As duas IRs de fábrica, sintéticas, correlacionam 0,99.

## Origem das IRs

| IR | Origem | Licença | No repositório |
| --- | --- | --- | --- |
| `irs/Factory/Brit 4x12.wav`, `Open 1x12.wav` | Sintéticas, geradas por `tools/generate_factory_irs.py`: passa-alta e dois passa-baixas de 1ª ordem. Não são capturas de gabinete nem de microfone. | Do IbiFX | Sim |
| As outras seis de `irs/Factory/` | Sintéticas, do mesmo script: simulam a caixa, os falantes e o microfone. Ver [Caixas de fábrica](caixas-de-fabrica.md). | Do IbiFX | Sim |
| `irs/Marshall JCM800 G12-65 4x12A/*.wav` | [Pacote da Tone Factor](https://www.tonefactor.co/product-page/83-marsh-800-g12-65-4x12a-xr-ir-pack), capturas de um 4×12. A cópia local tem três microfones. | Comercial, sem redistribuição | Não |
| `irs/Celestion Vintage30 - Cenzo Townshend Mix/*.wav` | [Download da Celestion](https://www.celestionplus.com/free-download/), uma IR já mixada de vários microfones. | Proíbe redistribuir sem autorização | Não |

Os testes não usam nenhuma IR de terceiros: geram ruído com decaimento em
arquivos temporários.

## Aproximações

- **Soma de duas capturas.** A mistura soma duas IRs gravadas em separado.
  Funciona como o par real se as duas foram capturadas com o mesmo sinal e
  o mesmo alto-falante. Misturar IRs de gabinetes diferentes é possível, mas
  não corresponde a nenhuma gravação.
- **Atraso fracionário linear.** O Atraso B interpola entre duas amostras.
  Meia amostra perde 0,5 dB em 5 kHz e 1,2 dB em 8 kHz a 48 kHz. Nessa
  faixa a IR de um gabinete já caiu muito. A análise usa a fase exata, sem
  essa perda.
- **Sem sala e sem vazamento.** Cada IR traz só o que o microfone captou
  naquela posição. Não há interação entre os microfones além da soma.
- **A latência não muda.** O Atraso B é um atraso acústico intencional: não
  entra em `latencySamples()` e não é compensado (veja
  [Compensação de latência](latency-compensation.md)).

## Onde está

- Núcleo: `Cabinet` (`loadSecondImpulseResponseFile`, `micBlendReport`),
  `src/MicBlend.h`, `src/FractionalDelay.h`.
- Preset: formato 4, linha `ir2 <caminho>` no módulo Cabinet. Cenas
  antigas ganham os controles novos com os valores do próprio preset
  (`preset::completeScenes`).
- Desktop: combo **Mic B** com as outras IRs do catálogo (as do mesmo
  gabinete primeiro), a medida de fase e o botão **Alinhar**.
- Web: **Carregar mic B** embaixo do gabinete. Os controles B aparecem com o
  arquivo escolhido. O preset guarda o nome do arquivo (`micBName`), como
  faz com a IR principal. A web ainda não mostra a medida de fase.

## Testes

`tests/test_dual_mic_cabinet.cpp`:

- blend 0 e 1 dão cada microfone sozinho; 0,5 dá a média;
- sem mic B, os controles novos não mudam nada;
- o mesmo microfone invertido cancela, e a análise mostra correlação −1;
- um mic B 10 amostras mais longe: a análise acha −0,21 ms, e com esse
  atraso a saída é o mic A atrasado, sem perda;
- dois microfones a 0,5 ms: o pior vale cai na banda de 1 kHz;
- girar os três controles juntos não estala (sem a rampa, o teste falha);
- o preset guarda o mic B, a cópia estéreo leva junto, e um arquivo ausente
  vira um microfone sem perder o caminho;
- uma cena antiga, só com Mix, ganha os controles novos.

`web-wasm.test.mjs` confere a mistura no motor WASM e a recusa de mic B fora
de gabinete. `web-presets.test.mjs` confere a ida e volta do `ir2`.
