# Referência de usabilidade: AmpliTube 5

Observação do AmpliTube 5 (versão Custom Shop) em 22/12/2026, feita só
olhando a janela, sem acessar código ou arquivos dele. O objetivo é
entender como ele mostra os conceitos ao músico e decidir o que adaptar
no IbiFX. Arte, nomes de modelos e marca deles não entram aqui, segundo a
política de arte do projeto. As capturas ficaram fora do repositório.

Alguns pontos não foram verificados. Os quatro botões de topologia não
foram abertos. Um aviso de "recurso disponível só no AmpliTube 5" apareceu
ao explorar o gabinete, e não sabemos qual clique o gerou. Também não
abrimos os nós "→" da cadeia.

## Como a tela se organiza

A janela tem quatro zonas fixas que nunca trocam de lugar:

| Zona | Conteúdo | Comportamento |
| --- | --- | --- |
| Palco, no alto à esquerda | O equipamento selecionado em tamanho grande | Muda conforme a seleção: pedaleira, amp, gabinete, rack, navegador de presets, looper ou modo ao vivo |
| Mapa da cadeia, embaixo | A cadeia inteira em miniatura, da entrada à saída | Sempre visível, inclusive com o navegador de presets aberto |
| Biblioteca, à direita | Modelos agrupados por tipo, com busca | Acompanha a seleção: troca de categoria e destaca o modelo em uso |
| Barras de cabeçalho e rodapé | Preset, gravação, looper e modo ao vivo no alto; medidores, afinador, metrônomo, transporte, BPM e tom embaixo | Fixas |

A seleção comanda tudo. Clicar no amp do mapa põe o amp no palco, abre a
categoria de amps na biblioteca e destaca o modelo atual. Clicar no
gabinete abre a biblioteca de gabinetes, com as subabas Alto-falante,
Microfone e Sala. O músico nunca precisa procurar a categoria certa.

## Conceitos e como aparecem

**Seções nomeadas.** A cadeia é uma sequência de seções: pedais antes do
amp, amp, efeitos no loop do amp, gabinete, rack e mixer de saída. O
palco mostra a seção inteira. Todos os pedais aparecem juntos sobre um
piso de madeira, e o rack aparece como uma moldura com bastidores vazios.
Os espaços vazios convidam a preencher. O loop do amp aparece no mapa como
um fio que sai de baixo do amp e volta mais adiante.

**Slot com seletor.** Embaixo de cada equipamento do palco há uma barra
com liga/desliga, nome e setas ▲▼. As setas trocam o modelo dentro do mesmo
lugar da cadeia. Escolher outro modelo na biblioteca também substitui o
modelo selecionado, sem remover e inserir de novo.

**Gabinete em três camadas.** Alto-falante, microfone e sala são abas
separadas. Na aba de alto-falantes, cada cone de uma caixa 4×12 é
selecionável, e há um texto curto sobre o modelo. Os microfones aparecem
em pedestais diante da caixa, e os microfones de sala ficam acima. Um
mixer em linhas reúne Mic 1, Mic 2, Sala, Bus e DI. Cada linha tem Mudo,
Solo, Ø, volume, pan (largura na sala) e medidor.

**Presets por facetas.** O navegador ocupa o palco, e o mapa continua
visível. À esquerda ficam as fontes (todos, favoritos, coleções). No meio
ficam facetas por tags: caráter do som (Clean, Crunch, Hi-Gain, Lead,
Fuzzy), gênero, instrumento, tipo de instrumento, posição e tipo de
captador e parte da música. À direita ficam a lista com estrelas de
favorito e a contagem de resultados.

**Modo ao vivo.** Um botão transforma o palco em blocos grandes numerados
(001, 002…) com o nome do preset, para trocar no palco a distância. A
cadeia do mapa se resume ao essencial.

**Prática integrada.** O looper vira um equipamento no palco, com duas
pistas, metrônomo e controle global. O rodapé mantém afinador, metrônomo,
BPM com tap, compasso, gravador, velocidade de reprodução e tom sempre à
mão.

**Topologias prontas.** Quatro botões ao lado do mapa sugerem modelos de
rota: série, divisões em pontos diferentes e duas cadeias paralelas. Não
foram abertos nesta observação.

## Comparação com o IbiFX web

| Aspecto | AmpliTube | IbiFX hoje |
| --- | --- | --- |
| Biblioteca e seleção | A biblioteca segue a seleção e destaca o modelo em uso | A categoria fica onde o usuário deixou; o card só abre uma prévia |
| Trocar modelo | Setas ▲▼ ou clique na biblioteca substituem no lugar | É preciso remover e inserir de novo |
| Organização da cadeia | Seções nomeadas, com espaços vazios visíveis | Lista livre; só a pedaleira agrupa os pedais |
| Rotas | Topologias prontas e loop do amp | Split, Caminho e Merge peça por peça, com mixer por caminho; loop de efeitos nos amps com potência |
| Mixer | Linhas com Mudo, Solo, Ø, volume, pan e medidor | Faixas com Mudo, Ø, Level e Pan; sem solo nem medidor |
| Gabinete | Alto-falante, dois microfones, sala e DI | IR por caixa; microfones só no plano (marco 13) |
| Presets | Facetas por tags, favoritos e coleções | Abrir e salvar com cenas desde o marco 9, sem navegador nem tags |
| Palco ao vivo | Blocos grandes de presets | Cenas de 1 a 4 só no desktop |
| Prática | Looper, metrônomo, BPM e tom no rodapé | Rodapé com IN, HP e OUT; prática só no desktop |

## O que trazer, por prioridade

1. **Biblioteca guiada pela seleção.** Ao selecionar um item da cadeia,
   abrir a categoria dele e destacar o modelo. Clicar em outro modelo
   oferece "Substituir", preservando a posição e, quando as chaves
   coincidem, os valores. Acrescentar setas ▲▼ na barra do equipamento.
   É uma mudança só no React.
2. **Mixer em linhas.** Reorganizar o editor de caminhos no formato de
   console, com Mudo, Solo, Ø, volume, pan e medidor por linha. O solo
   já existe no núcleo (`SetSolo`) e falta expô-lo em `RigBindings`. Os
   medidores por caminho exigem picos por marcador no motor.
3. **Topologias prontas.** Um menu de rotas que insere estruturas
   preenchidas, como "Dois amps em paralelo" ou "Wet/dry", sobre o mesmo
   Split, Caminho e Merge. A validação continua no núcleo.
4. **Seções visuais na cadeia.** Rótulos discretos de Pedais, Amp, Caixa
   e Rack no mapa, calculados pela categoria, sem impor posições. Mostrar
   um espaço vazio onde a seção ainda não tem nada.
5. **Presets com tags.** Incluir caráter, gênero, instrumento e captador
   no formato versionado do marco 9 e montar o navegador por facetas sobre
   o palco, com favoritos.
6. **Gabinete em camadas.** Levar ao marco 13 a divisão entre caixa e IR,
   microfones e sala, com mistura em linhas, documentando a origem de cada IR.
7. **Modo ao vivo e prática.** Blocos grandes de presets e cenas na web,
   e afinador, metrônomo e BPM no rodapé, reaproveitando o desktop.

Não vamos trazer a arte, os nomes de modelos, a marca nem os avisos de
recurso bloqueado. O que importa é o modelo mental: a seleção define o
contexto, a cadeia fica sempre visível e cada conceito tem uma camada
própria.
