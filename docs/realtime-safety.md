# Segurança de áudio em tempo real

## Quem escreve cada estado

| Estado | Escritor | Leitura e duração |
| --- | --- | --- |
| Estrutura, modelos, IRs e buffers | Controle ou preparador, antes de publicar | O áudio usa módulos estáveis até confirmar o final da rampa ou parar. |
| Pedidos de controle | UI ou MIDI, cada qual na sua fila SPSC | O áudio consome no início do bloco. Cada fila aceita um único produtor. |
| Bypass efetivo | Áudio durante a reprodução | Interface e captura de preset leem `isBypassed()`. |
| Alvo de parâmetro | Áudio ao consumir um comando, ou controle na preparação | `Parameter::value()` é atômico. A rampa do processador continua privada. |
| Estado visual solicitado | Interface | O knob só antecipa um comando aceito e volta a acompanhar o DSP quando a fila da UI esvazia. |

## Um clique até o áudio

O footswitch envia `ToggleBypass`. A decisão de inverter é feita no consumo,
assim dois cliques antes do mesmo bloco se anulam. Um CC mapeado envia
`SetBypass` com o valor absoluto. Ambos admitem uma quantidade de módulos
contíguos e usam uma única vaga por equipamento. A inversão de um grupo usa
o estado do primeiro módulo como referência e aplica o resultado a todos.

O áudio lê a quantidade de pedidos em cada fila antes de começar. Consome
até esse limite, primeiro UI, depois MIDI. Se ambos afetarem o mesmo alvo
nesse bloco, o último comando MIDI prevalece. Novos pedidos ficam para o
bloco seguinte. A capacidade é fixa durante a reprodução. Cada fila começa
com 256 vagas e a da UI pode crescer no prepare para caber uma [cena](scenes.md)
inteira. A leitura só é publicada depois de aplicar o lote. O custo de um
reset depende do efeito.

A restauração de uma receita valida os destinos e publica o índice de escrita
uma vez, após copiar todos os comandos. Se faltar espaço, nenhum entra na
fila. Os produtores tratam a recusa sem esperar pelo áudio. A interface
sinaliza a falha e o produtor MIDI recebe `false`.

Cada slot expõe o bypass por `std::atomic_ref<bool>` com alinhamento explícito
e verificação de operação sem bloqueio na compilação. Isso mantém o slot
movível quando a cadeia está parada. A ordem relaxada basta para consultar
um único indicador. Ler vários indicadores separadamente não garante uma
fotografia simultânea do rig. Os índices das filas usam release/acquire para
publicar também o conteúdo dos comandos.

## Ciclo de vida

O controle serializa start, stop, edição e leitura do layout. O LiveEngine
recusa uma segunda partida antes de tocar nos buffers. O destrutor encerra
o dispositivo antes de destruir a cadeia. A montagem ativa rejeita operações
estruturais, prepare, reset direto e escrita direta de bypass. Essa proteção
pressupõe um único responsável pelo ciclo de vida.

Para editar diretamente uma montagem, pare seus produtores e o dispositivo.
Remover, mover, limpar e trocar slots descartam as duas filas. Refaça índices
e mapeamentos antes de enviar novos comandos. O MIDI atual é uma camada de
mapeamento, sem driver de hardware.

Para [trocar de rig](preset-transitions.md) com áudio ativo, o desktop prepara
uma segunda cadeia isolada. Os buffers extras para a mistura estéreo são
reservados antes da partida. O callback retira o ponteiro publicado e usa
as duas cadeias durante a rampa. Com [caudas](bypass.md), o áudio continua
a usar a parte final da montagem anterior. A confirmação da rampa permite
atualizar o layout. Uma segunda publicação libera a montagem anterior para
destruição pelo controle quando a cauda termina. Cada rig tem filas próprias. O controle
renova as referências e o layout após cada confirmação. A troca direta de
slots com o dispositivo parado continua disponível para recuperar uma
partida que falhou.

## Fronteiras do áudio

- Valores de controle não finitos são recusados. Parâmetros mantêm o último
  alvo válido. Limites e padrões não finitos falham na construção.
- Nas fronteiras do dispositivo, CLAP, WASM e captura NAM, NaN, infinitos e
  subnormais viram zero. O ganho de amostras normais é preservado. O
  miniaudio também desabilita denormals por padrão no callback. Não há
  garantia equivalente para estados internos de todos os módulos no WASM.
- O LiveEngine reserva a mesma folga para os buffers do driver e dos caminhos
  paralelos. O excedente acima da reserva continua sendo silenciado.
- A view do worklet cobre um vetor fixo. O DSP usa um segundo vetor privado,
  com capacidade definida na criação. Aumentar o comprimento do bloco não
  apaga as amostras que o JavaScript acabou de entregar.
- A fronteira C do driver silencia o bloco e registra falha consultável por
  lastError se um processador lançar. O WASM devolve falha e o worklet
  silencia a saída. Essa contenção é para falhas excepcionais. Processadores
  devem evitar lançar no caminho de áudio.

## Como testar

Com Clang e as dependências do projeto disponíveis, use builds separados.
Para incluir a interface, remova a opção que desativa o desktop.

```sh
for san in address,undefined thread; do
  dir="build-check-$san"
  flags="-O1 -g -fsanitize=$san -fno-omit-frame-pointer"
  cmake -S . -B "$dir" -DIBIFX_BUILD_DESKTOP=OFF -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_FLAGS="$flags" -DCMAKE_CXX_FLAGS="$flags" || exit 1
  cmake --build "$dir" -j 4 || exit 1
  UBSAN_OPTIONS=halt_on_error=1 TSAN_OPTIONS=halt_on_error=1 \
    ctest --test-dir "$dir" --output-on-failure || exit 1
done
```

Para estudar, siga `testConcurrentBypassPublication` em
[tests/test_command_queue.cpp](../tests/test_command_queue.cpp) e compare
o motivo do release/acquire da fila com o acesso relaxado ao bypass.

## Monitor do callback

`CallbackMonitor` tem um escritor, o callback do dispositivo. Cada posição
atômica reúne frames e duração em microssegundos. O produtor publica o
contador depois da escrita, sem repetição, alocação ou mutex. O pico e o
total de blocos acima do prazo têm o mesmo escritor. A comparação usa a
duração antes do arredondamento. O controle consulta até 512 blocos em
um anel de 1.024 posições. Se a cópia demorar mais de 512 blocos, descarta
a janela. A ordenação fica no controle. Os acumulados podem avançar
durante a leitura dos números de uma sessão ativa.

O perfil opcional usa o observador da cadeia. O controle prepara o espaço
dos slots com o dispositivo parado. O áudio verifica uma geração atômica
por bloco e, se habilitado, publica a média a cada 32 blocos. Uma nova
ativação invalida as médias antigas. A preparação e a consulta da topologia
continuam serializadas no controle. A janela do navegador solicita dados
por mensagem fora de `process()`.
