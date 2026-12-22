# Como o AmpliTube organiza a edição de um timbre

Estudo de uso em 22/12/2026 no AmpliTube 5 independente para macOS, em uma
janela de aproximadamente 1140 × 732. As observações abaixo vêm da interface
instalada. O comportamento dentro de uma DAW pode ser diferente.

## O que orienta o músico

O gesto que mais ajuda a se localizar é clicar em um bloco da cadeia. O editor
mostra onde ele está montado, a biblioteca revela o modelo e a cadeia mantém a
posição em destaque. A relação inversa é mais livre. Dá para buscar um efeito
enquanto se olha a caixa que está em uso.

| Região | Informação que fica à vista | O que muda com a tarefa |
| --- | --- | --- |
| Topo | Nome do preset, asterisco de edição, pasta, setas e ações de arquivo | Acesso ao gravador, looper, Live e ajustes |
| Centro | Equipamento ou grupo em edição | Pedaleira, amp, caixa, rack, navegador de presets ou modo de execução |
| Direita | Coleção de equipamentos, busca e miniaturas | Tipo e família do modelo selecionado ou resultados da exploração manual |
| Abaixo do editor | Posição entre entrada e saída e ligações entre blocos | Seleção, trecho visível da cadeia e apresentação de cada modo |
| Rodapé | Entrada, saída e medição de nível | Transporte, compasso, tempo, velocidade e afinação conforme o modo |

A cadeia responde a “onde estou?”, o editor a “o que consigo ajustar aqui?”
e a biblioteca a “o que mais existe?”. No IbiFX um modelo pode ocorrer várias
vezes. A posição pertence à instância e a família pertence ao modelo.

## Percurso de edição observado

| Ação no AmpliTube | Resultado visível | Aplicação no IbiFX |
| --- | --- | --- |
| Selecionar o Brit 8000 na cadeia | Contorno no bloco, painel do amp ampliado, faixa com energia, nome e setas. A biblioteca abre os amps e mostra o modelo destacado entre grupos como Clean e High Gain. | Revelar o modelo na página correta e manter o número da ocorrência no título. |
| Abrir a categoria de rack com a caixa selecionada e procurar `chor` | Chorus aparece entre os resultados. O editor da caixa continua aberto. A coleção também permite agrupar por tipo ou coleção. | Separar os filtros da biblioteca da edição do rig. Mostrar família e quantidade em uso. |
| Selecionar Diode | Gate, Diode, Flanger, Chorus e Opto Trem aparecem juntos. Cada pedal tem nome e comando próprio de ativação. | Manter a pedaleira conjunta e indicar o caminho de cada pedal. |
| Selecionar o Graphic EQ depois da caixa | Rack A com equalizador, compressor, posições livres e comandos individuais. | Reservar espaço para a próxima inserção no contexto do rack. |
| Abrir o compressor no loop do amp e usar EDIT | O pequeno módulo Loop FX A dá lugar ao pedal ampliado. Cadeia e biblioteca continuam disponíveis. | Permitir ampliar um pedal em cadeias densas, com retorno ao conjunto. |
| Clicar em COMP sem arrastar | O valor 41.4 aparece junto ao controle. | Mostrar o valor sob demanda. Um toque deve preservar o ajuste. |
| Percorrer horizontalmente a cadeia | Os blocos mais próximos da saída entram em vista. | Preservar enquadramento e zoom para seguir o sinal em rigs longos. |

### Gabinete, captação e sala

Na 4×12 Brit 8000, a seleção do falante inferior direito aparece tanto na
grade quanto no diagrama. A vista também oferece descrição e tamanhos de
gabinete. Em MIC, os pedestais ficam diante da caixa e os microfones aparecem
agrupados por tipo, com Condenser 87 selecionado. Em ROOM, o contexto passa a
ser o par de microfones de ambiente e as imagens de salas.

O mixer recolhível da caixa expôs cinco linhas, 1, 2, Room, Bus e DI. Havia
medição, volume, mute, solo, polaridade e pan ou largura conforme o canal.
O mixer no fim da cadeia é outro recurso e pediu uma edição paga.

Para o IbiFX, a prioridade prática é expor a origem da IR, o nome do arquivo
e a mistura perto do gabinete. A troca visual da grade já existe. Posicionar
microfones e escolher salas exigiria suporte correspondente no áudio.

### Presets, palco e configuração

