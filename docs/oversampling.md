# Oversampling

Toda curva de distorção do IbiFX roda dentro de um `Oversampler`
(`src/Oversampler.h`). A curva roda a F vezes a taxa do motor e volta
filtrada. Assim, os harmônicos acima da metade da taxa não se espelham
para dentro da faixa audível como aliasing. Desde o marco 11, cada módulo
escolhe o próprio fator: 1× (sem), 2×, 4× ou 8×. O padrão continua 4× em
todos os módulos. Em 4×, a saída é igual, bit a bit, à da versão de fator
fixo.

## Os modos

| Modo | Atraso | Filtro | Custo do filtro |
| --- | ---: | --- | --- |
| 1× | 0 | nenhum | nenhum |
| 2× | 31 amostras | FIR de 64 coeficientes | ~128 multiplicações por amostra |
| 4× | 31 amostras | FIR de 128 coeficientes | ~256 multiplicações por amostra |
| 8× | 31 amostras | FIR de 256 coeficientes | ~512 multiplicações por amostra |

- O filtro é o mesmo em hertz nos três modos ligados: sinc com janela de
  Blackman e corte em 0,458 da taxa do motor (22 kHz a 48 kHz). Ele passa
  até ~19 kHz e atenua mais de 70 dB a partir de ~27 kHz.
- Com 32 × F coeficientes, o atraso é de 31 amostras do motor em qualquer
  modo ligado (0,65 ms a 48 kHz). Trocar entre 2×, 4× e 8× não muda a
  latência da cadeia. 1× tira as 31 amostras do módulo. O bypass não tira:
  o sinal seco sai com o mesmo atraso (veja
  [Compensação de latência](latency-compensation.md)).
- Um harmônico f acima da metade da taxa interna se espelha em
  F × taxa − f. Ele só escapa do filtro se cair abaixo de ~26 kHz. Num
  motor a 48 kHz, isso pede f acima de ~70 kHz em 2×, ~166 kHz em 4× e
  ~358 kHz em 8×.
- A curva roda F vezes por amostra. Nos modelos de circuito, a curva pesa
  mais que o filtro, e o custo do módulo dobra a cada passo.

Os filtros que rodam dentro da curva, como acoplamentos, tone stacks
internos e sag, são calculados na taxa interna. Por isso, trocar o fator
exige preparar o módulo de novo (`AudioModule::setOversampling()` e depois
`prepare()`). Na prática, a troca monta um rig novo fora do áudio e entra
com o crossfade da troca de rig.

## Onde escolher

- **Preset:** a linha `oversampling N` dentro do módulo, no formato 3.
  Sem a linha, o módulo usa 4×. Só os modos fora do padrão vão para o
  arquivo. Um fator diferente de 1, 2, 4 e 8, ou a linha num módulo sem
  curva, é recusado com mensagem.
- **Web:** o seletor **OS** na barra do equipamento, com o áudio parado. O
  modo vale para todos os módulos do equipamento que distorcem.
- **Desktop:** o combo **Oversampling** abaixo do painel do equipamento.
  A troca reconstrói o rig com crossfade, mesmo com o áudio tocando.
- **Medição:** `ibifx_oversampling_audit [taxa] [arquivo.csv]`.

## Medição

`tools/oversampling_audit.cpp` mede os 22 equipamentos do catálogo que têm
curva sobreamostrada, com os controles da receita. O modo vale para todos
os módulos de cada equipamento.

- **Aliasing:** senos de 1319 Hz (mi agudo na 24ª casa) e de 3500 Hz a
  −6 dBFS. A análise usa 65.536 amostras depois de 1 s. As frequências caem
  em bins exatos, e o bin da fundamental é ímpar, para nenhum espelhamento
  coincidir com um harmônico. O valor é a energia fora dos harmônicos,
  entre 20 Hz e 20 kHz, relativa à energia total da faixa.
- **Resposta:** sete senos simultâneos a −60 dBFS, de 200 Hz a 20 kHz,
  comparados com o 8×.
- **Atraso:** a diferença de fase em 200 Hz para o 1×, comparada com a
  latência declarada.
- **Custo:** o menor tempo médio por bloco de 128 em cinco passagens de 2 s
  de uma nota sintética, em fração do prazo do bloco.

O [CSV completo](oversampling.csv) traz 44,1, 48 e 96 kHz. A tabela abaixo
é a de 48 kHz, num Apple M4, com o seno de 3500 Hz, o mais exigente.

