# Trocas de rig no desktop

## Como usar

Abra **Biblioteca → Presets** e ajuste **Crossfade** de 10 a 30 ms. O padrão
é 20 ms e vale também para inserir, remover ou mover equipamentos e carregar
um NAM ou gabinete. O valor é da sessão. Cada pedido guarda a duração vigente
no clique. O controle **DSP** no cabeçalho mostra a carga do callback.

O rig atual continua em uso enquanto o próximo é preparado. Se algum
arquivo falhar, o painel mostra o erro e mantém a cadeia anterior. É possível
escolher outro preset durante o carregamento. Edições que dependem da posição
de um módulo aguardam a conclusão da troca. O layout e os controles passam a
representar o novo rig no primeiro quadro da interface após a rampa.

A carga de uma faixa de apoio ainda requer parar o dispositivo. Quando o
dispositivo já está parado, a interface tenta abrir o áudio com o novo rig.
Se a partida falhar, restaura a montagem anterior. O navegador e o plugin
CLAP não usam este fluxo.

## Caminho do pedido

1. `DesktopUI::replaceChain` entrega a `LiveEngine::requestRig` o caminho
   do arquivo ou uma cópia editada do preset. O controle mantém a posse de
   todas as cadeias publicadas.
2. `RigTransition::build` trabalha em outra thread. Lê o preset com as
   migrações existentes, valida valores finitos, carrega IRs e modelos,
   prepara os dois canais na taxa negociada e usa a mesma reserva de frames
   do motor. O NAM aquece em `prepare`. Uma passagem de silêncio estéreo
   verifica a saída antes do reset dos efeitos e da publicação.
3. A janela consulta `pollRig()` uma vez por quadro. Um resultado pronto
   fica em `m_next`. A publicação é um ponteiro atômico com release. O áudio
   o retira com acquire antes de processar a cadeia no próximo bloco.
4. A cadeia antiga e a nova recebem a mesma entrada, depois do looper e
   do simulador de captador. A rampa usa o mesmo índice de amostra nos
   dois canais e atravessa blocos de qualquer tamanho dentro da reserva.
   Reamp, backing track, afinador e medidores não são reiniciados.
5. Ao concluir a mistura, o áudio publica a confirmação com release.
   O controle observa o resultado com acquire, recaptura os parâmetros
   e atualiza o layout. A exclusão de uma IR em uso espera essa confirmação.
   Quando há cauda, a montagem anterior fica reservada até que o áudio
   sinalize o fim do uso. Apenas o controle destrói os módulos.

A duração do crossfade exclui o carregamento e a espera pelo próximo quadro
da interface. A janela roda a 30 quadros por segundo. Não há espera da
thread de áudio pela interface.

## Pedidos rápidos e referências

Há uma preparação por vez e espaço para o pedido mais recente. Uma leitura
de disco já iniciada termina normalmente. Se houver substituto, o controle
descarta o resultado, inclusive um erro antigo. Uma publicação ainda não
consumida pode ser retirada pelo controle com a mesma operação atômica que o
áudio usa para aceitá-la. Depois de aceita, a rampa termina antes da próxima.
No máximo dois rigs processam o bloco. Um terceiro pode estar em preparação.

Cada rig tem filas próprias de UI e MIDI. Pedidos da montagem anterior
morrem com ela. Não conserve referências de `chain()`, `moduleAt()` ou
`findParameter()` através de uma confirmação. A interface invalida gestos e
respostas tardias do seletor NAM pela geração visual. Um futuro produtor MIDI
de hardware precisará sincronizar a vida das referências antes de usar esses
índices. O desktop atual não mantém tal produtor.

Ao fechar, `stop()` aguarda o dispositivo antes de liberar qualquer rig,
aguarda o preparador e conserva a última montagem confirmada pelo controle.

## Escolha da rampa e limites

A mistura linear usa pesos `1 - t` e `t`, do primeiro ao último frame.
Para duas cópias do mesmo sinal ela preserva o nível. Uma curva de potência
constante com seno e cosseno elevaria o centro em cerca de 3 dB nesse caso.
Para sinais pouco correlacionados a rampa linear pode reduzir a potência
no meio. Sinais com polaridade oposta ou atrasos diferentes podem cancelar
frequências. Não há compensação de fase nem normalização automática.

Por padrão, a saída anterior desaparece ao fim da rampa. Para deixar os
ecos e a reverberação terminarem, ative **DSP → Caudas na troca de preset**.
O [modo de caudas](bypass.md) usa uma única montagem anterior por tempo
limitado. A sobreposição aumenta o trabalho do callback e exige margem nos
dois rigs. Os [benchmarks](dsp-benchmarks.md) não garantem ausência de
estalos em hardware.

## Verificação

O teste `rig_transition` cobre rampas mono e estéreo, blocos variáveis,
limites de duração, descarte de comandos e pedidos obsoletos, falhas de
arquivo, parâmetros inválidos, destruição depois da confirmação, NAM e IR
reais e parada durante a preparação ou a rampa.

```sh
cmake --build build-rt --target test_rig_transition ibifx_desktop
ctest --test-dir build-rt -R 'rig_transition|live_engine' --output-on-failure
./build-rt/ibifx_desktop --null
```

Para a escuta em hardware, use uma DI em loop e alterne presets com e
sem gabinete. Confira a continuidade do loop, o pico e os blocos acima
do prazo. Repita com dois rigs NAM e faça uma troca para um modelo ausente.
