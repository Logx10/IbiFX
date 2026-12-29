# Plano da aba Prática

Comparação feita em 29/12/2026 lendo o código do IbiFX e do SoundCraft (MIT ou Apache-2.0). O
SoundCraft não foi aberto nem testado. A Etapa 1 está pronta; falta ouvir com a guitarra.

## Decisão sugerida

Melhorar a Prática do IbiFX com partes do SoundCraft, sem trazer o estúdio inteiro. Ele é feito em
Rust com egui, e o nosso em C++ com React: a tela não encaixa, mas os algoritmos podem ser
portados. `TimeStretch` e `DrumMachine` já vieram de lá, com a licença em
`third_party/SOUNDCRAFT_DSP_LICENSE-MIT`.

## O que temos e o que falta

| | IbiFX hoje | SoundCraft |
|---|---|---|
| Abrir áudio | WAV, MP3 e FLAC, em estéreo | WAV, AIFF, FLAC, MP3, OGG, AAC, em estéreo |
| Ver a música | Forma de onda com zoom e linhas de batida | Forma de onda com zoom |
| Tocar junto | Trecho arrastado e preso às batidas, contagem, 50 a 100% da velocidade | Seleção, repetição e mapa de tempo |
| Cortar | Não | Cortar, separar, emendar e fades |
| Gravar | DI e processado, ou a sessão misturada num arquivo | Tomadas, regravação de um trecho |
| BPM | Detecta ao abrir a música; ou digitar e Tap | Detecta e estica o áudio |

A Prática só existe no motor nativo. No navegador, `AudioSession.tools` é nulo.

Trocar de faixa ou de velocidade ainda para o áudio por um instante, só na troca: ler o arquivo,
achar o BPM e recalcular rodam com o som ligado.

## Etapa 1: tocar junto

1. **Feito.** MP3 e FLAC, com os decodificadores do miniaudio (`src/platform/TrackReader.h`).
2. **Feito.** Faixa em estéreo, guardada como centro e diferença entre os lados. Mais devagar, os
   dois usam os mesmos recortes. "Gravar tudo" também passou a gravar em estéreo.
3. **Feito.** Forma de onda (`TrackWave.tsx`): clicar vai até o ponto, arrastar marca o trecho, as
   bordas podem ser puxadas e a roda do mouse aproxima.
4. **Feito.** Detecção de BPM ao abrir a música, com ÷2, ×2 e “Tempo 1 aqui”.
5. **Feito.** Metrônomo e bateria na grade da música, seguindo a velocidade.
6. **Feito.** Contagem de quatro batidas antes de a música entrar, na grade dela.

Sobre o BPM: o detector está em `src/TempoDetector.h`. Do SoundCraft veio só
a detecção de ataques; o andamento sai da repetição deles ao longo da música. Nas levadas da bateria
do IbiFX, de 84 a 133 BPM, o erro ficou abaixo de 0,02 BPM. Fora dessa faixa ele pode responder a
metade ou o dobro, por isso a tela tem os botões ÷2 e ×2. Ele não sabe qual batida é o "1" do
compasso, e em gravação ao vivo devolve a média (`steady = false`) e a lista de batidas.

A duração das notas, para sincronizar ecos e modulações, está em `src/NoteValue.h`. Falta a
opção Sync e guardar a nota no preset. Decidido: o Sync fica só no painel de regulagem, ao lado do
Time ou Rate, como opção da interface. O desenho e o modelo 3D dos pedais não mudam.

## Etapa 2: gravar por cima

1. A guitarra como pista ao lado da música, gravada em DI para poder trocar o timbre depois.
2. Várias tomadas, com escolha da melhor.
3. Cortar começo e fim sem alterar o arquivo original, com fade curto para não estalar.
4. Ajustar o atraso da gravação, compensando a latência da interface.
5. Exportar a mistura ou só a guitarra.

## Etapa 3: produção completa

Música com várias pistas fica no SoundCraft, com o IbiFX como plugin CLAP. O plugin tem hoje três
timbres fixos; ver [Plano de unificação](plano-unificacao-soundcraft-ibifx.md).

## Antes de começar

Juntar primeiro o Studio do Windows que está no PC de casa: a etapa 1 mexe nos mesmos arquivos
(`apps/engine/NativeHost.cpp`, `apps/web/src/audio/PracticePanel.tsx`). Ver
[Trazer para outra máquina](atualizar-outra-maquina.md).
