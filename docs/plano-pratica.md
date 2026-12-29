# Plano da aba Prática

Comparação feita em 29/12/2026 lendo o código do IbiFX e do SoundCraft (MIT ou Apache-2.0). Nada
deste plano foi implementado. O SoundCraft não foi aberto nem testado.

## Decisão sugerida

Melhorar a Prática do IbiFX com partes do SoundCraft, sem trazer o estúdio inteiro. Ele é feito em
Rust com egui, e o nosso em C++ com React: a tela não encaixa, mas os algoritmos podem ser
portados. `TimeStretch` e `DrumMachine` já vieram de lá, com a licença em
`third_party/SOUNDCRAFT_DSP_LICENSE-MIT`.

## O que temos e o que falta

| | IbiFX hoje | SoundCraft |
|---|---|---|
| Abrir áudio | Só `.wav`, somado em mono | WAV, AIFF, FLAC, MP3, OGG, AAC, em estéreo |
| Ver a música | Barra de posição | Forma de onda com zoom |
| Tocar junto | Trecho A–B, 50 a 100% da velocidade | Seleção, repetição e mapa de tempo |
| Cortar | Não | Cortar, separar, emendar e fades |
| Gravar | DI e processado, ou a sessão misturada num arquivo | Tomadas, regravação de um trecho |
| BPM | Digitar ou Tap | Detecta e estica o áudio |

A Prática só existe no motor nativo. No navegador, `AudioSession.tools` é nulo.

Problemas do que já existe:

- `PracticeSession::adoptTrackSpeed` reajusta a posição e o trecho, mas não o BPM. Com a faixa mais
  lenta, metrônomo e bateria ficam no andamento antigo.
- Não há como dizer onde cai a primeira batida da música.
- Trocar de faixa ou de velocidade para o áudio por um instante.

## Etapa 1: tocar junto

1. MP3 e FLAC. O miniaudio já traz os decodificadores; hoje estão desligados por
   `MA_NO_DECODING` em `src/platform/miniaudio_impl.cpp`. Decodificar fora da thread de áudio.
2. Faixa em estéreo. O `timeStretch` precisa usar os mesmos recortes nos dois canais, como o
   original, para não estragar a imagem estéreo.
3. Forma de onda na tela, com zoom, e arrastar para marcar o trecho.
4. Detecção de BPM e ajuste da primeira batida, com correção manual, dobro e metade.
5. Metrônomo e bateria seguindo a velocidade da faixa.
6. Contagem antes de começar.

Sobre o BPM: o detector está pronto em `src/TempoDetector.h`, ainda sem tela. Do SoundCraft veio só
a detecção de ataques; o andamento sai da repetição deles ao longo da música. Nas levadas da bateria
do IbiFX, de 84 a 133 BPM, o erro ficou abaixo de 0,02 BPM. Fora dessa faixa ele pode responder a
metade ou o dobro, por isso a tela precisa dos botões ÷2 e ×2. Ele não sabe qual batida é o "1" do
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
