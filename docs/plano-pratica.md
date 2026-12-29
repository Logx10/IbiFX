# Plano da aba Prática

Comparação feita em 29/12/2026 lendo o código do IbiFX e do SoundCraft (MIT ou Apache-2.0). O
SoundCraft não foi aberto nem testado. As etapas 1 e 2 e o plugin da etapa 3 estão prontos; falta
ouvir com a guitarra e abrir o plugin num DAW.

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
| Cortar | Separar, aparar, apagar e juntar pedaços da guitarra gravada, com desfazer, sem mexer no arquivo | Cortar, separar, emendar e fades |
| Gravar | Guitarra seca em tomadas ao lado da música, exportação; DI e processado; sessão misturada | Tomadas, regravação de um trecho |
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

1. **Feito.** A guitarra é uma pista embaixo da música, gravada seca. Tocando de volta, ela entra no
   lugar da guitarra e passa pelos pedais e pelo amp de agora (`src/GuitarLane.h`).
2. **Feito.** Várias tomadas, com escolha de qual toca. Com um trecho repetindo, cada volta vira uma
   tomada; a última, cortada no meio, só fica se passou da metade.
3. **Feito.** Cortar no cursor, puxar as bordas, apagar pedaços e trocar a tomada de cada um, com desfazer
   e refazer. Cada borda livre tem fade de 5 ms, e uma emenda sem mudança não altera o som. O arquivo não muda.
4. **Feito.** O atraso dos buffers de entrada e saída e o da cadeia são descontados sozinhos. O
   controle "Adiantar" acerta o resto, que depende da interface de áudio.
5. **Feito.** Exportar a mistura ou só a guitarra, por uma cópia do rig, sem parar o som.

As tomadas ficam na pasta de gravações: um `.wav` de 24 bits com a guitarra seca e um `.json` com o
lugar dela na música. A montagem dos pedaços fica em `<música> <segundos>s montagem.json`. Abrir a mesma música (nome e duração iguais) traz tudo de volta. "Descartar" tira a tomada da
lista, mas o `.wav` continua na pasta.

Limites de hoje:

- Cada tomada só toca na velocidade em que foi gravada. Escolher uma feita a 70% muda a música para 70%.
- Cabem 30 minutos de guitarra por música na memória. Uma repetição grava até 10 minutos seguidos.
- Dois pedaços não tocam ao mesmo tempo, e a guitarra gravada substitui a ao vivo enquanto a música anda.

### Atalhos

Valem com a Prática aberta e uma música carregada. O botão "Atalhos" (ou `?`) mostra a lista.

| Tecla | O que faz |
|---|---|
| Espaço | Tocar e pausar |
| R | Gravar a guitarra e parar |
| Enter ou Home | Voltar ao começo |
| ← → | Uma batida; com Shift, um compasso |
| C | Cortar no cursor |
| [ e ] | Aparar o começo ou o fim até o cursor |
| Delete | Apagar o pedaço escolhido |
| ↑ ↓ | Trocar a tomada do pedaço |
| ⌘Z e ⇧⌘Z (Ctrl+Z e Ctrl+Y) | Desfazer e refazer |
| I e O | Marcar o começo e o fim do trecho |
| L | Repetir o trecho |
| M | Ouvir ou calar a guitarra gravada |
| K | Metrônomo |
| + − Z | Aproximar, afastar, ver o trecho ou tudo |
| Esc | Soltar a seleção ou fechar |

Os números de 1 a 4 continuam chamando as cenas. A tabela está em `apps/web/src/audio/practiceKeys.ts`.

## Etapa 3: produção completa

Música com várias pistas fica no SoundCraft ou em outro DAW, com o IbiFX como plugin CLAP.

1. **Feito.** O IbiFX completo como plugin, com automação, estado no projeto, cenas por MIDI,
   qualquer taxa e bloco: [Plugin CLAP](plugin-clap.md).
2. **Feito no macOS.** A mesma tela do Studio na janela do plugin.
3. Falta abrir num DAW de verdade, a janela no Windows e o instalador.

## Antes de começar

Juntar primeiro o Studio do Windows que está no PC de casa: a etapa 1 mexe nos mesmos arquivos
(`apps/engine/NativeHost.cpp`, `apps/web/src/audio/PracticePanel.tsx`). Ver
[Trazer para outra máquina](atualizar-outra-maquina.md).
