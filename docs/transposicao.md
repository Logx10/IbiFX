# Transposição

Marco 14 do [plano do DSP](plano-evolucao-dsp.md). O módulo `PitchShifter`
muda a altura da guitarra em semitons, de uma oitava abaixo a uma acima.
O uso principal é afinar meio tom ou um tom abaixo sem mexer nas tarraxas.

## Na biblioteca

| Equipamento | Semitons | Mix | Para quê |
| --- | ---: | ---: | --- |
| Transpositor | −1 | 1 | Afinação em Mi bemol; gire até −12 ou +12 |
| Oitava Abaixo | −12 | 0,5 | Uma cópia grave por baixo do som original |

Os dois ainda não têm arte. Eles aparecem na biblioteca como cards de
texto, na família Transposição. Clicar põe o efeito no rig (um pedal entra
antes do amp selecionado), e arrastar funciona como nos outros cards.
Os outros efeitos do motor sem arte (delays e reverbs de rack, EQs e
limitador) também passaram a aparecer na biblioteca.

## Como funciona

Um atraso que cresce enquanto o som passa faz a leitura andar mais devagar
que a escrita, e o som sai mais grave. Se o atraso diminui, sai mais agudo.
O método não detecta a nota tocada, então funciona com acordes.

O atraso não pode crescer para sempre. Ele varre uma janela de 20 ms e
volta ao começo. Duas cabeças de leitura, defasadas de meia janela, se
revezam com pesos sen² e cos², e cada uma salta quando o seu peso é zero.

No salto, a cabeça procura, a até 4 ms do ponto nominal, a posição em que
o trecho recente mais se parece com o da outra cabeça (correlação
normalizada). Sem isso, as duas tocariam a mesma onda em fases diferentes
e o som pulsaria a cada troca.

Com 0 semitons, o módulo vira um atraso fixo do mesmo tamanho. Por isso a
latência do caminho não muda ao girar o knob.

## Medições

48 kHz, testes em `tests/test_pitch_shifter.cpp`.

| Medida | Resultado |
| --- | --- |
| Latência declarada | 676 amostras (14,1 ms); com 0 semitons o impulso sai exatamente nela |
| Nota de 220 Hz em −12, −2, −1, +5, +7 e +12 | a original cai mais de 60 dB; meio tom acima e abaixo do alvo, mais de 40 dB; nível ±0,01 dB |
| Acorde de três notas, −2 semitons | as três notas descem; a mais fraca fica 17 dB acima da original mais forte; nível −1 dB |
| Mix 0,5 a −12 | oitava e original no mesmo nível (0,01 dB) |
| Ataque, −1 semitom | chega em 16,8 ms; a maior repetição fica 24 dB abaixo |
| Ataque, +12 | chega em 16,9 ms com uma repetição do mesmo nível 5 ms antes |
| Girar de 0 para −2 com a nota soando | nenhum salto maior que o da própria onda |
| WASM × nativo, com transposição e oitava | erro máximo −111 dB do RMS |
| Custo por bloco de 128 (M4, Release) | média de 1,3 a 4,2 µs; pior bloco ~100 µs (busca do salto), 4% do orçamento |

## O que se ouve

Para baixo, que é o uso de afinação, um trecho curto é pulado a cada troca
e os ataques ficam limpos.

Para cima, o método precisa tocar cada trecho mais de uma vez: um ataque
forte sai duas vezes, com 5 ms entre elas. Abaixo de ~10 ms o ouvido funde
as duas num ataque só, um pouco mais largo. Num solo rápido oitava acima,
isso pode soar áspero.

Em notas abaixo de ~120 Hz (cordas soltas graves), o período é maior que a
busca e o alinhamento é parcial: as trocas podem ser ouvidas como uma leve
ondulação.

Com mix entre 0 e 1 e 0 semitons, o original sem atraso soma com a cópia
atrasada em 14 ms e o resultado é um filtro pente. Para dobrar o som sem
mudar a altura, use um chorus.

## Falta

- Escutar com guitarra e interface reais: notas soltas, acordes abertos,
  palhetada abafada e bends, principalmente a −1, −2 e −12.
- Um modo de baixa latência para afinação (janela menor) e uma arte para o
  Transpositor.