| Equipamento | Atraso 4× | Aliasing 1× | 2× | 4× | 8× | CPU 4× | CPU 8× |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Green Screamer 808 | 31 | −22 dB | −28 dB | −36 dB | −66 dB | 0,6% | 1,3% |
| Yellow Drive | 31 | −23 dB | −29 dB | −36 dB | −51 dB | 1,0% | 1,9% |
| Black Rodent | 31 | −18 dB | −29 dB | −42 dB | −65 dB | 0,7% | 1,5% |
| Round Fuzz | 31 | −14 dB | −25 dB | −50 dB | −60 dB | 3,5% | 6,6% |
| Orange Turbo | 31 | −20 dB | −29 dB | −46 dB | −62 dB | 1,4% | 2,7% |
| Green Siberian | 31 | −21 dB | −48 dB | −67 dB | −89 dB | 1,1% | 2,2% |
| Bakersfield Fuzz | 31 | −11 dB | −20 dB | −34 dB | −49 dB | 3,6% | 6,6% |
| Brit Plexi | 62 | −22 dB | −52 dB | −97 dB | −98 dB | 1,4% | 2,8% |
| Brit 800 | 62 | −22 dB | −58 dB | −89 dB | −89 dB | 1,4% | 3,0% |
| Modern Hi-Gain | 62 | −26 dB | −51 dB | −100 dB | −110 dB | 1,4% | 3,0% |
| Brit Silver | 93 | −17 dB | −48 dB | −80 dB | −80 dB | 2,0% | 4,1% |
| American Clean | 62 | −65 dB | −124 dB | −124 dB | −124 dB | 3,2% | 6,2% |
| Ironheart 120 | 62 | −28 dB | −78 dB | −102 dB | −102 dB | 11,3% | 22,5% |

Com essas receitas e esse nível, Clean Boost, Green Screamer, Green
Screamer Simétrico, Brit 200, Ironheart Preamp, Ironheart Master e Tape
Finish ficam abaixo de −100 dB a partir de 2×. O Tweed '59 chega lá em 4×.
Estão no CSV.

### O que os números mostram

- **Atraso:** em todos os equipamentos e taxas, o medido fica a até 1,2
  amostra do declarado: 31 por estágio, 62 nos amps com pré e potência e 93 no
  Brit Silver. A diferença vem dos filtros internos, cuja fase muda um
  pouco com a taxa interna.
- **Amps:** 4× chega ao piso de cada modelo, entre −80 e −124 dB. 8× melhora
  menos de 1 dB, exceto no Modern Hi-Gain, que ganha 10 dB. Em 2×, Brit
  Plexi, Brit 800, Modern Hi-Gain e Brit Silver ainda deixam de −48 a
  −58 dB de aliasing.
- **Pedais:** a clipagem dura dos drives e fuzz continua gerando
  harmônicos acima de 166 kHz. 8× tira mais 10 a 30 dB do que 4×.
- **Resposta:** até 15 kHz, 4× fica a 0,5 dB do 8×, e 2× a 1,2 dB. Em 1×,
  os amps se desviam até 4,1 dB, e o Ironheart perde 9,5 dB em 20 kHz. Os
  filtros internos discretizados a 48 kHz deixam de seguir o circuito.
  1× serve para economizar CPU num efeito leve, não para comparar timbre.
- **Custo:** cada passo dobra o custo. O Ironheart 120 é o caso extremo:
  11% do prazo em 4× e 23% em 8×. Em 28/12/2026 a curva das válvulas passou
  para tabela, e o Ironheart e o American Clean caíram para menos da metade.
  A tabela acima traz o custo novo dos dois; o CSV guarda o antigo.
- **Outras taxas:** a 96 kHz, 2× roda a curva na mesma taxa interna que 4×
  a 48 kHz, e os números se parecem. O custo dobra com a taxa: o Ironheart
  120 usa 44% do prazo em 8×. A 44,1 kHz, os resultados ficam perto
  dos de 48 kHz.

A medição usa um nível fixo e os controles da receita. Com outro ganho ou
outra palheta, os números mudam. Ela também não substitui a escuta: um
aliasing de −60 dB pode ser inaudível numa base distorcida e audível numa
nota aguda limpa.

## Testes

- `test_oversampler`:
  - **Por modo:** o impulso sai no atraso declarado, o ganho em DC é 1 e
    senos de 100 Hz a 10 kHz passam com o mesmo volume.
  - **Aliasing:** no corte seco, cada modo espelha pelo menos 6 dB menos
    que o anterior: −28, −44, −55 e −67 dB.
  - **Os 17 tipos de módulo com curva:** aceitam os quatro modos, recusam
    o fator 3, declaram o atraso do modo e dão saída finita. Trocar o modo,
    preparar e zerar soa como um módulo novo. Em 4× e 8×, 1 kHz em pequeno
    sinal tem o mesmo ganho, com diferença abaixo de 0,25 dB.
- `test_preset`: a ida e volta pelo arquivo, a cópia estéreo, a latência
  somada da cadeia e as recusas.
- `web-presets.test.mjs`: o atraso de cada modo no motor WASM, a
  gravação e a leitura de `oversampling 8` e a recusa de um fator
  inválido.
- Uma comparação fora da suíte rodou 200 mil amostras de ruído por tanh
  nas versões antiga e nova do 4×, sem nenhuma diferença.

## Pendências

- Escolher o padrão de cada equipamento pelo custo e pela escuta. Os
  fuzz se beneficiam de 8×. Num rig pesado, o Ironheart pode ir a 2×.
- Expor o modo na CLI para renderizações offline em 8×.
- Escutar com guitarra a diferença entre os modos.