- A pasta abre o navegador de presets na área do editor. A biblioteca e a
  cadeia continuam visíveis. Há três áreas para origem (All, Favorites,
  Legacy), filtros e resultados com estrelas. Os filtros incluem caráter
  sonoro, gênero, instrumento, tipo, captador e parte musical.
- Em Sound Character aparecem Clean, Crunch, Hi-Gain, Lead, Fuzzy e Other.
  A busca por `clean` levou a lista de 34 para 13 resultados. Alguns nomes
  não continham o termo. Ao limpar o campo, voltaram os 34. Esse teste não
  determina quais metadados participam da busca.
- Live exibiu quatro posições grandes numeradas de 001 a 004, mudança de
  banco e acionadores. O looper mostrou duas pistas, metrônomo, contador e
  transporte. Ambos exibiram uma cadeia reduzida. Ao voltar à edição, a
  cadeia anterior reapareceu.
- Audio/MIDI agrupa dispositivo, canais de entrada e saída, buffer e MIDI.
  Preferences separa opções gerais como origem do tempo e bypass global de
  caixa. Control separa a tabela de Program Change da aba Control Change.

## O que já está no IbiFX web

1. **Cadeia para biblioteca.** Selecionar um equipamento limpa filtros,
   abre a categoria e revela a página do modelo. Cada bloco tem nome e
   número. O bypass atenua a imagem e risca o nome.
2. **Exploração.** Trocar a categoria ou digitar uma busca preserva o editor.
   A busca combina palavras do nome, família e categoria. Aceita `distorcao`
   e `4x12`. O cartão mostra quantas vezes o modelo já está no rig.
3. **Prévia.** Clicar no cartão abre um rascunho visual, fora do áudio.
   Voltar ao rig recupera a instância ou o mixer anterior. Adicionar ao rig
   usa os valores do rascunho. Duplicar parte da ocorrência selecionada,
   inclusive arquivo e bypass, e põe a cópia no fim da cadeia.
4. **Pedaleira.** A faixa de cada pedal identifica a posição e o caminho,
   com bypass independente. Em dois trechos paralelos, 1B e 2B distinguem
   a segunda via de cada trecho.
5. **Ajuste.** Passe o ponteiro ou use Tab para ler o valor. Arraste para
   cima ou para a direita para aumentar. Shift reduz a sensibilidade em dez
   vezes. Duplo clique restaura só o parâmetro. São escolhas do IbiFX.
   O painel Controles continua disponível para edição pelo teclado.

## Próximas tarefas sugeridas

| Ordem | Tarefa | Como avaliar | Situação |
| --- | --- | --- | --- |
| 1 | Navegador de presets com estado de edição, favoritos e filtros por timbre | Encontrar um som limpo, fechar a busca e continuar com as alterações anteriores intactas. | Feito: **Presets** abre a gaveta; olhar não muda o rig; com alterações, trocar pede um segundo clique. |
| 2 | Ampliar um pedal e voltar ao grupo por trecho | Distinguir e ajustar dois pedais iguais em caminhos diferentes, inclusive em uma janela pequena. | Feito: o palco mostra posição e caminho ("03 · Caminho A"); a cadeia tem uma cor por caminho. |
| 3 | Indicar IR ou NAM ausente no bloco e abrir o seletor correspondente | Saber o que falta antes de iniciar o áudio e localizar a instância correta com um clique. | Feito: "!" no bloco e a lista no botão de áudio. |
| 4 | Separar edição de execução ao vivo | Acionar uma cena por posição e MIDI, sem arrastar ou remover um bloco durante a execução. | Feito: **Ao vivo** (tecla L), cenas pelas teclas 1 a 4 e MIDI. |

A cadeia também seguiu o AmpliTube: virou um quadro fixo, sem zoom nem
arrasto da tela, com a barra de estrutura à esquerda.

## Limites da observação

O preset já estava marcado como `*Default`. A exploração preservou essa
sessão. Ao final, a pedaleira e a seleção Diode estavam novamente visíveis,
a busca estava limpa e os 19 valores acessíveis conferidos coincidiam com os
iniciais. Foram evitadas trocas de preset, alterações de roteamento, gravação,
mudanças de dispositivos e gravação de mapeamentos MIDI. O mixer final ficou
fora da avaliação. A análise cobre a interação visual e não mede latência,
qualidade sonora ou integração com o host.
