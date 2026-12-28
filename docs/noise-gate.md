# Noise Gate: preservar sustain e reduzir chiado

Posicione **Noise Gate antes da distorção/amp**. Depois de um fuzz ou drive o
ruído já está alto demais para separar da nota.

1. Abafe as cordas e suba o Threshold até o ruído sumir.
2. Toque uma nota longa. Se ela morrer cedo, abaixe um pouco o Threshold.
3. Release é o tempo para fechar: baixo para base cortada, alto para solo.

De fábrica, Threshold no 6 cala ruído de até −50 dBFS na entrada. Nos dois botões o
painel mostra de 0 a 10. Threshold vai de −70 a −15 dBFS de pico, e Release de 10 a
1000 ms, com 100 ms no meio. Threshold no zero desliga o gate.

Pedal inserido antes desta versão, ou salvo em preset, continua com o gate antigo.
Para usar o novo, coloque o pedal de novo na cadeia. O texto abaixo é o histórico
do gate antigo; o novo está em
[Revisão dos pedais](plano-revisao-pedais.md#noise-gate).

## Correção do corte de notas

O detector acompanha a amplitude retificada com um filtro de 5 ms. Uma nota
precisa ultrapassar Threshold para abrir; depois é reconhecida até metade
desse nível (histerese de aproximadamente 6 dB).

Foram corrigidos dois problemas:

1. O Hold de 50 ms agora mede tempo **consecutivo** abaixo do limiar de
   fechamento. Voltar acima dele rearma o contador, mesmo sem atingir o
   limiar superior. Vales separados de vibrato não se acumulam.
2. Durante o Release, uma nota que recupera nível acima do limiar inferior
   volta ao ganho aberto. Não precisa de outra palhetada acima do limiar
   superior. Só depois que a redução alcança 100 dB o gate volta a exigir
   um novo ataque; nesse ponto o ganho é zerado.

O alvo do ganho abre em 2 ms e fecha pela constante de tempo de Release.
Em 100 ms de Release o ganho cai a cerca de 37%, não a zero; zerar só ocorre
após várias constantes de tempo. O histórico atravessa os blocos e é
limpo por `reset()`, sem alocação ou bloqueios em `process()`.

O gate continua fechando para ruído abaixo do limiar inferior. Ele usa
nível, portanto não distingue uma nota de um ruído de mesmo nível:
Threshold alto ainda pode cortar sustain, e baixo demais deixa ruído passar.

## Testes

`tests/test_noise_gate.cpp` inclui regressões para vales repetidos,
recuperação durante fechamento, bend com batimentos de amplitude e
supressão de ruído após a nota. São sinais sintéticos: a validação final
com sua guitarra depende de experimentar a nova versão.

```sh
cmake --build build-ironheart --target test_noise_gate
ctest --test-dir build-ironheart -R noise_gate --output-on-failure
```
