# Bypass e caudas

## Uso

Abra **DSP → Bypass** no desktop com áudio ligado ou na web. A escolha vale
para a sessão e é lida no próximo acionamento do efeito. Presets existentes
continuam armazenando o estado ligado ou desligado, sem exigir migração.

| Modo | Comportamento ao desligar |
| --- | --- |
| Hard | Passa o sinal direto desde a primeira amostra do próximo bloco e descarta o histórico de delay e reverb. Pode produzir um clique. |
| Smooth | Mistura a saída processada com o sinal direto durante 5 ms. Depois suspende o efeito e limpa as caudas. |
| Trails (padrão) | Reduz a entrada de Delay e Reverb em 5 ms, deixa soar as repetições e usa Smooth nos demais módulos. |

O limite padrão de cauda é **10 segundos**, ajustável entre 1 e 30 s.
O limite escolhido se aplica a cada nova cauda depois da rampa de entrada.
Religar durante o decaimento reabre a entrada a partir do valor em curso.
O tempo do eco continua avançando durante o bypass.

Slapback, Digital Delay e Long Echo usam Delay, e o Analog Echo tem módulo
próprio. Room Reverb e Hall Reverb usam Reverb; Chapel Reverb, Spring Room e
Plate Reverb têm módulos próprios. O reverb interno de um
amplificador faz parte da receita desse módulo e não tem cauda independente.
O mute de uma via paralela continua imediato e limpa os ecos da via.

## Sinal e suspensão

Cada slot guarda uma rampa de envio e outra de retorno. A mesma envoltória
atende os dois canais, com memórias de efeito separadas após Merge. O
controle direto de uma montagem parada continua imediato. A UI, o MIDI e
o worklet usam comandos na fronteira de bloco.

Para entrada `x`, ganho de envio `s`, retorno `w` e efeito `F` que já inclui
seu próprio Mix, a saída é `x × (1 − s × w) + w × F(s × x)`. Com Trails,
quando o envio chega a zero, a saída contém o sinal direto uma única vez
e o que o efeito ainda produz em silêncio. O motor usa dois vetores de
trabalho compartilhados pelos slots e reservados em `prepare`.

A contagem de silêncio começa depois de fechar o envio. O pico absoluto
de ambos os canais precisa ficar abaixo de 0,00001 (−100 dBFS) por 200 ms
no Reverb ou pelo intervalo do Delay mais 50 ms. No Delay com tempo arredondado
para zero a leitura antes da escrita equivale a uma volta do buffer, por
isso a janela considera os dois segundos da memória. Ao atingir o limite
ou completar a janela de silêncio, o retorno termina com uma rampa de 5 ms
incluída no limite. O slot suspenso deixa de processar. O Delay invalida
o histórico com um contador e evita percorrer o buffer inteiro no callback.

## Caudas ao trocar de preset

No desktop, **DSP → Caudas na troca de preset** é independente do bypass
e vem desativado. Quando ativado, também se aplica a edições da cadeia.
O motor identifica o primeiro efeito com cauda e reduz a entrada nesse
ponto durante o crossfade. Se estiver em uma via paralela, a redução começa
no Split correspondente. O novo rig entra normalmente. Após a rampa, o
processamento anterior recomeça a cada bloco nesse ponto com entrada zero.
A saída percorre o restante da cadeia, preservando o mixer e o panorama.

O controle adota o novo layout assim que termina a rampa. Continua dono da
montagem anterior enquanto o áudio usa sua parte final. Uma nova troca pronta
para publicação encurta a cauda anterior para até 5 ms e só começa a rampa
no bloco seguinte ao encerramento. Assim, até dois rigs processam o mesmo
bloco. O controle recolhe a montagem liberada em `pollRig()` ou ao parar.

A janela de silêncio da montagem usa a maior janela dos efeitos participantes.
A soma de um eco com o novo rig pode elevar os picos. Efeitos não lineares
após o ponto de redução também podem alterar o timbre da transição. Use o
medidor OUT e o [monitor do callback](dsp-benchmarks.md) ao testar uma DI.

## Verificação

- `test_bypass` em C++ nativo e WASM cobre seno, reversão durante uma
  rampa, impulso, realimentação, ausência de sinal direto duplicado, limite,
  suspensão, retomada e isolamento estéreo.
- `test_rig_transition` cobre cauda dentro de uma via e após Merge, opção
  desligada, prazo, nova solicitação e trocas com o dispositivo nulo.
- O teste Node usa o WASM real para comparar os três modos na primeira
  repetição do Slapback. A escuta em hardware permanece pendente.
