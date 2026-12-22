# Cenas e snapshots

## Tocar e editar

No desktop, abra **Biblioteca → Presets** e carregue
[Quatro Cenas](../presets/factory/08-quatro-cenas.ibifxpreset).
O preset usa a IR Brit 4x12 incluída no projeto. O som inicial é o Clean.
Os quatro botões de **Biblioteca → Cenas** e as teclas da fileira numérica
acionam os mesmos controles. Os atalhos funcionam na pedaleira, fora dos
campos de texto, janelas de diálogo e gestos de edição.

| Cena | Tecla | Programa MIDI | Som do exemplo |
| --- | --- | --- | --- |
| A | 1 | 0 | Clean com reverb leve |
| B | 2 | 1 | Crunch com Green Screamer 808 |
| C | 3 | 2 | High Gain com mais drive |
| D | 4 | 3 | Solo com delay e um pouco mais de saída |

1. Ajuste a pedaleira, o mixer e **Saída**. A faixa de saída vai de −60 a +12 dB e atua depois de toda a cadeia, inclusive do limiter. Ganhos positivos podem saturar a saída.
2. Em **Gravar em**, selecione uma letra sem mudar o som. Use **Gravar som atual** ou **Atualizar com o som atual**. Atualizar conserva nome, cor, duração e programa MIDI.
3. Edite esses quatro campos diretamente na cena. A rampa vale para a próxima chamada. Alterações nos knobs e no mixer só entram na cena ao gravar novamente.
4. **Salve o preset** em Presets. Ele guarda o som atual de abertura e as cenas separadamente. Remover uma cena deixa o áudio como está.

No macOS 12 ou superior, conecte o controlador e marque **Receber MIDI**.
O leitor aceita Program Change de 0 a 127 em qualquer canal. Cada programa
pode acionar uma cena. A posição −1 desliga o mapeamento. Para reconhecer
uma nova porta, desligue e religue a opção. O leitor entrega à interface
o último programa recebido entre quadros, a 30 quadros por segundo. A UI
publica a cena na própria fila, sem um segundo produtor no mesmo canal.
O mapeamento pode ser salvo em outras plataformas. A entrada física deste
painel usa CoreMIDI no macOS.

## O que muda no áudio

Cada preset admite quatro posições opcionais. O snapshot inclui tipo e
posição do módulo, bypass, solo e todos os parâmetros por identificador.
No mixer, bypass equivale a Mudo. Se uma ou mais vias têm Solo, só elas
soam naquele trecho. Mudo continua valendo mesmo para uma via em solo.
Seções seguintes são independentes.

As cenas usam a mesma cadeia. Nem a captura nem a troca abre arquivos,
reconstrói o rig ou reinicia o DSP inteiro. Os caminhos de NAM e IR
pertencem ao preset. Trocar um modelo é uma [edição estrutural](preset-transitions.md)
que afeta todas as cenas. Ao mover ou remover equipamentos, a interface
move ou remove os controles correspondentes em todas as cenas. Módulos
novos entram com os valores da receita.

O controle valida a ordem, os tipos, os identificadores, as faixas e os
valores finitos antes de publicar um lote. O prepare da cadeia reserva
espaço para pelo menos uma cena completa. Se faltarem vagas, o lote inteiro
é recusado. Durante uma troca estrutural a interface desabilita a chamada
de cenas. O consumidor aplica os alvos aos dois lados do bus estéreo antes
da primeira amostra e libera as vagas após o lote. Comandos posteriores no
mesmo bloco podem sobrescrever os mesmos alvos.

A duração de 0 a 2.000 ms controla as rampas lineares por amostra de Gain,
nível e pan do mixer, mix e feedback do Delay e ganho de saída. Os outros
efeitos mantêm seu tratamento próprio. Chaves discretas recebem o destino
na fronteira do bloco. O [modo de bypass](bypass.md) governa o desligamento
dos efeitos, inclusive as caudas em Trails. Silenciar uma via inteira por
Mudo ou Solo interrompe suas caudas, como no mute do mixer.

## Compatibilidade

O formato de texto atual ganha campos opcionais. O estado base usa
`output` em dB e `solo` nos marcadores. Cada bloco `scene` registra índice,
RGB decimal, duração em ms, programa, saída e nome entre aspas. Uma linha
`slot` por módulo guarda tipo, bypass, solo e pares de id e valor.
`endScene` fecha o bloco. Presets antigos abrem sem cenas, com saída em
0 dB e solos desligados. Quando um módulo ganha um parâmetro, as cenas
salvas antes recebem o valor do próprio preset para ele, ou o padrão
(`preset::completeScenes`); um parâmetro que o módulo perdeu sai da cena.
Versões antigas do IbiFX podem rejeitar os
novos campos. O CLI preserva o banco ao combinar `--preset` e `--save-preset`.

A troca foi testada no núcleo nativo e no WASM. Na web, a barra de presets
grava e aplica as quatro cenas e as salva no mesmo arquivo. Desde o marco 9,
os presets novos declaram o formato, hoje `format 3`. Veja [Presets na
web](webassembly.md#presets) para versões, loops, caminhos relativos e
arquivos ausentes.
