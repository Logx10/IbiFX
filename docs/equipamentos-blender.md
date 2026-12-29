# Equipamentos do Blender na interface React

## Direção escolhida

Em 2026-12-18, a apresentação dos equipamentos passa a usar **renders do
Blender com controles interativos**, conforme a opção escolhida por Leandro.
A referência de experiência é o fluxo de equipamentos do
[AmpliTube 5](https://www.ikmultimedia.com/products/amplitube5/): coleção visual,
equipamento selecionado em destaque e edição por controles físicos. Nomes,
arte, paleta e marca continuam sendo os do IbiFX.

O Blender produz a arte e preserva a cena editável. O React compõe corpo,
knobs, LEDs e acionador com imagens separadas. Esta etapa não precisa de
Three.js, WebGL ou renderização contínua. Os GLBs ficam disponíveis para
edição e outras apresentações futuras, sem entrar no build público da web.

## Entrega recebida

`ibiFX-Pedais-3D.zip` contém a Série 01: 21 pedais e 64 controles.
`ibiFX-Amps-3D.zip` contém a Série 02: 10 amplificadores, o rack Ironheart
Master e quatro gabinetes, com 115 controles. A coleção reúne 36 equipamentos
e 179 controles. As fontes e licenças foram preservadas em
`assets/gear/serie-01` e `assets/gear/serie-02`; os READMEs dessas pastas
registram procedência e formatos. Os patches C++ e os scripts dos pacotes
não foram aplicados ou executados.

## Implementação

- `apps/web/src/gear/catalog.ts` descreve os dados de apresentação e resolve
  as imagens locais. Os parâmetros são identificados por `module:id`, porque
  o mesmo nome pode existir em mais de um módulo de um equipamento.
- `GearBrowser.tsx` guarda pesquisa, tipo, família, seleção e rascunhos da
  biblioteca. As instâncias do rig guardam valores, bypass e arquivo no `App`.
  `GearPreview.tsx` reúne os pedais da cadeia quando um deles é selecionado;
  amps e caixas aparecem individualmente. `GearModel.tsx` compõe somente a
  arte e seus controles, dentro de um card com borda discreta.
- Os controles da imagem e os sliders do painel compartilham o mesmo estado
  React. As posições são percentuais, para preservar alinhamento ao redimensionar.
  Knobs percorrem −135° a +135°; chaves alternam duas imagens; EQ desloca o
  cursor; Wah e Rotovibe usam três poses renderizadas.
- A Série 02 informa o asset de cada knob/chave no próprio parâmetro. O catálogo
  adapta esses dados para o mesmo componente de prévia. Chaves dos amps também
  podem ser operadas por seletores acessíveis no painel Controles. Os 28
  controles do Ironheart 120 são paginados; pré e potência mantêm seus
  endereços de módulo separados.
- Os gabinetes alternam `body.png` e `open.png` para mostrar grade ou falantes.
  Mix permanece no painel Controles. A energia dos amps com parâmetro Power
  acompanha esse parâmetro; os demais têm um estado de LED demonstrativo.
  Restaurar controles repõe os valores do catálogo e a vista inicial.
- `gear.css` organiza editor central, biblioteca lateral e cadeia inferior.
  A aplicação ocupa `100dvh`, sem rolagem vertical na página ou nos painéis.
  Biblioteca e parâmetros usam paginação. A cadeia é um quadro fixo, como uma
  pedaleira: sem zoom e sem rolar com o mouse; ela encolhe para caber no
  painel (até 55%, depois rola na horizontal). O botão Controles abre uma
  faixa de edição dentro da área fixa; não desloca a cadeia ou o transporte.
  Em telas estreitas, Biblioteca abre sobre o editor e pode ser fechada.
- `useElementSize.ts` observa as áreas disponíveis com ResizeObserver. A arte
  preserva sua proporção ao se ajustar à largura e à altura; o número de cards
  e parâmetros por página acompanha o espaço disponível. A observação é
  desconectada ao desmontar o componente.

As imagens grandes só são requisitadas ao exibir o equipamento correspondente.
As miniaturas usam carregamento tardio. `chainLayout.ts` calcula onde fica
cada bloco e cada ponto de inserção; `ChainCanvas.tsx` desenha os blocos e
as linhas (SVG em degrau, uma cor por caminho: A dourado, B laranja, C azul).
Split, Caminho e Merge são pontos pequenos na linha. A barra à esquerda
divide em caminhos, soma um caminho, move e remove.
O arraste da biblioteca usa Pointer Events e uma miniatura que acompanha o
ponteiro; ao soltar dentro da cadeia, a coordenada da tela é convertida para
a do quadro (descontando a escala). Isso determina a posição de inserção.
Arrastar um bloco da cadeia mostra uma barra no ponto de entrada; um clique
sem mover só seleciona. A cadeia e os botões não viram seleção de texto.
Arrastar reordena o mesmo array de instâncias que será enviado ao motor,
preservando valores, bypass e arquivos. As setas oferecem a mesma ação pelo
teclado.

## Relação com o áudio

Os 36 equipamentos podem ser adicionados à cadeia e processados pelo WASM
real. Um cartão da coleção abre a prévia visual. **Adicionar ao rig** ou o
arraste para a cadeia cria uma instância com identidade própria. Na edição
de um equipamento do rig, **Duplicar** copia seus ajustes para o fim da
cadeia. Selecionar um pedal abre a pedaleira completa com posição, caminho e
bypass de cada ocorrência. Duas ocorrências do mesmo modelo preservam
valores, bypass e arquivos independentes.

O módulo `workspace.ts` concentra a busca, paginação por seleção, localização
na cadeia, cópia de instâncias e escala de arraste. Os [fluxos de uso do
editor](usabilidade-amplitube.md) incluem a leitura de valores sobre a arte
e o retorno ao rig depois de explorar a biblioteca.

Adição, remoção e reordenação ficam disponíveis com o áudio parado. Parâmetros
e bypass funcionam durante a reprodução. Há um limite de 16 equipamentos.
Entrada, corte de graves, saída e limitador envolvem a cadeia editável.

`prepare:audio` consulta o catálogo do próprio WASM e gera `gear-catalog.json`.
Faixas, valores iniciais e endereços vêm do `GearLibrary` atual; o ZIP fornece
somente a geometria. `visual-bindings.json` registra as equivalências revisadas
dos compressores e do Tone do Green Screamer. O Wah atual oferece Pedal e
Resonance: Depth e Range permanecem ilustrativos, identificados na tela.

As caixas `cab.factory.*` carregam suas IRs de fábrica ([Caixas de fábrica](caixas-de-fabrica.md)). Os IDs `visual.*` usam a
IR WAV importada; NAM Model usa o arquivo NAM importado. Cada instância guarda
seu próprio arquivo. A importação fica abaixo do modelo: IR nas caixas e NAM
no amp NAM. Uma IR importada também pode substituir a IR da caixa de fábrica;
removê-la restaura a original. A remoção da grade muda apenas a
imagem. Ainda não há posicionamento de microfone, presets ou roteamento
paralelo na interface web.

## Conferência e estudo

Execute `npm run dev` em `apps/web`. O rig inicial contém Brit 800 e Brit 4×12 Closed.
Clique em Iniciar áudio e ajuste Gain ou bypass no item da cadeia. Pare o
áudio, adicione outro equipamento e reorganize os itens. Teste o Ironheart 120
com os controles de canal e potência. Em Gabinetes, alterne a vista dos falantes.
Em Pedais, selecione Green Screamer, ajuste Drive
pelo painel e pela imagem e confira a posição do knob. Alterne o acionador e
observe o LED. Experimente Seven Band EQ, Chrome Wah e Orange Turbo para
conferir cursor, prancha e chave. Teste busca sem resultado e filtro por família.
`npm run build` verifica tipos e gera a distribuição.

A barra inferior mantém somente IN, corte de graves, estado e OUT. Confira
as setas da biblioteca e o painel Controles do Ironheart para alcançar todos
os itens sem rolagem. Arraste dois pedais para posições diferentes e selecione
um deles na cadeia para conferir a pedaleira completa. Selecione uma caixa
para importar IR ou o amp NAM para importar a captura. Trocar a seleção
preserva esses arquivos.

`npm test` executa 23 testes, incluindo reordenação sem perder estado,
limite de equipamentos, IRs por instância e capturas NAM distintas no WASM.

Para estudar, acompanhe `GearLibrary → catálogo WASM → RigItem → postMessage →
binding de parâmetro`. O React comanda valores, enquanto os módulos C++
continuam responsáveis pelo processamento. Consulte também `webassembly.md`.
