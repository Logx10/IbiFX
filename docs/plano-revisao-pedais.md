# Plano de revisão dos pedais do IbiFX

Revisar os 21 pedais do [catálogo inicial](../src/GearLibrary.cpp) em rodadas pequenas, começando pelo Green Screamer. Cada rodada parte de um comportamento que queremos melhorar, registra como o pedal soa hoje e compara uma mudança com essa versão antes de incorporá-la. A versão revisada substitui o mesmo ID no catálogo; as receitas antigas são usadas apenas nas auditorias e os presets salvos recebem migração quando a estrutura mudar.

Para pedais inspirados em hardware, escolher a versão de referência e os comportamentos que queremos reproduzir. Usar manual para conferir controles, esquema ou estudo de circuito para orientar o DSP e medições de uma unidade física quando disponíveis. Quando a referência for inferida ou o pedal tiver proposta própria, definir primeiro o som e a função esperados no IbiFX. A [lista de assets](assets-equipamentos.md) serve como ponto de partida para identificar referências.

## Método de revisão

1. **Registrar o estado atual.** Anotar o ID do pedal, o commit, a cadeia de módulos, os valores dos controles e a posição típica no rig. Capturar os presets afetados e escolher de uma a três medições que possam mostrar se a mudança funcionou.
2. **Medir o pedal isolado.** Montar a receita real do catálogo com `GearLibrary::buildSignalChain`, pelo mesmo núcleo usado pelo app. Usar senos para frequência, nível e harmônicos, impulsos para atrasos e caudas, e rajadas ou uma DI para dinâmica. Começar em 48 kHz com blocos de 128 amostras. Para mudanças de DSP, verificar também 44,1 e 96 kHz e outro tamanho de bloco. Registrar parâmetros, níveis e janelas de medição. A [revisão dos amplificadores](revisao-amplificadores.md) tem um protocolo que pode servir de base.
3. **Ouvir no rig.** Reprocessar a mesma DI de guitarra, de preferência com single coil e humbucker, com palhetadas leves e fortes, acordes e palm mutes. Usar o mesmo amp e gabinete em cada comparação. Para drives, ouvir em amp limpo e em amp no limite da saturação. Ajustar o nível de escuta depois da cadeia para o A/B, e guardar também o áudio sem ajuste para avaliar volume e headroom. Guardar os WAVs de trabalho em [`audio/`](../audio/README.md).
4. **Mudar uma coisa por comparação.** Começar por ganho, faixa de controle ou EQ quando isso resolver o achado. Criar DSP dedicado quando o comportamento depender da topologia ou de controles que a receita atual não representa. Conferir o efeito em outros pedais sempre que a mudança tocar um módulo compartilhado.
5. **Fechar com evidência.** Registrar a medição antes/depois, os trechos ouvidos, o que melhorou e o que ficou em aberto. Rodar os testes do módulo, do catálogo e dos presets conforme o impacto. No desktop, conferir a resposta dos controles, bypass e salvar/reabrir um preset. Em mudanças com novo custo ou atraso, comparar CPU e latência no mesmo dispositivo e tamanho de bloco.

## Ordem de revisão

Cada linha indica o que investigar e o que deve aparecer na medição ou na escuta. Um pedal pode sair da rodada com uma correção incorporada ao mesmo modelo ou apenas com o comportamento atual documentado.

| Rodada | Pedal | O que conferir |
| --- | --- | --- |
| 1 | Green Screamer | Simetria da clipagem, resposta dos graves sob Drive, faixa do Tone e uso como boost. Executar o piloto abaixo. |
| 2 | Black Rodent | Varrer Distortion e Filter. Verificar direção do Filter, perda de agudos e aliasing com ganho alto. |
| 2 | Orange Turbo | Medir Turbo baixo e alto com o mesmo Dist e Level. Ouvir se a mudança dos médios e agudos aparece em bases e solos. |
| 2 | Yellow Drive | Usar o Boss SD-1 original como referência. Medir graves, harmônicos e dinâmica com Drive baixo e alto. |
| 2 | Clean Boost | Usar o MXR Micro Amp como referência. Conferir ganho perto da unidade, clipagem no limite e nível na entrada e na saída do amp. |
| 2 | Round Fuzz | Varrer Fuzz e Bias com DI fraca e forte. Medir nível, DC residual e se há regiões quase mudas no curso útil. |
| 2 | Green Siberian | Medir o vale de médios com Tone em três posições. Ouvir sustain e definição de acordes com Sustain alto. |
| 2 | Bakersfield Fuzz | Conferir como Depth muda a fundamental, os harmônicos e o volume. Se a meta for o Fuzzrite, avaliar a contribuição dos dois estágios antes de mudar a receita. |
| 3 | Noise Gate | Usar notas com cauda e ruído entre frases. Medir tempo de fechamento e checar se Threshold e Release preservam as notas fracas. |
| 3 | Orange Squeeze | Medir ataque, recuperação e nivelamento com palhetadas leves e fortes. Conferir a faixa útil de Sensitivity e Output. |
| 3 | Iron Clamp | Comparar rajadas de palm mute e notas abertas. Checar preservação do ataque com Blend e recuperação entre batidas. |
| 3 | Seven Band EQ | Confirmar resposta plana com bandas e Level em 0 dB e medir o ganho e a frequência central de cada banda nos extremos. |
| 4 | Chrome Wah | Medir frequência e largura do pico ao longo do curso. Testar a varredura por expressão, quando disponível, e ouvir transições rápidas. |
| 4 | Orange Swirl | Medir velocidade e deslocamento dos vales do phaser. Ouvir a mudança de ressonância e nível com Feedback. |
| 4 | Silver Siren | Medir faixa de atraso e varredura. Checar se Color modifica a ressonância e se o feedback fica estável nos ajustes extremos. |
| 4 | Ensemble Chorus | Medir Rate, Depth, Mix e nível de saída. Ouvir o movimento e a definição em acordes limpos. |
| 4 | Blue Chorus | Comparar com o Ensemble usando a mesma DI. Identificar se a diferença de caráter se sustenta fora dos valores padrão, pois ambos usam `Chorus`. |
| 4 | Rotovibe | Comparar Chorus e Vibrato com a mesma DI. Medir velocidade e intensidade ao mover a prancha nos dois modos. |
| 5 | Analog Echo | Medir tempo entre ecos, queda de nível e espectro de cada repetição. A receita usa `Delay` sem filtro na realimentação. Avaliar o escurecimento por repetição e ouvir a mudança de Time durante a cauda. |
| 5 | Chapel Reverb | Medir duração e escurecimento da cauda com impulso. Ouvir se acordes e ataques continuam claros com Mix alto. |
| 5 | Spring Room | Comparar a cauda com a do Chapel. Ambos usam `Reverb`. Avaliar se a ambiência curta cumpre a proposta ou se o caráter de mola pede DSP dedicado. |

## Rodada 2 — Black Rodent

### Primeira comparação do Filter

O [manual do RAT2](https://www.americanmusical.com/media/manuals_rebates/PRORAT2_Manual.pdf) especifica que girar o **Filter** no sentido horário reduz os agudos. A receita inicial `stomp.black-rodent` faz o contrário: o controle aumenta o corte de 400 para 8.000 Hz. A [análise do circuito](https://acris.aalto.fi/ws/portalfiles/portal/147602087/s13636-024-00347-5.pdf) identifica a rede passiva após os diodos: potenciômetro de 100 kΩ, resistor de 1,5 kΩ e capacitor de 3,3 nF. Isso dá uma frequência de corte analógica de cerca de 32 kHz no extremo aberto e 475 Hz no fechado.

O `RodentFilter` substituiu o passa-baixa genérico. O controle vai de 0 (aberto) a 1 (fechado), com uma aproximação de taper de áudio que coloca 10% da resistência no meio. A rede RC foi discretizada por transformada bilinear, e o controle tem rampa de 20 ms. Nesta primeira comparação os estágios de ganho e clipagem permaneceram iguais, com o passa-alta de 150 Hz fixo.

Com seno de pico 0,005, a 48 kHz, blocos de 128 amostras, medindo RMS da segunda metade de 1 s, o brilho de 4 kHz relativo a 1 kHz foi:

| Posição do Filter | Passa-baixa original | Rede RC |
| --- | ---: | ---: |
| 0 | −11,29 dB | +0,02 dB |
| 0,5 | −3,30 dB | −2,58 dB |
| 1 | −1,54 dB | −11,32 dB |

Os números incluem os outros estágios do pedal em sinal fraco. O teste do filtro isolado confere o extremo fechado contra a curva RC analógica com erro menor que 0,4 dB em 44,1, 48 e 96 kHz, em blocos de 64 e 128 amostras, além de conferir o sentido do controle e a migração de presets antigos.

Os resultados dessa primeira comparação ficaram em `audio/previews/black-rodent-revisao/`, com RMS e pico do rig e um A/B após American Clean e Factory Brit 4x12.

### Ganho, clipagem e nível de saída

O mesmo `stomp.black-rodent` usa agora `RodentDrive → RodentFilter → Volume`. O drive modela o acoplamento de entrada de 22 nF e 1 MΩ, os ramos de 47 Ω e 2,2 µF e de 560 Ω e 4,7 µF na realimentação, e o capacitor de 100 pF em paralelo com Distortion. O modelo reduzido do LM308 inclui largura de banda, slew rate e excursão limitada. Os dois diodos de silício usam uma curva de junção com resistor série de 1 kΩ. O motor resolve ganho e clipagem a quatro vezes a taxa de amostragem. Volume representa o divisor passivo e vai de silêncio à unidade. [Esquema de referência, figura 4](https://acris.aalto.fi/ws/portalfiles/portal/147602087/s13636-024-00347-5.pdf) · [Datasheet do LM308](https://www.analog.com/media/en/technical-documentation/data-sheets/lt0108.pdf)

O modelo usa uma unidade digital por volt como escala nominal. O taper de Distortion e os limites do LM308 são aproximados. O divisor de Volume usa posição elétrica linear, e o seguidor JFET é ideal. O acoplamento entre amplificador operacional e diodos e a carga do captador ficam fora deste modelo. A comparação usa a análise do circuito como referência. A escuta final e a comparação com uma unidade física estão pendentes.

A migração dos presets de cinco módulos preserva bypass, estima o corte antigo de Filter e converte a posição relativa dos controles Distortion e Volume. A troca de topologia muda o timbre e o nível mesmo com o mesmo preset. O teste cobre também dois Black Rodents na mesma cadeia e módulos vizinhos. O antigo ajuste Low Cut dá lugar à resposta de entrada e realimentação do circuito.

Em 48 kHz, blocos de 128 e medição na segunda metade de senos de 1 s, Distortion em 0,35 e Filter em 0,5:

| Medição na saída do pedal | Receita com Filter RC e clipper genérico | Ganho e diodos do circuito |
| --- | ---: | ---: |
| Ganho da fundamental em 82 Hz, entrada de pico 0,001 | +10,38 dB | +14,92 dB |
| Ganho da fundamental em 1 kHz, entrada de pico 0,001 | +16,36 dB | +29,46 dB |
| Ganho da fundamental em 1 kHz, entrada de pico 0,25 | +11,62 dB | +3,88 dB |

Com Distortion no máximo, Filter aberto e seno de 7 kHz com pico 0,25, a soma de produtos de aliasing entre 1 e 23 kHz ficou em −41,78 dBc na receita anterior e −34,52 dBc na atual. Como a fundamental também caiu, o aliasing absoluto caiu 0,82 dB nesse teste. Os testes de ganho de pequeno sinal conferem a curva analógica entre 80 Hz e 4 kHz com tolerância de 0,6 dB em 44,1, 48 e 96 kHz. O teste de clipagem forte também compara blocos de 64 e 128.

Para reproduzir as medições e os A/B com a mesma DI em American Clean e Tweed ’59, use uma pasta nova. Os A/B tocam receita anterior seguida da atual, com RMS igualado após o gabinete. Os arquivos separados preservam a diferença de volume entre as receitas. [Ferramenta de auditoria](../tools/rodent_audit.cpp)

```sh
cmake --build build-macos26 --target ibifx_rodent_audit
./build-macos26/ibifx_rodent_audit audio/previews/green-screamer-di-real/la-blues-di.wav audio/previews/black-rodent-drive
```

## Rodada 2 — Orange Turbo

O Orange Turbo conserva o ID `stomp.orange-turbo`. **Turbo** agora seleciona I ou II. O modo I usa o caminho direto para o estágio de ganho, diodos no ramo de realimentação dos agudos e uma rede de saída que atenua a região de 1 kHz. O modo II usa o caminho ressonante de Q23 antes da clipagem, junto com o ramo de agudos, e retira a atenuação da saída. O controle **Tone** usa a rede de entrada e realimentação de Q13, com o cursor do potenciômetro e o capacitor de 6,8 nF. [Controles do DS-2](https://www.boss.info/us/products/ds-2/) · [Esquema da placa ET 7510952000](https://civade.com/AudioPro/Boss/boss_ds2_turbodist.pdf)

O modelo resolve as redes RC com buffers ideais e aproxima o booster, o amplificador discreto e os diodos. A clipagem roda com sobreamostragem de 4×. O modelo usa uma unidade digital por volt como escala nominal, cargas equivalentes para a mistura do ramo de Q23 e um taper estimado para Dist. A resposta tonal e os limites elétricos ainda devem ser comparados com uma unidade física. O modo padrão continua II e a troca tem uma rampa de 20 ms para evitar degraus.

Presets com a receita de cinco módulos passam para o novo módulo ao abrir. O valor antigo de Turbo de 0 a 10 seleciona I abaixo de 5 e II a partir de 5. Os valores originais padrão de Dist, Tone e Level viram 0,5, 0,5 e 0,25. O bypass do pedal e os módulos vizinhos são preservados. O mapeamento conserva a ordem dos ajustes, com diferenças de timbre e volume entre as receitas.

Em 48 kHz, blocos de 128 e medição da fundamental na metade final de senos de 0,2 s, com Dist e Tone em 0,5 e Level em 0,25 na receita revisada:

| Seno e pico de entrada | Diferença II − I na receita inicial | Diferença II − I na receita revisada |
| --- | ---: | ---: |
| 330 Hz, 0,0001 | +1,29 dB | −6,09 dB |
| 900 Hz, 0,0001 | +8,86 dB | +7,71 dB |
| 1.050 Hz, 0,0001 | +6,15 dB | +9,57 dB |
| 2.500 Hz, 0,0001 | +0,71 dB | −10,68 dB |
| 900 Hz, 0,25 | +8,86 dB | +6,12 dB |

Os testes conferem a reabertura dos presets, o realce e o corte do modo II e a direção de Tone. As medições dos filtros passaram em 44,1, 48 e 96 kHz. Na DI em lá blues com Factory Brit 4x12, trocar I por II elevou o RMS após a caixa em 2,82 dB no American Clean e 0,44 dB no Tweed ’59. Os WAVs em `audio/previews/orange-turbo-ds2/` incluem os dois modos com RMS igualado, o modo II antes e depois da revisão e os renders com nível original. A escuta e a calibração com hardware ficam pendentes.

Em um benchmark offline no mesmo Mac ARM64, com compilação otimizada, 48 kHz e blocos de 128, o modo II isolado passou de 20 para 43 µs por bloco na mediana de sete passagens. As duas receitas usam um estágio de sobreamostragem de 4×.

## Rodada 2 — Yellow Drive

O `stomp.yellow-drive` usa como referência o Boss SD-1 original, placa ET5212-510A. O estágio de Drive resolve a corrente na realimentação de 33 kΩ mais o potenciômetro de 1 MΩ, com um ramo RC de 4,7 kΩ e 47 nF que dá menos ganho aos graves. O sinal direto se soma à tensão da realimentação. Um diodo conduz em um sentido e dois em série no outro, o que produz o segundo harmônico durante a clipagem. O **Tone** usa a rede ativa de 20 kΩ, incluindo C6 de 10 nF em paralelo com a realimentação. O **Level** ajusta a fração da saída entregue ao amp. [Esquema original do Boss SD-1](https://www.synfo.nl/servicemanuals/Boss/BOSS_SD-1_SERVICE_NOTES.pdf#page=2) · [Descrição dos controles e da clipagem](https://www.boss.info/global/products/sd-1/)

Os amplificadores operacionais e buffers são ideais. O modelo usa diodos de silício nominais, posição elétrica linear para Tone e Level e acoplamento de saída aproximado. A solução de clipagem roda com sobreamostragem de 4×. Presets antigos convertem a posição relativa de Drive e Level e recebem Tone em 0,5 ao abrir. O mesmo ID preserva a ordem e o bypass. A troca dos estágios muda o timbre e o volume dos presets.

Senoides de 0,2 s a 48 kHz, em blocos de 128, com análise dos últimos 0,1 s. No painel revisado, Drive está em 0,263, Tone em 0,5 e Level em 0,4. Esses valores correspondem à migração dos ajustes padrão anteriores.

| Medição na saída do pedal | Receita anterior | Receita revisada |
| --- | ---: | ---: |
| Ganho a 80 Hz com pico de entrada 0,0001 | +9,54 dB | +1,83 dB |
| Ganho a 1 kHz com pico de entrada 0,0001 | +9,54 dB | +19,77 dB |
| Segundo harmônico a 1 kHz com pico de entrada 0,005 | Abaixo de −100 dBc | −29,38 dBc |
| Ganho da fundamental a 1 kHz com pico de entrada 0,25 | +8,45 dB | −2,07 dB |

Em sinal fraco, abrir Tone do mínimo ao máximo levantou 4 kHz em 18,18 dB. Os testes conferem que a nova curva favorece os médios em sinal fraco, comprime a fundamental sob clipagem e produz segundo harmônico. A verificação inclui blocos de 64 e 128, em 44,1, 48 e 96 kHz. No CLI, a receita nova e a migração de um preset com os ajustes padrão produziram WAVs idênticos.

Os arquivos em `audio/previews/yellow-drive-sd1/` usam a mesma DI em lá blues, com American Clean ou Tweed ’59 e Factory Brit 4x12. Há comparativos com os ajustes padrão e com Drive no mínimo e Level no máximo, sempre com a receita anterior primeiro e RMS igualado depois do gabinete. Os arquivos separados guardam o nível original. Na regulagem de boost, o RMS do rig revisado ficou 3,01 dB acima da receita anterior no American Clean e 0,78 dB no Tweed ’59. A escuta e a calibração com uma unidade física ficam pendentes.

Em um benchmark offline no mesmo Mac ARM64, com compilação otimizada, 48 kHz e blocos de 128, o pedal isolado passou de 19 para 29 µs por bloco na mediana de sete passagens. As duas receitas usam um estágio de sobreamostragem de 4×.

## Rodada 2 — Clean Boost

O mesmo `stomp.clean-boost` passa a usar o circuito não inversor do MXR Micro Amp clássico como referência. Os resistores de 56 kΩ e 2,7 kΩ, o potenciômetro reverso de 500 kΩ e o capacitor de 4,7 µF determinam o ganho e a resposta nos graves. O modelo inclui os capacitores de acoplamento e realimentação e aproxima a largura de banda do TL061. Uma unidade digital representa um volt na escala nominal. A excursão máxima segue os +6 dBV de saída especificados pela Dunlop, com um joelho simétrico estimado. O modelo aproxima um pedal a 9 V com a carga de saída fixa. A transição do amplificador operacional para a saturação e o taper do potenciômetro ainda precisam de comparação com uma unidade física. [Manual do M133](https://www.jimdunlop.com/content/manuals/M133.pdf#page=2) · [Esquema de referência](https://generalguitargadgets.com/pdf/ggg_mamp_sc.pdf) · [Dados do TL061](https://www.ti.com/product/TL061)

O Gain nominal padrão continua perto de +6 dB. Os presets que identificam o pedal convertem o multiplicador antigo para uma posição que aproxima o mesmo ganho em banda média. Configurações antigas abaixo da faixa, incluindo zero e valores negativos, passam ao mínimo de +0,52 dB. O pedal permanece na mesma posição da cadeia e conserva o bypass salvo.

Com o pedal isolado em 48 kHz e blocos de 128, foram medidos senos de 0,5 s na metade final. Em 1 kHz, a fundamental ganhou 0,52 dB no mínimo, 6,02 dB no padrão e 26,34 dB no máximo com pico de entrada 0,02. No máximo, com pico 0,25, a fundamental ganhou 22,69 dB e o terceiro harmônico ficou em −13,66 dBc. Com pico 0,10 ou menor nessa frequência, o terceiro harmônico ficou abaixo de −100 dBc. Os testes cobrem 44,1, 48 e 96 kHz, em blocos de 64 e 128, e verificam a migração de presets.

Na mesma DI em lá blues, a diferença de RMS em relação ao bypass foi medida na entrada do amp e depois do amp com Factory Brit 4x12.

| Ponto de medição | Gain padrão | Gain máximo |
| --- | ---: | ---: |
| Entrada do amp | +6,02 dB | +25,81 dB |
| Após American Clean e caixa | +4,52 dB | +11,97 dB |
| Após Tweed ’59 e caixa | +1,68 dB | +3,29 dB |
| Após Modern Hi-Gain e caixa | +0,54 dB | +1,16 dB |

Os WAVs em `audio/previews/clean-boost-micro-amp/` tocam bypass, padrão e máximo nessa ordem, com o RMS igualado depois da caixa. Os arquivos separados preservam as diferenças de volume. No American Clean, todos receberam −0,35 dB para caber no WAV inteiro. O CSV conserva os níveis antes desse ajuste. Picos acima de 0 dBFS antes do amp foram medidos no buffer em ponto flutuante. A escuta de validação com hardware fica pendente.

Em um benchmark offline no mesmo Mac ARM64, com compilação otimizada, 48 kHz e blocos de 128, o pedal isolado passou de 0,27 para 20,34 µs por bloco na mediana de sete passagens. A sobreamostragem de 4× para conter aliasing quando o estágio clipa acrescenta cerca de 32 amostras, ou 0,66 ms a 48 kHz.

## Rodada 2 — Round Fuzz

O `stomp.round-fuzz` agora usa um modelo do Fuzz Face de germânio com dois transistores AC128, alimentação de 9 V e realimentação de 100 kΩ. O potenciômetro Fuzz de 1 kΩ regula quanto o capacitor de 20 µF desvia a realimentação em áudio. A saída vem da derivação de 470 Ω, passa pelo capacitor de 10 nF e usa o potenciômetro Level de 500 kΩ. Bias é um ajuste do IbiFX que varia o resistor do coletor do segundo transistor de 5,6 a 10,8 kΩ, com 8,2 kΩ no centro. [Dunlop Fuzz Face](https://www.jimdunlop.com/fuzz-face-distortion/) · [Esquema e análise do circuito, pp. 117–121](https://www.hsu-hh.de/ant/wp-content/uploads/sites/699/2019/10/Dempwolf_Diss_Druckversion.pdf#page=126) · [Modelo dos AC128, figura 7 e tabelas 3–4](https://re.public.polimi.it/retrieve/4a5df4ec-4ef9-46a0-b989-17241e5ccf5c/Explicit_Modeling_of_Audio_Circuits_with_Multiple_Nonlinearities_for_Virtual_Analog_Applications.pdf#page=7)

O DSP calcula o ponto de repouso do circuito e resolve a interação entre os transistores e os capacitores com sobreamostragem de 4×. Uma unidade digital representa um volt na escala nominal. A impedância do captador é aproximada por uma resistência de fonte fixa de 5 kΩ. Os transistores têm parâmetros nominais e Level usa posição elétrica linear. A escuta e a calibração com uma unidade física ficam pendentes.

Presets antigos identificados como Round Fuzz passam de `Gain → AsymmetricClipper` para `RoundFuzz`. A conversão preserva a posição relativa de Fuzz e o bypass, leva o Bias de fábrica das duas receitas antigas para o centro e começa com Level no máximo. No CLI, inserir o pedal pelo catálogo e migrar um preset com os ajustes de fábrica gerou WAVs idênticos.

O pedal isolado foi medido a 48 kHz em blocos de 128. A varredura usou três posições de Fuzz e três de Bias com a mesma DI em lá blues no nível original e a −20 dB. Também foram medidos senos de 80, 220 e 1.000 Hz com picos de 0,001, 0,01 e 0,25, em janelas de 0,25 s após 0,25 s de acomodação.

| Medição na mesma DI | Receita anterior | Revisada |
| --- | ---: | ---: |
| DI a −20 dB, Fuzz mínimo e Bias máximo, antes do amp | −44,44 dBFS RMS | −37,95 dBFS RMS |
| DI no nível original, ajustes padrão, antes do amp | −9,07 dBFS RMS | −18,62 dBFS RMS |
| Ajustes padrão, após American Clean e Factory Brit 4x12 | −13,05 dBFS RMS | −16,62 dBFS RMS |
| Ajustes padrão, após Tweed ’59 e Factory Brit 4x12 | −15,82 dBFS RMS | −15,93 dBFS RMS |

O maior pico do pedal revisado na DI foi −4,75 dBFS. O DC residual medido ficou abaixo de −159 dBFS nos senos e na DI em todas as posições testadas. Os testes cobrem 44,1, 48 e 96 kHz, em blocos de 64 e 128, incluindo notas fracas, transientes e migração. Um teste de estresse instrumentado com senos, ruído e automação convergiu em todos os 6,22 milhões de passos do circuito testados.

Os WAVs em `audio/previews/round-fuzz-ac128/` tocam a receita anterior primeiro, com o RMS igualado após a caixa. Os WAVs separados mantêm os níveis originais, e os CSVs guardam as medições. Em um benchmark offline no mesmo Mac ARM64 com compilação otimizada, a mediana passou de 21 para 156 µs por bloco de 128 a 48 kHz. As duas receitas usam sobreamostragem de 4×, com cerca de 32 amostras de atraso, ou 0,66 ms a 48 kHz.

## Rodada 2 — Green Siberian

O `stomp.green-siberian` agora segue o Sovtek Big Muff Pi V7C Tall Font. O primeiro estágio de emissor comum alimenta o divisor de Sustain de 100 kΩ/1 kΩ. Os dois estágios seguintes têm diodos de silício em antiparalelo com 47 nF em série na realimentação. Os três estágios usam realimentação de 470 kΩ e 500 pF. O Tone mistura os ramos de 20 kΩ/10 nF e 22 kΩ/3,9 nF num potenciômetro de 100 kΩ, com a carga do estágio de recuperação. O último transistor recupera o nível antes do Volume de 100 kΩ. [Esquema do V7C Tall Font](https://www.bigmuffpage.com/images/schematics/V7BMP_Schematic_GreenCivilWar_TallFontRussian.jpg) · [Controles do Green Russian](https://www.ehx.com/wp-content/uploads/2021/01/green-russian-big-muff-pi-manual.pdf)

O modelo usa ganho incremental dos transistores em torno do repouso, excursão limitada pela polarização e diodos com uma curva nominal de junção. Os estágios usam cargas fixas aproximadas. A escala nominal é de 1 V por unidade na entrada e 6 V por unidade na saída do estágio de recuperação do IbiFX. A escala de saída foi escolhida para manter margem em sinal forte. A comparação com um pedal físico fica pendente.

Presets identificados como Green Siberian passam dos seis módulos antigos para `GreenSiberian`. A migração preserva o bypass, a posição relativa de Sustain e Volume e leva o Tone padrão antigo para o centro. Ganhos de Volume acima de 0,50, gravados antes da correção de headroom, passam ao máximo.

Em 48 kHz com blocos de 128, foram medidos senos de 110, 220, 880 e 4.000 Hz com picos de 0,0001, 0,001 e 0,25. A janela usada foi a segunda metade de cada tom de 0,5 s. Com 880 Hz, pico de entrada de 0,25 e Sustain e Volume padrão, o Tone central ficou 6,57 dB abaixo do mínimo e 3,24 dB abaixo do máximo. Em sinal fraco, abrir o Tone do mínimo ao máximo reduziu 110 Hz em 14,89 dB e elevou 4 kHz em 11,11 dB. Os testes cobrem 44,1, 48 e 96 kHz e blocos de 64 e 128. Em um teste de estresse com senos, duas frequências simultâneas, ruído e automação, o maior pico medido com Volume máximo foi −0,08 dBFS.

Na mesma DI em lá blues, com os ajustes padrão, o modelo revisado entregou 11,25 dB a menos antes do amp. Depois do Factory Brit 4x12, a diferença foi de 9,33 dB no American Clean e 2,57 dB no Tweed ’59. Os WAVs da DI e de um acorde A5 montado com duas notas CC0 do FreePats estão em `audio/previews/green-siberian-tall-font/`. O acorde soma A2 da corda 2 e E3 da corda 3 da pasta `samples/bridge`, com E3 atrasado em 11 ms, e usa Sustain no máximo. Os arquivos de comparação tocam a versão anterior primeiro com o RMS igualado após a caixa. Os arquivos separados mantêm o nível original.

No CLI, o preset antigo com os ajustes de fábrica e o pedal inserido pelo catálogo produziram WAVs idênticos após a migração. No Mac ARM64, com compilação Release e o pedal isolado a 48 kHz, a mediana de sete passagens passou de 29,9 a 31,5 µs por bloco de 128. A revisão usa uma conversão 4× para os estágios do circuito, cerca de 0,66 ms de atraso dos filtros de conversão. Os dois clippers anteriores faziam duas conversões em série, cerca de 1,32 ms.

## Rodada 2 — Bakersfield Fuzz

O `stomp.bakersfield-fuzz` agora segue o Mosrite Fuzz-Rite de silício do esquema com dois TZ82. Cada estágio de emissor comum usa alimentação de 9 V e resistores de 470 kΩ no coletor e na realimentação para a base. Os capacitores de entrada e de acoplamento entre os estágios são de 50 nF. Depth mistura os dois coletores em oposição de fase por uma rede com dois capacitores de 2 nF e um potenciômetro de 350 kΩ. O potenciômetro de Volume de 33 kΩ carrega o cursor do Depth. [Esquema do Mosrite Fuzz-Rite](https://www.experimentalistsanonymous.com/diy/Schematics/Fuzz%20and%20Fuzzy%20Noisemakers/Mosrite%20Fuzz-Rite.pdf)

O modelo resolve as correntes dos dois transistores de silício e dos capacitores com sobreamostragem de 4×. Usa parâmetros nominais de junção, resistência de fonte fixa de 5 kΩ, potenciômetros lineares e uma carga seguinte de alta impedância. A escala nominal do IbiFX usa 1 V por unidade na entrada e 3 V por unidade na saída. Volume começa em 0,75. A comparação com um pedal físico segue pendente.

Presets identificados como Bakersfield Fuzz migram dos cinco módulos antigos para `BakersfieldFuzz`. A migração preserva o bypass e a posição relativa de Depth. Para Volume, preserva os extremos e leva os valores de fábrica das duas receitas anteriores ao novo padrão. O CLI gerou WAVs idênticos pelo catálogo e pelo preset antigo migrado com os valores de fábrica.

Em 48 kHz e blocos de 128, foram medidos senos de 110, 330, 880 e 1.600 Hz, com picos de 0,001, 0,01 e 0,25, na segunda metade de cada tom de 0,5 s. Com Depth em 0,55 e entrada de 330 Hz com pico de 0,25, a fundamental ficou 13,94 dB abaixo da saída em Depth mínimo e 10,93 dB abaixo da saída em Depth máximo. Nesse ponto, o terceiro harmônico ficou 3,31 dB acima da fundamental. Em 1.600 Hz e pico de entrada de 0,01, o terceiro harmônico passou de −27,17 a −12,09 dBc do mínimo ao máximo de Depth.

Os testes cobrem 44,1, 48 e 96 kHz, com blocos de 64 e 128. Um teste de estresse instrumentado com senos, ruído e varredura de Depth convergiu em todos os 13,82 milhões de passos e atingiu pico equivalente a −1,25 dBFS na escala de saída revisada. Em Release no Mac ARM64, a mediana de sete passagens passou de 16,8 a 85,5 µs por bloco de 128 em 48 kHz. Ambas as receitas usam um estágio de conversão 4×, com cerca de 0,66 ms de atraso dos filtros de conversão.

Na mesma DI em lá blues, nos ajustes padrão, a saída revisada ficou 11,99 dB abaixo da anterior antes do amp. Depois da caixa Factory Brit 4x12, a diferença foi de 10,45 dB no American Clean e 6,24 dB no Tweed ’59. Os WAVs e CSVs estão em `audio/previews/bakersfield-fuzzrite/`. Os comparativos tocam a versão anterior primeiro com RMS igualado após a caixa. Os arquivos de Depth tocam mínimo, 0,55 e máximo com RMS igualado, e os arquivos separados de antes e depois preservam o nível original.

## Rodada 3 — Noise Gate

O `stomp.gate` usa um modelo reduzido do Boss NS-2 em série. O detector tem o passa-alta de 47 nF/47 kΩ, cerca de 72 Hz, seguido de retificação de onda completa. O capacitor equivalente a C19 (4,7 µF) recebe carga rápida e descarrega pelo ramo de 4,7 kΩ e Decay de 250 kΩ. A tensão controla um VCA linear inspirado no M5207L01. A revisão troca a comutação com hold fixo de 50 ms por atenuação progressiva. Os tempos de carga, os limiares do VCA, a faixa de bloqueio do diodo e a calibração da entrada são aproximações. A comparação com uma unidade física fica pendente. [Manual Boss](https://static.roland.com/assets/media/pdf/NS-2_e01_W.pdf) · [Esquema do NS-2](https://schematicsonline.com/wp-content/uploads/2022/11/Boss-NS-2-Noise-Supressor.pdf) · [Dados do VCA Mitsubishi](https://www.raffia.ch/content/datasheets/volume15/M5207L01-L05_DualVCA_Mitsubishi%282%29.pdf#page=3)

Os presets conservam `NoiseGate`, Threshold em amplitude, Release na escala nominal de 0,01 a 1 s e os padrões de 0,005 e 0,15. A faixa nominal de Release percorre a constante RC de aproximadamente 22 ms a 1,20 s. O tempo até silenciar depende também do nível detectado. Threshold em zero deixa o sinal passar integralmente. No CLI, abrir um preset já salvo e inserir o pedal pelo catálogo produziu o mesmo WAV. O bypass preservou cada amostra da DI.

Na bancada em 48 kHz, foi aplicado um tom de 220 Hz com pico 0,10 por 200 ms, seguido de zumbido de 60 Hz com pico 0,001. O tempo é contado a partir da troca de sinal até alcançar a atenuação indicada no RMS do zumbido, em janelas de 16,7 ms.

| Threshold 0,005 | −3 dB antes | −3 dB revisado | −60 dB antes | −60 dB revisado |
| --- | ---: | ---: | ---: | ---: |
| Release 0,01 | 72 ms | 27 ms | 138 ms | 50 ms |
| Release 0,15 | 122 ms | 172 ms | 1.105 ms | 323 ms |
| Release 0,50 | 240 ms | 543 ms | 3.522 ms | 1.013 ms |

Um tom de 220 Hz com pico 0,0065, tocado a partir do silêncio com os ajustes padrão, ficou mudo na receita anterior. No modelo revisado, a perda de nível foi de 1,77 dB nos primeiros 5 ms e de 0 dB após estabilizar. Num ensaio com DI em lá blues, uma nota A2 do banco CC0 FreePats, zumbido de 60 Hz e ruído, o pedal revisado silenciou a janela de pausa após a primeira frase. A receita anterior deixou −86,40 dBFS RMS na mesma janela. Entre 3,5 e 4 s da nota A2, a receita anterior entregou −57,29 dBFS RMS. O modelo revisado entregou −62,25 dBFS com Release em 0,15 e −60,21 dBFS com Release em 0,50. Os WAVs de `audio/previews/noise-gate-ns2/` incluem o pedal isolado e o Modern Hi-Gain com Factory Brit 4x12. A receita anterior toca primeiro, com os níveis originais preservados.

Os testes conferem a curva RC, ataque, notas fracas, bend, silêncio e independência do tamanho de bloco em 44,1, 48 e 96 kHz. Em benchmark offline otimizado no Mac ARM64, a mediana de sete passagens passou de 0,53 para 0,31 µs por bloco de 128 a 48 kHz. O detector atua em tempo real sobre o áudio, sem buffer de antecipação.

## Rodada 3 — Orange Squeeze

O `stomp.orange-squeeze` agora segue o MXR Dyna Comp com CA3080. Um seguidor de emissor isola a entrada. A entrada inversora do OTA recebe o sinal, e a não inversora recebe o mesmo sinal pelo trimmer de 2 kΩ, carregada por 1 MΩ e por 15 kΩ‖10 nF em série com 1 µF. O OTA amplifica a diferença, cerca de 18 dB abaixo do sinal nos médios e crescente nos agudos. A carga de 150 kΩ‖1 nF desfaz essa ênfase. Um divisor de fase alimenta dois retificadores com acoplamento de 10 nF, 1 MΩ e diodo de proteção. Eles descarregam o capacitor de 10 µF carregado por 150 kΩ. A tensão desse capacitor passa pelo seguidor Q5, por **Sensitivity** (500 kΩ) e por 27 kΩ e define a corrente Iabc do OTA. **Output** é o potenciômetro de 50 kΩ após 50 nF e 10 kΩ. [Análise do circuito](https://www.electrosmash.com/mxr-dyna-comp-analysis) · [Lista de componentes de uma réplica](https://generalguitargadgets.com/pdf/ggg_dnr_dc_bom.pdf) · [Dados do CA3080](https://www.electrosmash.com/images/tech/mxr-dyna-comp/ca3080_datasheet.pdf)

O OTA usa a curva tanh ideal do par diferencial, com o trimmer centrado e sem a impedância de entrada do CA3080. O buffer de entrada é ideal. Os transistores têm parâmetros nominais e a saturação dos retificadores perto de 0 V é aproximada. A excursão do divisor de fase usa os limites de corte e saturação calculados no repouso. Sensitivity é linear, como o potenciômetro da lista de componentes, e Output usa uma aproximação de taper de áudio. A escala nominal é de 1 V por unidade, e o modelo roda com sobreamostragem de 4×. O ruído do CA3080 não foi modelado. A escuta e a comparação com uma unidade física ficam pendentes.

Presets identificados como Orange Squeeze passam de `Gain → Compressor → Gain` para `OrangeSqueeze`. Sensitivity leva o padrão antigo 2 ao centro e os extremos 1 e 6 aos extremos. Output preserva o nível relativo ao padrão antigo 3, limitado ao máximo do potenciômetro. O bypass e os módulos vizinhos são preservados. O Iron Clamp tem a mesma estrutura de três módulos e continua intacto. No CLI, o pedal inserido pelo catálogo e um preset antigo com os ajustes de fábrica geraram WAVs idênticos.

O pedal isolado foi medido a 48 kHz em blocos de 128. A curva estática usa senos de 110, 440 e 1.760 Hz com picos de −48 a 0 dBFS, medidos no último terço de 1,5 s. Ataque e recuperação usam 220 Hz por 1 s a −30 dBFS de pico, 1 s a −10 dBFS e 2 s a −30 dBFS, com janelas de um período a cada 1 ms. Na tabela, Sensitivity está no centro e Output no padrão de cada receita.

| Medição | Receita anterior | Revisada |
| --- | ---: | ---: |
| Diferença de saída entre −30 e −12 dBFS a 440 Hz | 2,53 dB | 3,90 dB |
| Sobressinal no início do trecho forte | 9,88 dB | 12,88 dB |
| Ataque até 1 dB do nível final | 18 ms | 48 ms |
| Recuperação até 3 dB do nível final | 707 ms | 912 ms |
| Recuperação até 1 dB do nível final | 863 ms | 1.494 ms |

Com Sensitivity no máximo, o ataque cai para 5 ms e os dois trechos saem a 0,32 dB um do outro. Abaixo do limiar, 110 Hz ficou 1,18 dB abaixo de 440 Hz e 1.760 Hz ficou 0,15 dB abaixo, porque a ênfase na entrada e a carga do OTA quase se cancelam.

A frase de DI alterna notas A2 e D3 do banco CC0 FreePats, cada uma em 1,6 s, e termina com uma A2 de 5 s. As amostras vêm normalizadas, então as palhetadas fortes foram levadas a pico de 0,4 e as leves a 14 dB abaixo. A diferença entre forte e leve foi medida nos primeiros 300 ms de cada nota, e a queda do sustain entre 0,2–0,5 s e 3,5–4 s da nota longa.

| Medição na frase | Entrada | Anterior | Revisada |
| --- | ---: | ---: | ---: |
| Diferença forte − leve, Sensitivity mínimo / centro / máximo | 11,64 dB | 4,24 / 4,47 / 4,62 dB | 7,85 / 6,66 / 0,77 dB |
| Queda do sustain, Sensitivity no centro | 9,77 dB | 0,11 dB | 0,36 dB |

Na receita anterior, Sensitivity mudava pouco o nivelamento. Na revisada, o curso vai de compressão leve a quase nenhuma diferença entre as palhetadas. Com Sensitivity no centro, Output em 0,5, 0,75, 0,85 e 1 deixou o RMS da frase em −11,86, −1,62, +2,31 e +8,14 dB em relação à entrada. Depois do Factory Brit 4x12, o RMS ficou em −22,40 dBFS em bypass, −18,89 na receita anterior e −20,27 na revisada com o American Clean. Com o Tweed ’59 os valores foram −15,87, −14,27 e −14,38 dBFS.

Os WAVs em `audio/previews/orange-squeeze-dynacomp/medicoes/` tocam bypass, receita anterior e revisada nessa ordem, com o RMS igualado após a caixa. Os arquivos `*-sensitivity-tres-posicoes.wav` tocam mínimo, centro e máximo, e os separados mantêm o nível original. Os testes cobrem 44,1, 48 e 96 kHz, blocos de 64 e 128, migração e um teste de estresse com ruído, rajadas e automação. Num Ryzen 5 4600G com compilação Release, a mediana de sete passagens passou de 4,88 para 83,92 µs por bloco de 128 a 48 kHz. A receita anterior não tinha sobreamostragem. A revisada acrescenta cerca de 32 amostras de atraso, ou 0,66 ms a 48 kHz.

Para repetir, converta as quatro notas para WAV mono a 48 kHz e use uma pasta nova. [Ferramenta de auditoria](../tools/squeeze_audit.cpp)

```sh
cmake --build build-release --target ibifx_squeeze_audit
D=audio/previews/orange-squeeze-dynacomp/di; mkdir -p $D
for n in A2_s2_01 A2_s2_soft_01 D3_s3_01 D3_s3_soft_01; do
  ffmpeg -i "EGuitarFSBS-direct SFZ+FLAC-20220911/samples/bridge/$n.flac" -ac 1 -ar 48000 -c:a pcm_f32le $D/$n.wav
done
./build-release/ibifx_squeeze_audit audio/previews/orange-squeeze-dynacomp/medicoes-nova \
  $D/A2_s2_01.wav $D/A2_s2_soft_01.wav $D/D3_s3_01.wav $D/D3_s3_soft_01.wav
```

### Orange Squeeze ao lado da referência

A comparação de 29/12/2026 não pediu mudança. A referência também tem Sensitivity e Output.

| Medida | IbiFX | Referência |
| --- | ---: | ---: |
| Patamar com sinal forte (Output em 0,85 e em 0,5) | −13,9 dBFS | −13,2 dBFS |
| Diferença de nível entre Sensitivity 0 e 10, entrada a −50 dBFS | 25,5 dB | 25,5 dB |
| Volta 0,7 s depois de um trecho forte, Sensitivity 5 | +7,8 dB | +7,9 dB |
| Terceiro harmônico a 0 dBFS | −17 dB | −16 dB |
| Diferença de timbre na DI, em cinco posições | 0,4 a 0,7 dB | — |

## Rodada 3 — Iron Clamp

O `stomp.iron-clamp` é um pedal do IbiFX, com referência apenas inferida. A revisão partiu da função descrita no catálogo: ataque de 1 ms para pegar a palhetada, release curto para soltar entre os chugs, ratio 12 para aproximar palm mutes e notas abertas, e Blend para devolver a definição da palhetada.

A primeira auditoria da receita `Gain → Compressor → Gain` mostrou três problemas. Blend misturava o comprimido com um seco que também passava por Sensitivity e Output, com ×6 de ganho nos padrões. Por isso o nível do riff subia 21,45 dB do Blend 1 ao 0. O detector seguia o pico de cada ciclo e modulava o ganho dentro do Mi grave, com terceiro harmônico entre −45,33 e −49,96 dBc em −24 e −12 dBFS. O release linear de 80 ms levava 211 ms para voltar a 1 dB do nível final depois de uma nota forte.

O mesmo ID agora usa o módulo `IronClamp`. O detector toma o maior pico das duas últimas janelas de 20 ms, o que sempre inclui um ciclo inteiro até 50 Hz. A redução de ganho é suavizada em dB, com ataque de 1 ms e release de 30 ms, com ratio 12 e joelho rígido. Sensitivity move o limiar de −28 a −44 dBFS de pico na entrada. A compensação mantém uma palhetada de −12 dBFS no mesmo nível em todo o curso. Blend mistura esse sinal com o seco em ganho unitário, e Output vai de −24 a +12 dB depois da mistura. O módulo não usa sobreamostragem nem acrescenta atraso. O `Compressor` genérico, usado pelo CLI e por presets avulsos, continua igual.

A conversão dos presets preserva o nível total e a proporção entre seco e comprimido numa palhetada de −12 dBFS. Na receita anterior, o seco respondia por 58% da saída nesse ponto, mesmo com Blend em 0,9. Por isso o Blend padrão passa a 0,416, e os ajustes de fábrica antigos levam aos novos padrões. Bypass e módulos vizinhos são preservados. No CLI, o pedal inserido pelo catálogo e um preset antigo com os ajustes de fábrica geraram WAVs idênticos.

A frase usa palm mutes de E2 do banco CC0 FreePats, com passa-baixa de 800 Hz e decaimento de 70 ms, em grupos de oito semicolcheias. Cada grupo termina num acorde A5 aberto, com A2 e E3 atrasado em 11 ms. Os palm mutes têm pico de 0,25 e os acordes de 0,5. A diferença de nível usa o RMS dos 50 ms iniciais de cada batida. A crista compara o pico dos 5 ms iniciais com o RMS de 5 a 40 ms. O pedal isolado foi medido a 48 kHz em blocos de 128, com os ajustes padrão de cada receita e a frase a 160 BPM.

| Medição | Entrada | Anterior | Revisada |
| --- | ---: | ---: | ---: |
| Palm mute − acorde aberto | −5,56 dB | −3,73 dB | −3,97 dB |
| Crista do ataque dos palm mutes | −1,15 dB | 0,83 dB | −0,18 dB |
| Ataque do 8º palm mute − 1º | 0 dB | −3,41 dB | −3,91 dB |
| RMS do riff com Blend 1 / padrão / 0 | −20,47 dBFS | −26,36 / −20,10 / −4,91 dBFS | −22,51 / −21,22 / −20,23 dBFS |
| H3 num Mi grave sustentado a −12 dBFS | — | −49,96 dBc | −124,81 dBc |
| Recuperação até 1 dB, após 0,5 s a −12 dBFS | — | 211 ms | 96 ms |

O nivelamento e a queda do ataque ao longo do grupo ficaram próximos da receita anterior. A cauda de cada palm mute ainda está acima do limiar quando o seguinte começa, por isso só o primeiro do grupo chega sem redução. A 200 BPM o 8º palm mute ficou 4,86 dB abaixo do 1º, contra 4,22 dB antes. Depois do Factory Brit 4x12, o RMS do riff ficou em −16,29 dBFS em bypass, −16,13 na receita anterior e −16,25 na revisada com o Modern Hi-Gain. Com o Brit 800, os valores foram −15,69, −15,50 e −15,63 dBFS.

A recuperação usa 220 Hz por 0,5 s a −30 dBFS de pico, 0,5 s a −12 dBFS e 1 s a −30 dBFS. O H3 foi medido com janela de Hann na segunda metade de 1 s. Sem a janela, o vazamento da fundamental aparecia perto de −44 dBc. Os testes cobrem 44,1, 48 e 96 kHz, blocos de 64 e 128, os dois caminhos de migração, graves de 55 e 82 Hz e automação dos controles. Num Ryzen 5 4600G com compilação Release, a mediana de sete passagens foi de 3,35 µs por bloco de 128 na receita anterior e 3,70 µs na revisada.

Os WAVs em `audio/previews/iron-clamp/medicoes/` tocam bypass, receita anterior e revisada com o RMS igualado após a caixa, e os arquivos separados mantêm o nível original. A escuta com riffs reais fica pendente. [Ferramenta de auditoria](../tools/clamp_audit.cpp)

```sh
cmake --build build-release --target ibifx_clamp_audit
D=audio/previews/iron-clamp/di; mkdir -p $D
for n in E2_s1_01 A2_s2_01 E3_s3_01; do
  ffmpeg -i "EGuitarFSBS-direct SFZ+FLAC-20220911/samples/bridge/$n.flac" -ac 1 -ar 48000 -c:a pcm_f32le $D/$n.wav
done
./build-release/ibifx_clamp_audit audio/previews/iron-clamp/medicoes-nova $D/E2_s1_01.wav $D/A2_s2_01.wav $D/E3_s3_01.wav
```

## Rodada 3 — Seven Band EQ

O `stomp.seven-band` usa o `GraphicEQ`: sete filtros peaking em cascata com fórmulas do RBJ Audio EQ Cookbook, centros de 100 Hz a 6,4 kHz espaçados de uma oitava, ±15 dB por banda e Level depois. [Audio EQ Cookbook](https://www.w3.org/TR/audio-eq-cookbook/)

Cada ponto usa um seno de 0,5 s com amplitude 0,1, medido na segunda metade com janela de Hann, numa grade de 1/24 de oitava entre 31 Hz e 16 kHz. A versão anterior, com Q 1,4 e o ganho do slider aplicado direto em cada filtro, era plana com tudo em 0 dB e dava ±15,00 dB no centro de uma banda movida sozinha. As bandas vizinhas, porém, se somavam: com todas em +15 dB a resposta ia de +16,19 a +23,65 dB entre 100 Hz e 6,4 kHz, e com todas em +6 dB, de +6,24 a +8,84 dB.

O módulo agora resolve o ganho interno de cada banda com uma matriz de interação, como no equalizador em cascata de Välimäki e Liski. O alvo são os sliders nos sete centros e a média dos vizinhos nos seis pontos geométricos entre eles. A primeira estimativa usa a resposta de cada banda com ganho protótipo de 17 dB, e a segunda refaz a matriz com os ganhos estimados. Os ganhos internos ficam limitados a ±40 dB. Com a correção, Q 1,0 deu o menor erro entre as larguras testadas (0,8, 1,0, 1,1, 1,2 e 1,4). O cálculo roda só quando um slider ou a taxa muda, e o processamento continua com os mesmos sete biquads sem atraso. [Accurate cascade graphic equalizer](https://doi.org/10.1109/LSP.2016.2645280)

O erro é a maior distância entre a resposta e os sliders nos centros, e entre a resposta e a interpolação linear dos sliders por oitava de 100 Hz a 6,4 kHz. A 48 kHz:

| Sliders | Centros antes | Centros depois | Entre centros antes | Entre centros depois |
| --- | ---: | ---: | ---: | ---: |
| Todas em +15 dB | 8,66 dB | 0,59 dB | 8,65 dB | 0,61 dB |
| Todas em +6 dB | 2,84 dB | 0,18 dB | 2,84 dB | 0,19 dB |
| Duas vizinhas em +15 dB | 4,17 dB | 0,41 dB | 4,10 dB | 0,77 dB |
| Sorriso: +12, +6, 0, −6, 0, +6, +12 | 2,35 dB | 0,17 dB | 2,37 dB | 0,54 dB |
| Médios: −4, 0, +6, +8, +6, 0, −4 | 2,23 dB | 0,11 dB | 2,27 dB | 0,32 dB |
| Zigue-zague ±6 dB | 2,12 dB | 0,14 dB | 1,99 dB | 1,06 dB |
| Zigue-zague ±15 dB | 6,17 dB | 0,26 dB | 5,85 dB | 1,77 dB |

Os valores em 44,1 e 96 kHz ficaram próximos e estão em `erros.csv`. Com uma banda sozinha em ±15 dB, o centro passou a ±15,36 dB e a largura em meia altura ficou em 0,88 oitava, porque as vizinhas compensam a saia do sino. Com tudo em 0 dB o módulo continua exatamente plano. A mudança altera o som dos presets que usam o Seven Band EQ com bandas vizinhas fora de 0 dB, que passam a soar como os sliders indicam.

Os testes de [`test_graphic_eq.cpp`](../tests/test_graphic_eq.cpp) conferem a resposta plana, ±12 dB nos centros, o isolamento entre bandas distantes, o Level e as bandas vizinhas juntas em 44,1, 48 e 96 kHz. [Ferramenta de auditoria](../tools/eq_audit.cpp)

```sh
cmake --build build-release --target ibifx_eq_audit
./build-release/ibifx_eq_audit audio/previews/seven-band/medicoes-nova
```

### Seven Band pela referência medida

A matriz de interação, descrita acima, faz a curva passar pelos sliders, mas estreita cada banda. Na referência, os sinos se somam: uma banda em +15 dB leva +5 dB às vizinhas, e bandas vizinhas empurram juntas. O pedal novo usa a voz 1, que põe cada slider direto no seu sino, com Q 1 e correção de largura nos agudos. Presets salvos continuam na matriz.

| Sliders | Antes, maior diferença até a referência | Agora |
| --- | ---: | ---: |
| Uma banda em +15 dB | 4,7 a 4,9 dB | até 0,5 dB |
| Sorriso: +12, +6, 0, −6, 0, +6, +12 | 3,5 dB | 0,4 dB |
| Médios: −4, 0, +6, +8, +6, 0, −4 | 3,6 dB | 0,1 dB |
| Todas em +15 dB | 13,3 dB | 0,5 dB |

As diferenças são de 60 Hz a 10 kHz. Com todas as bandas em +15 dB, o pico chega a +28,8 dB, como na referência; o Level compensa.

## Rodada 4 — Chrome Wah

O `stomp.chrome-wah` usa o Ibanez WH-10 como referência. O manual descreve o DEPTH como o ganho do efeito, de +6 a +12 dB, desenha os picos sobre uma linha plana e sugere usar o pedal parado como equalizador de reforço. A chave de faixa leva a varredura de 350 Hz–2,2 kHz para 175 Hz–1,1 kHz. No esquema levantado por Dirk Hendrik, um transistor soma o sinal seco à saída do filtro de dois amplificadores operacionais, com o potenciômetro de Depth no caminho do filtro. [Manual do WH10V2](https://www.hoshinogakki.co.jp/pdf/ibanez/manual/en/electronics/WH10V2.pdf) · [Esquema do WH10](http://www.dirk-hendrik.com/wh10.pdf)

A receita anterior tratava o pedal como um wah de indutor: saída igual a duas vezes o passa-banda mais um quarto do passa-baixa, com Q ajustável por Resonance. Fora do pico o sinal caía: o grave ficava 9 a 12 dB abaixo da entrada e o agudo ainda mais. O pico seguia a faixa nominal, com +6,6 dB em Q 3 e +10,1 dB em Q 10. Numa DI com notas A2 e D3 do FreePats, o RMS passava de +0,78 dB no calcanhar para −9,97 dB na ponta, uma queda de 10,75 dB ao longo do curso.

O mesmo ID agora soma ao sinal seco o passa-banda de pico unitário, multiplicado por 10^(Depth/20) − 1. O SVF continua na forma TPT, com Q fixo em 3 e centro exponencial. **Depth** vai de +6 a +12 dB, com 9 dB no padrão, e **Range** escolhe guitarra ou baixo. Posição, Depth e Range têm rampa de 20 ms. A topologia exata dos dois estágios no esquema levantado à mão não foi reproduzida; o modelo segue a estrutura e as especificações publicadas.

Presets com o Q antigo migram para Depth: Q 3 vai a 9 dB, Q 1,5 a 6 dB e Q 10 a 12 dB, com interpolação linear em cada trecho, Range em guitarra e a mesma posição do pedal. No CLI, um preset antigo com os ajustes padrão e o pedal inserido pelo catálogo geraram WAVs idênticos.

As medições usam senos de 0,3 s a 48 kHz, analisados na segunda metade, numa grade de 1/48 de oitava entre 100 Hz e 8 kHz.

| Medição | Receita anterior | Revisada |
| --- | ---: | ---: |
| Pico no calcanhar / meio / ponta | 351 / 872 / 2.198 Hz | 351 / 872 / 2.198 Hz |
| Ganho no pico, padrão | +6,60 dB | +9,00 dB |
| Largura 3 dB abaixo do pico, padrão | 0,46 oitava | 0,52 oitava |
| Ganho a 100 Hz com o pedal no calcanhar / na ponta | −9,36 / −11,96 dB | +0,31 / +0,01 dB |
| RMS da DI no calcanhar / meio / ponta | +0,78 / −5,32 / −9,97 dB | +4,36 / +1,30 / +0,24 dB |

O ganho no pico ficou entre 5,99 e 12,01 dB nos extremos de Depth, em todo o curso. Os testes conferem o reforço igual ao Depth em 44,1, 48 e 96 kHz, nas duas faixas e em três posições, além da migração. Com um seno de 220 Hz e o pedal balançando a 5 Hz, em degraus de CC MIDI ou saltando entre calcanhar e ponta a cada 100 ms, a energia acima de 6 kHz ficou em −64,68 dB, a mesma do pedal parado. O arquivo `balanco-2hz-american-clean.wav`, em `audio/previews/chrome-wah/medicoes/`, toca a DI com o pedal balançando a 2 Hz no American Clean com Factory Brit 4x12. A comparação com uma unidade física fica pendente. [Ferramenta de auditoria](../tools/wah_audit.cpp)

```sh
cmake --build build-release --target ibifx_wah_audit
./build-release/ibifx_wah_audit audio/previews/chrome-wah/medicoes-nova <di-mono.wav>
```

### Chrome Wah pela referência medida

A referência tem um pedal do mesmo tipo, com Pedal, Depth e a chave guitarra/baixo. Ele não aparece em nenhum preset de fábrica dela, por isso ficou de fora da primeira busca. A voz 0, descrita acima, segue o manual: deixa o som limpo inteiro e só soma o pico. A referência corta o resto do som. O pedal novo usa a voz 1, ajustada a 49 respostas medidas com cliques, em 28 posições do pedal, 7 Depths e nas duas faixas. Presets salvos continuam na voz 0.

| Medida | Antes | Agora | Referência |
| --- | ---: | ---: | ---: |
| Pico no calcanhar / meio / ponta | 350 / 877 / 2.200 Hz | 305 / 804 / 2.390 Hz | 305 / 808 / 2.393 Hz |
| Q do pico no calcanhar / ponta | 3 / 3 | 5,9 / 2,0 | 5,9 / 2,0 |
| Ganho no pico, Depth no mínimo / máximo | +6 / +12 dB | +7 / +16 dB | +7 / +16 dB |
| Ganho a 100 Hz, Depth no máximo, pedal no meio | 0 dB | −11,7 dB | −11,7 dB |
| Diferença média das curvas até a referência | 8,6 dB | 0,13 dB | |
| Timbre com DI e o pedal andando, Depth no meio / máximo | 2,9 / 5,8 dB | 0,2 / 0,2 dB | |
| Volume da DI com o pedal andando, Depth no meio / máximo | +2,7 / +4,5 dB | +1,5 / +7,3 dB | +1,3 / +7,2 dB |

As curvas vão de 50 Hz a 8 kHz; o pior ponto ficou a 0,4 dB. O Depth é uma mistura: ao subir, a faixa cresce e o seco some, até restar só o filtro. O curso tem dois trechos, com uma dobra na metade. A resposta da referência é a mesma com cliques de 0,02 a 0,8, então não há saturação para copiar.

O áudio da referência com o pedal andando foi montado a partir de 20 posições fixas, porque a versão de teste foi renderizada sem automação. Falta a audição com guitarra e pedal de expressão.

## Rodada 4 — Orange Swirl

O `stomp.orange-swirl` segue o MXR Phase 90. Cada um dos quatro estágios é um amplificador inversor com 47 nF e 24 kΩ em paralelo com um JFET na entrada não inversora. Com o JFET cortado, o corte fica em 141 Hz e os dois vales em 58,5 e 340,8 Hz. O oscilador de relaxação produz uma onda triangular na tensão de gate. O sinal seco e o defasado se misturam meio a meio. No block logo, R28 = 24 kΩ leva a saída do quarto estágio ao nó inversor do segundo, com 10 kΩ de realimentação. [Análise do circuito](https://www.electrosmash.com/mxr-phase90)

A receita anterior já usava quatro all-pass entre 141 e 1.600 Hz e a mistura meio a meio, mas varria o corte com um seno em oitavas. A realimentação devolvia a saída do quarto estágio à entrada do primeiro, com sinal positivo e uma amostra de atraso.

O módulo `Phaser` agora usa um LFO triangular. Na região linear, a condutância do JFET varia em linha reta com a tensão de gate, e o corte do estágio acompanha 1/24 kΩ mais essa condutância. Por isso o corte anda linear em Hz entre 141 e 1.600 Hz, os mesmos extremos de antes. Feedback soma à saída do segundo estágio −Feedback vezes a saída do quarto, como o R28. O laço pelos estágios 3 e 4 é resolvido em forma fechada na própria amostra. Feedback 0 continua sendo o script, e 0,417 corresponde ao block logo. A faixa de Speed, de 0,1 a 8 Hz, e o limite superior de 1.600 Hz não vêm do circuito. A curvatura RC do oscilador também não foi modelada. Os parâmetros não mudaram de nome nem de faixa. Presets com Feedback acima de 0 passam a soar com a topologia do R28.

Os vales foram medidos como caixa-preta. A entrada é ruído branco, e a resposta é a razão entre os espectros de saída e entrada em janelas de Hann de 2.048 amostras a cada 10 ms. A média usa 24 realizações de ruído, porque o LFO parte da mesma fase depois do reset. A resolução é de 23,4 Hz por bin, então o vale grave no extremo aparece entre 47 e 70 Hz. A 48 kHz, com Speed padrão de 0,5 Hz:

| Medição | Receita anterior | Revisada |
| --- | ---: | ---: |
| Vale grave: mínimo / 1º quartil / mediana / 3º quartil / máximo | 47 / 94 / 188 / 445 / 656 Hz | 70 / 211 / 352 / 516 / 656 Hz |
| Vale agudo: mínimo / mediana / máximo | 328 / 1.102 / 3.797 Hz | 352 / 2.062 / 3.773 Hz |
| Período com Speed 0,1 / 0,5 / 8 Hz | 9,985 / 2,000 / 0,124 s | 9,995 / 2,000 / 0,127 s |
| Maior ganho entre os vales com Feedback 0 / 0,35 / 0,7 | +0,35 / +2,46 / +7,07 dB | +0,42 / +2,65 / +7,69 dB |
| Vale mais fundo com Feedback 0 / 0,35 / 0,7 | −45,02 / −19,31 / −16,71 dB | −41,42 / −42,13 / −39,90 dB |
| RMS da DI com Feedback 0 / 0,7, relativo à entrada | −3,36 / −3,30 dB | −3,48 / −2,32 dB |

O vale passa mais rápido pelo grave e fica mais tempo nos médios. Na receita anterior, a realimentação estreitava a faixa útil e deixava os vales rasos. Com a topologia do R28, os vales continuam fundos e o meio entre eles sobe, como descreve a análise do circuito. Com Feedback em 0,417, o maior ganho foi de +3,29 dB. O teste confere esse ganho no corte contra a conta 0,5·(1 + 1/(1 − 0,417)), com tolerância de 0,3 dB. Os ganhos acima de 0 dB sem Feedback vêm do ruído da estimativa. [Ferramenta de auditoria](../tools/phaser_audit.cpp)

```sh
cmake --build build-release --target ibifx_phaser_audit
./build-release/ibifx_phaser_audit audio/previews/orange-swirl/medicoes-nova <di-mono.wav>
```

### Orange Swirl pela referência medida

A voz 0, descrita acima, soava fina ao lado da referência: o volume caía 3,7 dB ao ligar, e o vale agudo subia até quase 4 kHz. Presets salvos continuam nela, e o Brown Phase Rock ficou preso a ela no gerador. O pedal novo usa a voz 1, ajustada pela saída da referência, medida com trens de cliques.

- **Mistura:** seco e cópia se somam inteiros, sem o meio a meio.
- **Feedback:** a saída volta para a entrada do segundo estágio, e o laço passa por três estágios. A referência usa 0,368, e o ajuste de fábrica é 0,37. No grave a cópia ganha 1/(1 − 0,37); no agudo, 1/(1 + 0,37).
- **Varredura:** o corte vai de 696 a 2.077 Hz, com a curva de carga do oscilador. O modelo reproduz a resposta da referência com erro de 0,0004 parado e 0,0014 em movimento.

| Mesma DI | Antes | Agora | Referência |
| --- | ---: | ---: | ---: |
| Volume ao ligar, 1 Hz | −3,7 dB | +2,7 dB | +2,5 dB |
| Diferença de timbre em 0,25 / 1 / 4 Hz | 3,1 / 2,5 / 2,9 dB | 0,3 / 0,8 / 0,7 dB | — |

O resto da diferença vem do ponto do LFO em que cada nota cai. A referência não satura nesta medida. O Speed dela vai de 0,1 a 10 Hz em curva exponencial; o nosso continua de 0,1 a 8 Hz, linear.

## Rodada 4 — Silver Siren

O `stomp.silver-siren` usa o `Flanger`: linha de atraso com interpolação de Hermite, LFO triangular de 0,07 a 10 Hz, atraso de 0,8 ms até 0,8 + Range × 5,2 ms, Color como realimentação positiva até 0,9 e mistura fixa meio a meio. A referência é o Deluxe Electric Mistress. Medições publicadas de uma unidade dão de 0,8 a 6 ms no modo flanger e LFO triangular de 0,07 a 10 Hz. A descrição do circuito coloca um passa-alta antes do BBD, tira a realimentação depois do passa-alta da saída do BBD, pelo trimmer e pelo potenciômetro COLOR, e filtra a mistura final para recuperar a resposta plana. Os cortes desses filtros e o máximo do trimmer não estão publicados, por isso a rodada mediu o módulo sem mudar o DSP. [Medições de uma unidade](https://forum.fractalaudio.com/threads/moaee-electric-mistress-flanger.76166/page-5) · [Como o Mistress funciona](http://www.metzgerralf.de/elekt/stomp/mistress/how.shtml)

A medição repete o método do Orange Swirl: ruído branco, 24 realizações e janelas de Hann de 2.048 amostras a cada 10 ms. O primeiro vale do pente fica em 1/(2·atraso) e o segundo em 3/(2·atraso). A resolução de 23,4 Hz por bin limita o primeiro vale no grave, por isso o atraso máximo também foi estimado pelo segundo vale. Com Rate 0,3 Hz:

| Range | Atraso mínimo | Atraso máximo pelo segundo vale | Atraso máximo nominal | Período |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 0,79 ms | 0,80 ms | 0,80 ms | — |
| 0,7 | 0,82 ms | 4,57 ms | 4,44 ms | 3,36 s |
| 1 | 0,82 ms | 5,82 ms | 6,00 ms | 3,34 s |

O segundo vale ficou em média 2,97 a 3,01 vezes o primeiro, como num pente de atraso simples. Color muda a ressonância. Com Range 0,7, o maior ganho entre os vales foi de +1,38, +4,37 e +14,45 dB com Color em 0, 0,5 e 0,9. A conta da mistura, 0,5·(1 + 1/(1 − Color)), dá +14,8 dB em 0,9. Os vales mais fundos ficaram em −29,58, −16,41 e −13,72 dB, porque a realimentação positiva enche os vales enquanto levanta os picos. Na DI, o RMS ficou em −3,94, −4,43 e −2,18 dB em relação à entrada, e o pico subiu de −10,18 para −5,13 dBFS entre Color 0 e 0,9.

Com Rate 10 Hz, Range 1 e Color 0,9, rajadas de ruído com amplitude 1 produziram saída finita, com pico de 2,23. A ressonância de Color 0,9 chegava ao topo do espectro porque o modelo não tinha os filtros do BBD. [Ferramenta de auditoria](../tools/flanger_audit.cpp)

### Filtros do BBD na Silver Siren

O `Flanger` passou a ter um passa-baixa de Butterworth de segunda ordem antes da linha, como anti-aliasing, e outro depois, como reconstrução. A realimentação sai depois da reconstrução e volta pelo anti-aliasing, como no Mistress, então Color não ressoa acima do corte. A linha desconta o atraso de grupo dos dois filtros, √2/(2·fs·k) cada um após a bilinear, e o atraso total continua de 0,8 a 6 ms, como na unidade medida.

O corte de 12 kHz é uma estimativa. O artigo do DAFx-16 sobre o Deluxe Electric Mistress confirma os filtros de anti-aliasing e de reconstrução em volta do SAD1024 de 512 células, mas os valores aparecem só no esquema da figura. Com 512 células, 0,8 a 6 ms pedem clock de 320 a 42,7 kHz, e o Nyquist mais baixo fica em 21,3 kHz. Um relato de fórum fala em rebatimento acima de 12,5 kHz. O corte fica numa constante, `Flanger::kBbdFilterHz`, para trocar quando houver o esquema com valores. O passa-alta antes do BBD, que a descrição de Metzger compensa na mistura final, não entrou por falta do corte. [Simulação do Electric Mistress, DAFx-16](https://dafx16.vut.cz/dafxpapers/14-DAFx-16_paper_59-PN.pdf) · [Uso do SAD1024 no Mistress](https://www.diystompboxes.com/smfforum/index.php?topic=110407.0) · [BBD com filtros de entrada e saída, DAFx-18](https://www.dafx.de/paper-archive/2018/papers/DAFx2018_paper_12.pdf)

Com Range 0, atraso fixo de 0,8 ms, a resposta ao impulso dá o maior pico do pente em cada faixa. Sem os filtros, os picos tinham o mesmo ganho em todo o espectro.

| Color | Pico entre 1 e 4 kHz | Pico entre 14 e 20 kHz |
| ---: | ---: | ---: |
| 0 | 0,00 dB | −4,51 dB |
| 0,5 | +3,52 dB | −4,37 dB |
| 0,9 | +14,80 dB | −4,23 dB |

Os atrasos medidos pelo segundo vale ficaram em 0,80, 4,57 e 5,82 ms com Range 0, 0,7 e 1, iguais aos de antes. Na DI, o RMS com Color 0, 0,5 e 0,9 ficou em −3,94, −4,43 e −2,18 dB em relação à entrada, e o teste de estabilidade terminou com pico de 1,77. Os testes conferem o pico de +14,8 dB em 1.250 Hz com Color 0,9 e o pico de 17,5 kHz pelo menos 15 dB abaixo. As medições estão em `audio/previews/silver-siren/filtros-bbd/`.

```sh
cmake --build build-release --target ibifx_flanger_audit
./build-release/ibifx_flanger_audit audio/previews/silver-siren/medicoes-nova <di-mono.wav>
```

### Silver Siren pela referência medida

O atraso e o LFO triangular já estavam certos. O que mudou na voz 1, usada só pelo pedal novo:

- **Atraso:** de 0,547 ms até 0,547 + Range × 5,16 ms.
- **Grave:** a cópia fica 4,6 dB abaixo do seco no grave e 0,9 dB acima no agudo. O pente só é fundo de 1 kHz para cima. Os passa-baixas de 12 kHz saíram: a referência não tem esse corte.
- **Color:** devolve à linha a saída inteira, com o seco junto e sem o grave. No máximo, a volta é de 0,79.
- **Saturação:** a cópia é linear até um limite, e daí só 36% do excesso continua. Uma ênfase de agudos em volta faz as notas agudas chegarem lá antes. O ajuste, em 200, 1.000 e 3.000 Hz, tem erro de 0,4%.

| Mesma DI | Antes | Agora | Referência |
| --- | ---: | ---: | ---: |
| Volume, Range 7, Color 5 | −3,4 dB | −1,7 dB | −1,7 dB |
| Volume, Range 10, Color 10 | +2,9 dB | +0,5 dB | +0,6 dB |
| Diferença de timbre, Range 7, Color 5 | 1,3 dB | 0,5 dB | — |
| Diferença de timbre, Range 10, Color 10 | 4,2 dB | 0,7 dB | — |

A 96 kHz, com Color no máximo, o pico em 2 kHz fica 1,4 dB mais alto, porque a volta tem uma amostra fixa. O modo parado da referência, Filter Matrix, serviu para medir, mas não entrou no pedal.

## Rodada 4 — Ensemble Chorus e Blue Chorus

O `stomp.ensemble-chorus`, inspirado no Boss CE-1, e o `stomp.blue-chorus`, inspirado no Boss CE-2, usam o mesmo módulo `Chorus`. Eles diferem só nos valores padrão: o Ensemble usa Rate 0,5 Hz, Depth 0,65 e Mix 0,5, e o Blue usa Rate 0,8 Hz, Depth 0,5 e Mix 0,5. Com os controles do Blue, o Ensemble gerou o mesmo áudio amostra por amostra. A diferença de caráter não se sustenta fora dos padrões. Separar os dois exigiria dados do CE-1, como o pré-amplificador, o BBD de 512 estágios e o modo vibrato, que ficam fora desta rodada.

No CE-2, um BBD MN3007 de 1.024 estágios atrasa o sinal por 1.024/(2 × clock). Um LFO triangular de 0,3 a 3,5 Hz desloca o clock em torno de 110 kHz, e o Depth muda só a amplitude da varredura. As medições de clock e a fórmula dão de 3,7 a 6,2 ms com Depth no máximo. O modo chorus do CE-1 também usa LFO triangular. [Análise do CE-2](https://electrosmash.mas-effects.com/boss-ce-2-analysis.html) · [Medições do clock do CE-2](https://www.diystompboxes.com/smfforum/index.php?topic=89044.0) · [Emulação Coral Ensemble e fontes](https://github.com/dataforte-audio/coral-ensemble)

A versão anterior do módulo usava um seno e atraso de 5 ms mais Depth × 7 ms, até 12 ms. O módulo agora usa clock = 110 kHz × (1 + 0,251 × Depth × triângulo) e atraso = 1.024/(2 × clock). Depth 0 deixa 4,65 ms fixos, e Depth 1 varre de 3,7 a 6,2 ms. Os parâmetros mantêm nomes e faixas, inclusive Rate de 0,1 a 5 Hz, e os presets abrem sem migração. A banda limitada do BBD e o ruído de clock não foram modelados.

O atraso foi medido com impulsos a cada 10 ms, Mix 1 e interpolação parabólica do pico. A desafinação máxima vem da maior inclinação do atraso entre impulsos, e os valores antigos vêm da fórmula da versão anterior.

| Medição com os padrões | Ensemble anterior | Ensemble revisado | Blue anterior | Blue revisado |
| --- | ---: | ---: | ---: | ---: |
| Atraso mínimo / máximo | 5,00 / 9,55 ms | 4,00 / 5,55 ms | 5,00 / 8,50 ms | 4,14 / 5,31 ms |
| Desafinação máxima | 12,33 cents | 4,10 cents | 15,16 cents | 5,22 cents |

Pela fórmula, a desafinação revisada é de 3,75 e 4,23 cents, e a diferença vem da derivada medida em passos de 10 ms. Com Rate e Depth no máximo, a varredura chega a cerca de 49 cents. Na DI com notas A2 e D3, o RMS ficou 3,51 dB abaixo da entrada no Ensemble e 3,49 dB no Blue, como esperado na soma de seco e molhado meio a meio. O arquivo `ensemble-depois-blue.wav`, em `audio/previews/chorus/medicoes/`, toca os dois padrões em sequência. [Ferramenta de auditoria](../tools/chorus_audit.cpp)

Com o clock do BBD, os padrões anteriores desafinavam só 4 a 5 cents. Para voltar à faixa de antes e separar os dois pedais, o Ensemble passou a Rate 0,8 Hz e Depth 1, lento e largo, e o Blue a Rate 1,5 Hz e Depth 0,8, mais ondulado. Os dois valores de Rate ficam na faixa de 0,3 a 3,5 Hz do CE-2. Presets salvos guardam os próprios valores e não mudam. Medição com os novos padrões:

| Pedal | Rate / Depth | Atraso mínimo / máximo | Desafinação máxima | RMS na DI |
| --- | ---: | ---: | ---: | ---: |
| Ensemble | 0,8 Hz / 1 | 3,73 / 6,21 ms | 11,86 cents | −3,43 dB |
| Blue | 1,5 Hz / 0,8 | 3,89 / 5,79 ms | 14,72 cents | −3,51 dB |

```sh
cmake --build build-release --target ibifx_chorus_audit
./build-release/ibifx_chorus_audit audio/previews/chorus/medicoes-nova <di-mono.wav>
```

### Ensemble Chorus com o atraso do CE-1

Medido em 28 e 29/12/2026, com cliques a cada 25 ms: o atraso de 4 a 6 ms do modelo de CE-2 cancela a região das cordas graves. Entre 90 e 120 Hz, a média no ciclo do LFO fica 8,8 dB abaixo do agudo no Ensemble, 10,1 no Blue e 12,0 no Stereo Chorus. O CE-1 usa um BBD MN3002, de 512 estágios, e o cancelamento cai entre 160 e 320 Hz.

A voz 1 do módulo `Chorus` (parâmetro interno `voice`) segue o CE-1 da referência. O atraso varia em linha reta em torno de 1,90 ms, 0,90 ms para cada lado, e não desce de 1,27 ms. A cópia passa por um passa-baixa de primeira ordem. A saída sobe 3,5 dB no meio do Mix e nada nas pontas. O Ensemble de fábrica usa Rate 1,3 Hz, Depth 1 e Mix 0,5. A referência não satura.

| Medida | CE-1 da referência | Antes | Agora |
| --- | ---: | ---: | ---: |
| Atraso | 1,27 a 2,80 ms | 3,75 a 6,17 ms | 1,27 a 2,78 ms |
| Média entre 90 e 120 Hz, relativa ao agudo | +1,4 dB | −8,8 dB | +1,3 dB |
| Diferença de timbre na DI, mesma velocidade | — | 4,3 dB | 0,6 dB |
| Volume na DI ao ligar | ajustável no pedal | −2,2 dB | −0,3 dB |

A referência ainda tem o modo Vibrato, que o painel do Ensemble não tem. Presets salvos ficam na voz 0. Falta a audição com guitarra.

### Stereo Chorus com o atraso de rack

O chorus de rack da referência tem uma cópia por lado, sem filtro. O atraso é 12 ms, com até 4 ms para cada lado em linha reta, e os dois lados andam em sentidos opostos. Seco e molhado entram pela raiz da proporção, então o volume não cai.

O `StereoChorus` ganhou o parâmetro interno `voice`. Com 1, usa a voz 2 do módulo `Chorus`, com esses atrasos, e a mesma mistura. Os botões de fábrica não mudaram: Rate 0,6 Hz, Depth 0,5, Mix 0,5 e Width 1.

| Medida, com Rate em 1 Hz | Referência | Antes | Agora |
| --- | ---: | ---: | ---: |
| Média entre 90 e 120 Hz, relativa ao agudo | +0,5 dB | −12,0 dB | +0,4 dB |
| Volume na DI ao ligar | +0,3 dB | −2,3 dB | +0,3 dB |
| Diferença de timbre na DI | — | 4,4 dB | 0,5 dB |
| Correlação entre L e R na DI | 0,53 | 0,71 | 0,53 |
| Soma em mono | −1,2 dB | −0,7 dB | −1,2 dB |

A linha "Antes" do grave foi medida no ajuste de fábrica, com 0,6 Hz. A referência também tem LFO em seno e um modo mono, que ficaram de fora. O preset Numb Sky Lead continua na voz 0. Falta a audição com guitarra.

### Blue Chorus com os filtros do CE-2

A referência não tem um CE-2, então a base é o circuito. O atraso continua o da voz 0: 4,65 ms parado, e 4,00 a 5,12 ms medidos com o Depth no meio. A faixa de 3,7 a 6,2 ms com o Depth no máximo é extrapolação da fonte, não medida.

A voz 3 do módulo `Chorus` acrescenta o caminho da cópia: um passa-baixa Sallen-Key de terceira ordem antes do BBD e outro igual depois (três resistores de 10 kΩ, com 3,3 nF, 8,2 nF e 470 pF), e passa-altas em 48,2 e 14,6 Hz. A cópia fica 0,5 dB mais baixa em 4 kHz, 5,3 dB em 6,6 kHz e mais de 18 dB em 10 kHz. A resposta com o atraso parado bate com a conta do esquema a menos de 0,4 dB, fora dos vales mais fundos e até 6,6 kHz.

| Medida, ajuste de fábrica | Antes | Agora |
| --- | ---: | ---: |
| Ganho médio entre 70 e 90 Hz | −7,4 dB | −0,4 dB |
| Ganho médio entre 90 e 120 Hz | −13,1 dB | −5,4 dB |
| Ganho médio entre 0,5 e 3 kHz | −3,0 dB | +0,5 dB |
| Volume na DI ao ligar | −2,6 dB | +0,8 dB |

O vale perto de 120 Hz é do pedal real, porque vem do atraso. No circuito, o seco passa inteiro e a cópia se soma a ele, uns 2,5 dB acima do que usamos; aqui a saída segue a regra do Ensemble, para o volume não saltar. Ficaram de fora a saturação do BBD (0,5% de distorção com 0,78 V RMS, sem outra medida publicada), o ruído e a ênfase de agudos, que se cancela na saída. O preset Teen Spirit Grunge continua na voz 0. [Análise do CE-2](https://electrosmash.mas-effects.com/boss-ce-2-analysis.html) · [Medidas e peças](https://github.com/dataforte-audio/coral-ensemble)

## Rodada 4 — Rotovibe

O `stomp.rotovibe` segue o Uni-Vibe com prancha de velocidade. A referência é o modelo de Darabundit, Wedelich e Bischoff, medido num Shin-ei original. Os quatro estágios têm capacitores de 15 nF, 220 nF, 470 pF e 4,7 nF, cada um com seu LDR em série com um resistor, todos iluminados pela mesma lâmpada. Cada estágio soma o lado invertido, com ganho β perto de 1,1, e o não invertido, com ganho α perto de 1, pelo capacitor de bloqueio. Com α diferente de β e o bloqueio finito, a resposta vira uma prateleira de agudos. Os autores ligam essa prateleira à pulsação do modo chorus. A prancha vai de 0 a 7,6 Hz, e Intensity escala a tensão do LFO na lâmpada. [Digital Grey Box Model of the Uni-Vibe, DAFx 2019](https://ccrma.stanford.edu/~champ/files/DAFx2019_paper_31.pdf) · [A tecnologia do Univibe](http://www.geofex.com/article_folders/univibe/univtech.htm)

A receita anterior usava quatro all-pass ideais com cortes a 0,55, 0,9, 1,45 e 2,3 vezes um centro de 700 Hz, varrido em oitavas por um seno, com a prancha de 0,3 a 7 Hz. O módulo `Rotovibe` agora usa por estágio o capacitor, α, β e a faixa de resistência dos LDRs da tabela 1 do artigo, com 4,7 kΩ em série e capacitor de bloqueio de 1 µF. O bloqueio foi estimado a partir da resposta do primeiro estágio publicada no artigo. Cada estágio é discretizado pela transformada bilinear com pré-distorção no seu corte. A luz da lâmpada segue o LFO senoidal multiplicado por Intensity, com 10 ms para acender e 50 ms para apagar. A resistência do LDR cai em escala logarítmica do máximo ao mínimo medidos. Os coeficientes são atualizados a cada 16 amostras com interpolação linear. A prancha vai agora de 0,3 a 7,6 Hz. As tabelas de resistência medidas, a interação entre Speed e Intensity e a clipagem dos estágios ficaram fora do modelo, e as constantes da lâmpada são aproximações. Os parâmetros mantêm nomes e faixas.

Os vales do modo Chorus foram medidos como no Orange Swirl. A velocidade e a desafinação vêm do modo Vibrato, com um seno de 1 kHz e a fase demodulada em janelas de um período.

| Medição | Receita anterior | Revisada |
| --- | ---: | ---: |
| Velocidade com a prancha em 0 / 0,35 / 1 | 0,30 / 0,90 / 7,00 Hz | 0,30 / 0,93 / 7,60 Hz |
| Desafinação no Vibrato, prancha em 0 / 0,35 / 1 | 1,59 / 4,79 / 37,40 cents | 1,38 / 4,25 / 27,81 cents |
| Desafinação com Intensity 0,3 / 0,7 / 1 | 2,05 / 4,79 / 6,85 cents | 0,95 / 4,25 / 6,51 cents |
| Vale grave no Chorus, prancha em 0,35 | 117 a 727 Hz | 47 a 867 Hz |
| RMS da DI no Chorus / Vibrato | −3,40 / 0,00 dB | −1,71 / +1,81 dB |

Na velocidade máxima a lâmpada não apaga por inteiro entre os ciclos, e a desafinação cai de 37 para 28 cents. Com Intensity 0,3, nenhum vale passou de −6 dB, e a modulação ficou suave. Os estágios espalhados fazem os vales entrarem e saírem do espectro, como descreve o artigo, e o vale mais fundo muitas vezes fica perto do limite inferior de 47 Hz da análise. A prateleira dos quatro estágios levanta os agudos e o nível da DI. O pedal original compensa isso com o controle Volume, que o IbiFX não tem. O arquivo `chorus-depois-vibrato.wav`, em `audio/previews/rotovibe/medicoes/`, toca os dois modos com a mesma DI. [Ferramenta de auditoria](../tools/rotovibe_audit.cpp)

```sh
cmake --build build-release --target ibifx_rotovibe_audit
./build-release/ibifx_rotovibe_audit audio/previews/rotovibe/medicoes-nova <di-mono.wav>
```

### Rotovibe pela referência medida

A voz 0, descrita acima, soava apagada ao lado da referência: faltava o realce entre 1 e 2 kHz, e o volume caía 1,2 dB ao ligar. Presets salvos continuam nela. O pedal novo usa a voz 1, ajustada pela saída da referência, medida com trens de cliques.

- **Estágios:** quatro all-pass puros, com cortes em 8,3, 8,3, 148,8 e 4.502,6 Hz com a lâmpada no brilho médio.
- **Lâmpada:** multiplica os quatro cortes por `exp(2,666·(tanh(1,026·u + 0,268) − tanh(0,268)))`, com `u` igual a Intensity vezes o seno do LFO. A curva é a mesma em 1 e em 4,5 Hz, então não há atraso.
- **Cor:** um filtro fixo por modo. No Chorus, +8,3 dB em 1,3 kHz; no Vibrato, +3,2 dB em 1,7 kHz. Os dois têm mais 2,5 dB dos médios graves para cima.
- **Prancha:** linear, de 0,3 a 8 Hz. O ajuste de fábrica fica em 1,8 Hz.

| Mesma DI, 4,5 Hz | Antes | Agora | Referência |
| --- | ---: | ---: | ---: |
| Volume, Chorus com Intensity em 0,5 | −3,0 dB | +5,7 dB | +5,7 dB |
| Volume, Chorus com Intensity em 1 | −3,0 dB | +8,2 dB | +8,2 dB |
| Volume, Vibrato com Intensity em 0,5 | +2,4 dB | +6,2 dB | +6,2 dB |
| Diferença de timbre, Chorus com Intensity em 1 | 2,1 dB | 0,3 dB | — |
| Diferença de timbre, Vibrato com Intensity em 0,5 | 1,1 dB | 0,2 dB | — |

No ajuste de fábrica, o volume ao ligar passou de −1,2 para +6,8 dB. A subida existe também na referência, e o pedal não tem Volume para compensar: o ampli que vem depois recebe mais sinal. Os vales mais fundos não batem em profundidade, porque duram poucos milissegundos. A referência é linear nesta medida, então a voz 1 também não satura.

## Rodada 5 — Analog Echo

O `stomp.analog-echo` usava o `Delay` digital, o mesmo dos delays de rack: atraso em amostras inteiras, nenhum filtro na realimentação e tempo trocado de uma vez. A referência inferida é o Boss DM-2. A especificação dá de 20 a 300 ms, e o pedal usa um BBD MN3005 de 4.096 estágios com compander NE570. Pelas notas de serviço citadas num modelo de software, o clock vai de 102 kHz em 20 ms a 6,8 kHz em 300 ms. Como o chip amostra devagar nos atrasos longos, filtros fixos cortam forte perto de 3 kHz antes e depois dele. [Especificações do DM-2](https://www.effectsdatabase.com/model/boss/compact/dm2) · [Esquema](https://www.hobby-hour.com/electronics/s/dm2-delay.php) · [Notas de clock e filtro](https://github.com/ARYEZ/Paragon-PR7-G/releases/tag/v0.88.0)

O mesmo ID agora usa o módulo `AnalogEcho`, com os parâmetros Time, Feedback e Mix do Delay. Dois passa-baixas de Butterworth de segunda ordem em 3 kHz ficam antes e depois da linha. Cada eco ouvido sai do filtro de reconstrução, e cada volta pela realimentação passa pelos dois filtros. A realimentação satura suavemente perto de 1,2 unidade, no lugar do compander e da clipagem do BBD. Ao girar Time, o atraso desliza até o novo valor com constante de 150 ms e leitura fracionária de Hermite, e a cauda muda de afinação como num BBD. Time vai de 20 a 600 ms, cobrindo o DM-2 e o padrão de 320 ms do catálogo. O valor de 3 kHz vem de fonte secundária, e o ruído e o aliasing do BBD não foram modelados. Os delays de rack continuam com o `Delay` digital.

Presets identificados como Analog Echo trocam `Delay` por `AnalogEcho` ao abrir, com os mesmos valores, o bypass preservado e o tempo limitado a 600 ms. O preset de fábrica Hotel California Lead migra do mesmo jeito.

Com Time 0,32 s, Feedback 0,38 e Mix 1, a resposta ao impulso foi analisada em janelas de 4.096 amostras centradas em cada eco. A banda é a frequência em que o espectro cai 3 dB abaixo da média entre 100 e 300 Hz.

| Repetição | Anterior: nível | Anterior: banda de −3 dB | Revisada: nível | Revisada: banda de −3 dB |
| ---: | ---: | ---: | ---: | ---: |
| 1ª | 0 dB | plana até 24 kHz | 0 dB | 2.426 Hz |
| 2ª | −8,40 dB | plana | −9,35 dB | 2.004 Hz |
| 3ª | −16,81 dB | plana | −18,25 dB | 1.793 Hz |
| 4ª | −25,21 dB | plana | −26,99 dB | 1.664 Hz |

Os ecos chegaram a 320,15, 640,33, 960,48 e 1.280,65 ms. O atraso dos filtros soma cerca de 0,15 ms por volta. Na receita anterior cada repetição perdia só o Feedback, 8,4 dB, e mantinha o espectro inteiro.

Para medir a troca de Time, um tom de 220 Hz soou por 0,5 s e, em 0,8 s, Time passou de 0,32 para 0,2537 s. Esse valor deixa as duas leituras defasadas de meio ciclo. Na receita anterior, a saída saltou 0,0247 entre as amostras vizinhas da troca, oito vezes a variação de 0,0030 entre as duas amostras anteriores. Na revisada, a variação na troca foi de 0,0029. Os WAVs `*-time-na-cauda.wav`, em `audio/previews/analog-echo/medicoes/`, guardam as duas versões. Os testes conferem a queda e o escurecimento de cada repetição, a ausência de degrau ao girar Time e a migração. [Ferramenta de auditoria](../tools/echo_audit.cpp)

```sh
cmake --build build-release --target ibifx_echo_audit
./build-release/ibifx_echo_audit audio/previews/analog-echo/medicoes-nova
```

### Analog Echo pela referência medida

A referência tem dois ecos analógicos, e os dois usam os mesmos filtros. A voz 0, descrita acima, corta tudo de uma vez em 3 kHz. A referência fecha aos poucos: dois polos no eco (1,84 e 4,83 kHz) e mais um em 4,04 kHz na volta, com um passa-alta de 28 Hz. O pedal novo usa a voz 1, com esses filtros. A mistura já era igual. Presets salvos continuam na voz 0, e o Brown Phase Rock ficou preso a ela no gerador.

| Medida, 320 ms | Antes | Agora | Referência |
| --- | ---: | ---: | ---: |
| 1ª repetição em 1 / 2,5 / 5 / 7 kHz | −0,1 / −3,4 / −19,5 / −31,8 dB | −1,3 / −5,5 / −12,6 / −17,6 dB | −1,3 / −5,5 / −12,6 / −17,6 dB |
| Queda por volta em 500 Hz, Feedback 0,2 / 0,38 / 0,8 | −14,0 / −8,4 / −1,9 dB | −12,8 / −7,2 / −0,7 dB | −12,8 / −7,2 / −0,7 dB |

Com Feedback acima de 0,85 o eco cresce sozinho, como na referência e nos pedais de BBD. A saturação do laço o limita. O Time continua indo a 600 ms; na referência ele para em 500 ms.

### Oitava Abaixo e Transpositor: emenda curta

O `PitchShifter` misturava duas leituras o tempo todo e só alinhava períodos de até 8 ms. Em oitavas o som tremia, mesmo numa corda só. Na voz 1, uma leitura toca sozinha por até 30 ms, o que cobre o ciclo inteiro do power chord mais grave, e a emenda dura de 8 a 120 ms, conforme o intervalo. O ponto da emenda é achado em fração de amostra.

Resíduo fora das notas transpostas, com oito parciais por corda; quanto mais negativo, mais limpo:

| Uma oitava abaixo | Antes | Agora | Referência |
| --- | ---: | ---: | ---: |
| Mi grave sozinho | +3 dB | −33 dB | −32 dB |
| Power chord de Mi | +4 dB | −32 dB | −17 dB |
| Acorde de Mi menor aberto | +4 dB | −8 dB | −9 dB |
| Lá com sétima | +4 dB | −7 dB | −6 dB |
| Acorde agudo de quatro notas | +6 dB | −5 dB | −19 dB |

Na média de oito intervalos e seis acordes, o resíduo caiu de −1,3 para −21,3 dB; a referência fica em −12,8 dB. Acordes cheios ainda tremem em oitavas, e nos agudos a referência é mais limpa. Ela gasta cerca de 50 ms de atraso, contra 19 ms do nosso, que antes declarava 14 ms. O tempo de processamento por bloco não aumentou.

## Rodada 5 — Chapel Reverb e Spring Room

O `stomp.chapel-reverb`, inspirado no modo hall do Holy Grail, e o `stomp.spring-room`, inspirado num reverb de mola de amplificador, usam o mesmo módulo `Reverb`. É um Schroeder com quatro combs amortecidos em paralelo e dois all-pass em série, com tempos do Freeverb. O Chapel usa Decay 0,8, Damping 0,45 e Mix 0,3. O Spring Room usa Decay 0,45, Damping 0,72 e Mix 0,22. Os reverbs de rack usam o mesmo módulo. A rodada mediu os dois pedais sem mudar o DSP.

A resposta ao impulso foi gravada com Mix 1 a 48 kHz. O RT60 vem da reta entre −5 e −25 dB da integração reversa de Schroeder, em passa-faixas com Q 1,4. A densidade conta os picos acima de 1% do maior valor nos primeiros 100 ms. O instante de meia energia por banda mostra se uma faixa chega antes da outra, como no "chirp" de dispersão de uma mola real.

| Medição | Chapel Reverb | Spring Room |
| --- | ---: | ---: |
| RT60 em 250 Hz / 1 kHz / 4 kHz | 0,91 / 0,79 / 0,56 s | 0,22 / 0,23 / 0,17 s |
| Picos distintos nos primeiros 100 ms | 153 | 144 |
| Meia energia em 500 Hz / 4 kHz | 80,5 / 62,3 ms | 53,4 / 51,7 ms |

A cauda do Chapel escurece, com 4 kHz caindo 39% mais rápido que 250 Hz. A duração fica abaixo de um segundo, curta para um hall descrito como de cauda longa. O Spring Room cumpre a proposta de ambiência curta. As duas bandas chegam juntas, porém, e o módulo não reproduz a dispersão nem o "drip" de uma mola. Cerca de 150 reflexões distintas nos primeiros 100 ms é pouco para um reverb denso, efeito dos quatro combs. As respostas ao impulso estão em `audio/previews/reverbs/medicoes/`.

Alongar o hall no módulo compartilhado mudaria também os reverbs de rack, e o caráter de mola pedia DSP dedicado. A revisão abaixo deu um módulo próprio a cada pedal. [Ferramenta de auditoria](../tools/reverb_audit.cpp)

```sh
cmake --build build-release --target ibifx_reverb_audit
./build-release/ibifx_reverb_audit audio/previews/reverbs/medicoes-nova \
  audio/previews/orange-squeeze-dynacomp/medicoes/frase-di.wav
```

### DSP próprio para o Chapel e o Spring Room

Os dois pedais deixaram o `Reverb`, que continua só nos racks. Os parâmetros mantêm nomes, faixas e padrões, e Decay passou a valer RT60 = 0,4 × 10^Decay segundos, de 0,4 a 4 s.

O Chapel usa o `HallReverb`. É uma rede de atrasos com realimentação de oito linhas, de 32 a 74 ms, com matriz de Householder. Antes da rede entram um pré-atraso de 12 ms e quatro all-pass difusores com os tempos de Dattorro. Cada linha tem um filtro de um polo calculado para dar o RT60 do Decay em DC e, pelo Damping, um RT60 menor em 4 kHz, até 15% do primeiro. Duas linhas variam o tempo em 0,25 ms a 0,37 Hz para desfazer o timbre metálico. [Dattorro, "Effect Design, Part 1"](https://ccrma.stanford.edu/~dattorro/EffectDesignPart1.pdf) · [Jot, redes com filtros de absorção](https://ccrma.stanford.edu/~jos/pasp/FDN_Reverberation.html)

O Spring Room usa o `SpringReverb`, pelo modelo paramétrico de Välimäki, Parker e Abel. Cada uma das duas molas, com trânsito de 36,7 e 43,1 ms, é uma realimentação com uma cascata de 100 all-pass de primeira ordem esticados, com z^-1 trocado por z^-K. Com K = fs/(2 × 4,4 kHz) e coeficiente 0,4, o atraso de grupo cresce de DC até a transição, então cada passagem pela mola chega como um chirp ascendente: graves antes, agudos depois. Um passa-baixa de segunda ordem logo abaixo da transição tira a parte refletida acima dela. O Damping é um passa-baixa de um polo na realimentação, de 8 kHz a 1,2 kHz, e um passa-alta de 120 Hz na entrada imita o transdutor. A transição de 4,4 kHz e o coeficiente são valores típicos, não medidos num tanque. [Parametric Spring Reverberation Effect](https://aes.org/publications/elibrary/elibrary-page/?id=15511) · [Calibração automática do modelo, DAFx-11](https://www.dafx.de/paper-archive/2011/Papers/39_e.pdf) · [Estruturas eficientes de dispersão](https://www.semanticscholar.org/paper/Efficient-Dispersion-Generation-Structures-for-Parker/76eee55195020e2833dd29b5965c0d4b3a82f355)

O ganho do molhado de cada módulo iguala o RMS do molhado puro na frase DI ao do `Reverb` anterior nos padrões, para o Mix manter o mesmo peso. Presets com os dois pedais, por item da cadeia ou rig antigo, trocam de módulo ao abrir, com os mesmos valores e o bypass preservado. Os presets com reverbs de rack não mudam.

| Medição, padrões do catálogo | Chapel anterior | Chapel revisado | Spring anterior | Spring revisado |
| --- | ---: | ---: | ---: | ---: |
| RT60 em 250 Hz / 1 kHz / 4 kHz | 0,91 / 0,79 / 0,56 s | 2,52 / 2,41 / 1,72 s | 0,22 / 0,23 / 0,17 s | 0,95 / 0,75 / 0,41 s |
| Picos distintos nos primeiros 100 ms | 153 | 500 | 144 | 322 |
| Meia energia em 500 Hz / 4 kHz | 80,5 / 62,3 ms | 176,0 / 138,8 ms | 53,4 / 51,7 ms | 49,5 / 56,1 ms |
| RMS do molhado na frase DI | −21,51 dBFS | −21,51 dBFS | −27,29 dBFS | −27,29 dBFS |

O hall passou a durar cerca de 2,5 s, com os 4 kHz caindo 32% mais rápido que os 250 Hz, e a densidade inicial triplicou. Na mola, os 4 kHz agora chegam 6,7 ms depois dos 500 Hz, onde antes chegavam 1,7 ms antes. A cauda fica perto de 1 s, a de um tanque curto. Os testes conferem o RT60 do hall pelo Decay, a cauda mais escura, o atraso dos agudos na mola e a saída finita com Decay máximo, em 44,1, 48 e 96 kHz.

Na frase de 17,8 s, o render pelo CLI levou 0,16 s com o hall e 0,43 s com a mola, contra 0,085 s com o `Reverb`. As 200 seções all-pass da mola custam cerca de 2% de um núcleo. Em `audio/previews/reverbs/revisao/` ficam as respostas ao impulso e a frase de cada versão. Lá estão também `etereo-anterior.wav` e `etereo-revisado.wav`, o preset do usuário com Spring Room antes e depois da migração.

## Piloto Green Screamer

1. **Fixar o TS808 como referência inicial.** O circuito de referência usa clipagem suave aproximadamente simétrica, ganho dependente da frequência no estágio de realimentação e um circuito de Tone após a clipagem. No início da rodada, o Green Screamer usava passa-alta de 400 Hz, `AsymmetricClipper` com `bias` de 0,15 e passa-baixa de 3 kHz antes do volume, nos valores padrão. [Receita no catálogo](../src/GearLibrary.cpp) · [Controles do TS808](https://www.ibanez.com/eu/products/detail/ts808_99.html) · [Análise e modelagem do circuito](https://dafx.de/paper-archive/2007/Papers/p189.pdf)
2. **Capturar a linha de base.** Usar senos de 82, 220 e 1.000 Hz em três níveis de entrada documentados. Com Drive e Tone no mínimo, no meio e no máximo, registrar ganho da fundamental, segundo e terceiro harmônicos e nível de saída. Fazer também uma varredura em nível baixo para ver o perfil de médios antes da saturação. Guardar o preset e os WAVs da DI com Drive baixo e Level alto, além de uma regulagem de overdrive.
3. **Comparar candidatos.** Isolar primeiro a mudança de simetria. Em seguida, avaliar ganho que favoreça os médios e preserve parte do sinal de entrada mesmo quando o estágio satura. Avaliar o Tone em uma comparação própria. Tratar o Low Cut ajustável como opção do IbiFX na decisão sobre o painel.
4. **Decidir pela medição e pela escuta.** A variante deve reduzir a contribuição do segundo harmônico atribuída à assimetria, mostrar menos ganho nos graves que nos médios em nível baixo e responder de forma progressiva ao Drive e ao Tone. Conferir que funciona como boost, com ataque audível e graves controlados antes do amp. Comparar a curva e os harmônicos com a referência disponível. Havendo só esquema ou simulação, registrar a validação nesse nível. Descrever equivalência com hardware somente a partir de comparação com uma unidade medida.
5. **Validar a compatibilidade.** Se a nova topologia for adotada no catálogo, substituir a receita sob o mesmo ID e verificar o painel e o áudio ao abrir presets anteriores. O preset grava a lista de módulos e seu agrupamento, enquanto o painel consulta o modelo pelo ID. Uma troca de módulos exige migração explícita dos presets salvos. Conferir também as rotas de inserção novas no desktop e via CLI. As variantes do Green Screamer registradas abaixo antecedem essa decisão e foram consolidadas no ID principal ao fechar a rodada 1, como descrito em [Consolidação no ID principal](#consolidação-no-id-principal). [Presets](../src/Preset.h) · [Painel desktop](../src/gui/DesktopUI.cpp)

### Primeira comparação de clipagem

O **Green Screamer Simétrico** está disponível com o ID `stomp.green-screamer-symmetric`. Usa a mesma cadeia e os mesmos controles da referência interna (`stomp.green-screamer`, medida na base `cf632ad`). O ajuste experimental é `bias = 0` no clipper, com o mesmo filtro de DC e a mesma sobreamostragem. O TS808 continua como referência para a resposta de ganho e Tone nas próximas comparações.

Com o pedal isolado, seno de 1 kHz e pico de entrada de 0,25, o segundo harmônico caiu de **−15,9 dBc** para **abaixo de −80 dBc**. O ganho da fundamental subiu de **+5,0 para +10,6 dB** com Drive 4, Tone em 3 kHz e Level 1,2. A mudança de nível vem junto com a troca de bias e deve ser levada em conta na escuta e ao empurrar o amp.

As medições completas ficam em `audio/previews/green-screamer-simetria/medicoes.csv`, junto dos dois presets e da rotina de medição. A configuração foi de 48 kHz, blocos de 128 amostras e senos de 1 s, com análise nos últimos 0,5 s. A matriz cobre 82, 220 e 1.000 Hz, picos de 0,01, 0,08 e 0,25, e quatro posições de Drive e Tone, incluindo os padrões, os extremos e o centro. O perfil em sinal fraco foi medido de 40 Hz a 8 kHz.

Os WAVs `*-AB.wav` tocam o original e depois o simétrico com RMS igualado após o amp e o gabinete. A fonte é uma frase sintética com o American Clean e o Tweed '59, ambos com o mesmo gabinete Factory Brit 4x12. Os WAVs `*-nivel-original.wav` guardam a saída de cada rig antes desse ajuste de escuta.

O teste do catálogo mede H2 após salvar e reabrir os presets, em 44,1, 48 e 96 kHz com blocos de 64 e 128 amostras para a variante. A primeira comparação deixa aberta a escuta com DI real e a revisão do ganho dependente da frequência e do Tone.

### Auditoria de Drive e Tone

A ferramenta [`ibifx_screamer_audit`](../tools/screamer_audit.cpp) processa 252 combinações com os dois pedais isolados. São sete frequências entre 82 Hz e 6 kHz, três picos de entrada (0,01, 0,08 e 0,25) e duas séries de ajustes. Uma varia o Tone com Drive 4. A outra varia o Drive com Tone em 4.250 Hz. A medição usa 48 kHz, blocos de 128 amostras e a metade final de cada seno de 1 s. Low Cut fica em 400 Hz e Level em 1,2.

| Medição | Ajuste | Original | Simétrico |
| --- | --- | ---: | ---: |
| Brilho, 4 kHz relativo a 1 kHz, entrada fraca | Tone mínimo / meio / máximo | −10,5 / −2,8 / −1,1 dB | −10,5 / −2,8 / −1,1 dB |
| Ganho em 1 kHz, entrada fraca | Drive mínimo / padrão / máximo | −6,3 / +5,7 / −3,5 dB | −5,6 / +12,4 / +22,0 dB |
| Grave, 82 Hz relativo a 1 kHz, entrada forte | Drive mínimo / padrão / máximo | −12,8 / −12,4 / −20,9 dB | −12,8 / −11,4 / −6,4 dB |

O Tone concentra a mudança de brilho na primeira metade do curso. A variante simétrica resolve a queda de ganho em sinais fracos com Drive alto vista no original. Com sinal forte, ela também deixa o grave mais próximo dos médios à medida que os médios saturam. A próxima comparação deve avaliar o estágio de ganho com realimentação dependente da frequência, com atenção ao corpo do grave em Drive baixo e à sua resposta sob saturação. O Tone merece uma comparação separada com a resposta do circuito de segunda ordem descrito na referência. [Modelo de circuito e curvas de referência](https://dafx.de/paper-archive/2007/Papers/p189.pdf)

Para repetir a partir da raiz do projeto, usar uma pasta de destino nova:

```sh
cmake --build build-macos26 --target ibifx_screamer_audit
./build-macos26/ibifx_screamer_audit audio/previews/green-screamer-drive-tone-novo
```

Um WAV mono de guitarra direta pode entrar como segundo argumento. Sem esse arquivo, a ferramenta gera a mesma frase sintética a cada execução. Os comparativos usam American Clean e Factory Brit 4x12, com três trechos em ordem de controle crescente e nível RMS igualado após o gabinete. Os arquivos incluem os presets, os WAVs com nível relativo preservado, `tons.csv` e `niveis-audio.csv`. Os resultados desta rodada estão em `audio/previews/green-screamer-drive-tone/`.

### Estágio de ganho do Green Screamer 808

O `stomp.green-screamer-808` soma o sinal direto ao ramo de realimentação com passa-alta em cerca de 720 Hz e clipagem suave simétrica. O Drive varia o ganho desse ramo a partir dos valores do resistor e do potenciômetro do circuito. A curva dos diodos usa uma aproximação suave e uma calibração inicial de 1 unidade digital por volt. O Tone desta variante continua usando um passa-baixa simples. [Análise do estágio e valores do circuito](https://dafx.de/paper-archive/2007/Papers/p189.pdf)

Na frase em lá blues feita com as amostras DI do FreePats, os padrões do 808 e do Simétrico deram −9,32 e −18,41 dBFS RMS na saída dos pedais, com o mesmo American Clean e o mesmo gabinete. No A/B em `audio/previews/green-screamer-808/comparativo-nivel-igualado.wav`, o 808 usa Level 0,4216 para aproximar o RMS na entrada do amp. O volume de escuta é igualado também depois do gabinete. Essa regulagem serve para esta DI. Ela depende do nível e da dinâmica da entrada.

### Tone ativo do Green Screamer 808

O **Green Screamer 808** (`stomp.green-screamer-808-circuit`) usa o estágio de clipagem acima seguido de `ScreamerTone`. A rede inclui o filtro RC de entrada, o potenciômetro de 20 kΩ e o ramo do cursor com 220 Ω e 220 nF. O movimento do cursor muda tanto a carga sobre o filtro de entrada quanto o ganho de realimentação. A implementação transforma essa resposta analógica de segunda ordem em um filtro digital e suaviza a posição do cursor em 20 ms. Usa um amplificador operacional ideal e posição elétrica linear do cursor. [Esquema e análise da rede](https://dafx.de/paper-archive/2007/Papers/p189.pdf)

O **Green Screamer 808 (Tone simples)** usa o ID anterior `stomp.green-screamer-808`. Os presets dessa versão continuam usando `LowPass` em Hz. O novo Tone vai de 0 a 1 e começa em 0,5.

A 48 kHz, o Tone isolado atenuou 4 kHz em 18,9 dB no mínimo, 14,5 dB no meio e 2,4 dB no máximo. Os testes cobrem 220 Hz, 1 kHz e 4 kHz nas três posições e verificam desvio de até 0,35 dB em relação à curva analógica calculada, em 44,1, 48 e 96 kHz. A comparação foi feita com os valores nominais do circuito.

Em `audio/previews/green-screamer-808-tone/`, `tone-ativo-tres-posicoes.wav` toca mínimo, meio e máximo. `tone-simples-vs-ativo.wav` começa com o passa-baixa de 3 kHz e segue com o Tone ativo no meio. Ambos usam a mesma DI em lá blues e o mesmo Drive, Level, amp e gabinete, com RMS igualado depois do gabinete. `curvas-tone.csv` contém a medição dos dois filtros isolados.

### Inspeção por estágio

O CLI pode processar um WAV e registrar entrada, módulos e saída no mesmo render. A partir da raiz do projeto, usar uma pasta nova:

```sh
./build-macos26/ibifx --inspect-audio audio/previews/green-screamer-di-real/la-blues-di.wav \
  audio/previews/inspecao-808 --stomp green-screamer-808 --amp american-clean --cab factory.brit-4x12
```

O `estagios.csv` registra pico, RMS, média do sinal, amostras acima de 0 dBFS e valores não finitos. O `saida.wav` registra a saída final. Em uma cadeia com caminhos paralelos, a linha do marcador mostra o buffer após a operação de roteamento. Os níveis internos são medidos nos buffers em ponto flutuante. Um pico acima de 1 dentro da cadeia indica onde o sinal excedeu a escala nominal e pode continuar representável até a saída. O comando roda offline a 128 amostras por bloco. No caso testado, o WAV foi idêntico ao render normal do CLI.

### Consolidação no ID principal

A rodada 1 fecha com uma só receita no `stomp.green-screamer`, a do Green Screamer 808 com Tone ativo: passa-alta de DC em 20 Hz, `ScreamerDrive`, `ScreamerTone` e `Gain`. Os controles são Drive, Tone e Level, como no TS808, com padrões 0,25, 0,5 e 1,2. O Low Cut continua como opção do IbiFX, de 20 a 900 Hz no passa-alta de entrada. O padrão de 20 Hz só bloqueia DC, porque o passa-alta de 720 Hz na realimentação já faz o papel que o filtro fixo de 400 Hz aproximava. Subir o Low Cut enxuga o grave antes da clipagem, para empurrar um amp já saturado. As variantes `stomp.green-screamer-symmetric` e `stomp.green-screamer-808` saíram do catálogo. O ID `stomp.green-screamer-808-circuit` continua resolvendo para a mesma receita, fora do navegador, para receitas que ainda o citam.

Presets com qualquer uma das quatro variantes, por item da cadeia ou por rig antigo, abrem como `stomp.green-screamer`:

- **Drive:** o padrão antigo 4 vai ao padrão 0,25 e os extremos 0,5 e 12 vão a 0 e 1.
- **Tone:** o passa-baixa de um polo vira a posição da rede ativa em que o pedal inteiro, em sinal fraco, mantém o mesmo corte de 4 kHz contra 220 Hz. A conta usa as respostas analógicas do passa-alta, do estágio de ganho e da rede de Tone.
- **Level:** multiplicado por 0,19 na variante assimétrica e por 0,391 na simétrica. Esses fatores igualam o RMS da frase DI do FreePats nos padrões. O 808 de Tone simples só troca o Tone, e o 808 de circuito só troca o ID.

A tabela compara cada variante com a versão migrada, nos padrões da época. O RMS é medido na saída do pedal. O corte e o perfil de médios usam senos com pico de 0,002, e o H2 usa 1 kHz com pico de 0,25.

| Variante | RMS na frase: antes / migrado | 4 kHz contra 220 Hz: antes / migrado | 1 kHz contra 82 Hz: antes / migrado | H2: antes / migrado |
| --- | ---: | ---: | ---: | ---: |
| Assimétrica | −20,90 / −20,89 dBFS | +0,8 / +1,7 dB | +12,6 / +17,5 dB | −15,9 / abaixo de −150 dBc |
| Simétrica | −14,63 / −14,63 dBFS | +0,8 / +1,7 dB | +12,6 / +17,5 dB | abaixo de −150 dBc nas duas |
| 808, Tone simples | −6,56 / −6,35 dBFS | +5,2 / +5,9 dB | +16,5 / +18,5 dB | abaixo de −150 dBc nas duas |
| 808, Tone ativo | idêntico | idêntico | idêntico | idêntico |

O nível e o brilho ficam próximos, e a migração preserva a regulagem. O que muda é o caráter do 808: cerca de 5 dB a mais de médios sobre os graves, e o segundo harmônico da clipagem assimétrica desaparece. Com American Clean e Factory Brit 4x12, o RMS após o gabinete subiu 2,0 dB na assimétrica e 2,4 dB na simétrica, efeito dos médios a mais entrando no amp.

Os testes cobrem a migração dos quatro IDs, o rig antigo, o bypass, a simetria da clipagem em 44,1, 48 e 96 kHz e a resposta analógica do Tone. Pelo CLI, o preset 07 com o ID antigo e o mesmo preset com o ID consolidado geraram WAVs idênticos. Os WAVs `*-anterior-depois-migrado.wav` em `audio/previews/green-screamer/medicoes/` tocam cada variante antes e depois da migração, com o nível preservado. A comparação com uma unidade física de TS808 continua em aberto. [Ferramenta de auditoria](../tools/screamer_merge_audit.cpp)

```sh
cmake --build build-release --target ibifx_screamer_merge_audit
./build-release/ibifx_screamer_merge_audit audio/previews/green-screamer/medicoes-nova \
  audio/previews/orange-squeeze-dynacomp/medicoes/frase-di.wav
```

## Correção de cortes e picos nos fuzzes

A inspeção da DI em lá blues reproduziu dois problemas distintos com os pedais isolados. No Round Fuzz e no Bakersfield, a combinação de Drive e Bias estacionava a curva de clipagem perto do teto e fazia notas fracas desaparecerem. No Bakersfield e no Green Siberian, o Volume podia amplificar demais a saída depois da clipagem e do EQ.

| Pedal | Condição | Antes | Depois |
| --- | --- | --- | --- |
| Round Fuzz | DI fraca, Fuzz no mínimo e Bias no máximo | Silêncio | −44,4 dBFS RMS |
| Bakersfield Fuzz | DI fraca, Depth no máximo | −156,4 dBFS RMS | −35,5 dBFS RMS |
| Bakersfield Fuzz | DI normal, Volume no máximo | 6.477 amostras acima de 0 dBFS | 0 |
| Green Siberian | DI normal, Sustain, Tone e Volume no máximo | 251.971 amostras acima de 0 dBFS | 0 |

Após essa calibração, o Round Fuzz usava Drive interno 8 e Bias entre 0 e 0,15, o Green Siberian usava Volume até 0,50 e o Bakersfield usava Bias fixo 0,04 e Volume até 0,65. A calibração manteve os mesmos estágios de DSP de cada pedal. Os 26 casos medidos e os WAVs estão em `audio/previews/fuzz-correcao/`. Os WAVs usam o mesmo ajuste de escuta antes e depois de cada correção para evidenciar a diferença de nível e o corte de notas.

Presets anteriores guardam os parâmetros da época. O botão **Reset** no painel do pedal aplica a calibração nova aos módulos do preset aberto. Para um pedal avulso sem painel agrupado, reinsira o fuzz pelo catálogo. Salve uma nova versão do preset para manter o ajuste aplicado.

## Volume dos fuzzes e voz do Black Rodent

Em 28/12/2026 os oito pedais de drive e fuzz foram comparados com os equivalentes do AmpliTube 5, sozinhos e dentro do amp mais próximo. O Green Screamer, o Yellow Drive e o Clean Boost já estavam a até 1,3 dB da referência. Os fuzzes saíam baixos demais, e o Black Rodent distorcia cedo e soava magro.

As mudanças entram por parâmetros internos, fora do painel. Pedal novo já vem com eles. Preset salvo não os tem e abre com o som de antes.

| Pedal | Parâmetro | O que muda |
| --- | --- | --- |
| Round Fuzz | `voice` = 1 | +10 dB na saída; Level de fábrica de 1 para 0,6 |
| Green Siberian | `voice` = 1 | +12,5 dB na saída |
| Bakersfield Fuzz | `voice` = 1 | +16 dB na saída |
| Black Rodent, drive | `voice` = 1 | Distortion sobe 12,4 dB a cada quarto do curso, até 49,6 dB; ganho igual em toda a faixa; corte de grave de 290 Hz no mínimo a 100 Hz no máximo; Distortion de fábrica de 0,35 para 0,6 |
| Black Rodent, filtro | `taper` = 1 | Filter com curso linear: o meio corta perto de 940 Hz |

A voz nova do Black Rodent segue a medição, não o esquema. A rede do esquema (dois ramos, com realce acima de 1,5 kHz) continua disponível com `voice` = 0.

| Medida, com a mesma DI | Antes | Agora |
| --- | ---: | ---: |
| Black Rodent sozinho, Distortion no meio | 9,0 dB | 0,6 dB |
| Black Rodent no American Clean, Distortion no meio | 5,6 dB | 0,9 dB |
| Black Rodent no American Clean, Distortion no máximo | 2,8 dB | 0,8 dB |
| Green Siberian de fábrica depois do amp, contra a guitarra sem pedal | −1,2 dB | +8,8 dB |
| Round Fuzz de fábrica, idem | +9,9 dB | +13,2 dB |
| Bakersfield Fuzz de fábrica, idem | +1,5 dB | +12,9 dB |
| Black Rodent de fábrica, idem | +14,6 dB | +8,8 dB |

As três primeiras linhas são a diferença de timbre até a referência. Com Volume no máximo e sinal muito forte, os fuzzes agora passam de 0 dBFS, como os drives já passavam; quem limita é o amp ou o fim da cadeia.

### Segundo ajuste: Round Fuzz e Green Siberian

Os dois passam a sair de fábrica com `voice` = 2. O valor 1 continua como está na tabela acima.

- Round Fuzz: a entrada fica 5 dB mais forte. A nota sustenta mais e o Fuzz satura mais cedo no curso.
- Green Siberian: o Sustain ganha até 19 dB a mais entre 2,5 e 7,5. Só o ganho piorava o som, porque o grave passava limpo pelos 47 nF em série com os diodos. Nessa voz a malha leva 1 µF, como nos Muffs americanos. O Sustain de fábrica vai de 2,9 para 5, e o Tone continua o do Tall Font.

| Pedal sozinho, mesma DI e mesmos botões | Antes | Agora |
| --- | ---: | ---: |
| Green Siberian, diferença até a referência, Sustain em 5 e 10 | 2,9 e 3,8 dB | 1,0 e 1,3 dB |
| Green Siberian, dinâmica com Sustain em 5 (referência: 4,6 dB) | 7,6 dB | 4,7 dB |
| Round Fuzz, dinâmica com Fuzz em 5 (referência: 15,7 dB) | 20,8 dB | 16,4 dB |

### Terceiro ajuste: Bakersfield Fuzz e Orange Turbo

- Bakersfield Fuzz, `voice` = 2: por decisão do projeto, passa a seguir a referência. Ela é um transistor quase em corte, sem memória: a nota fraca quase não ganha (9,7 dB), a média dispara (18 dB) e a forte satura. A voz usa dois passa-altas, uma curva exponencial com joelho macio, um passa-alta e um passa-baixa de saída, ajustados aos harmônicos de 56 tons por posição do Depth. Depth e Volume de fábrica ficam em 0,5. As vozes 0 e 1 mantêm o circuito de silício do esquema.
- Orange Turbo, `taper` = 1: o Dist cresce devagar até o meio e guarda a força para o fim, nos dois modos. O fim do curso novo equivale a 7 no antigo. O Dist de fábrica vai para 0,8. O timbre continua o do DS-2; a referência é um DS-1.

| Dentro do amp limpo, mesmos botões | Antes | Agora |
| --- | ---: | ---: |
| Bakersfield, diferença até a referência, Depth em 0, 5 e 10 | 4,3, 5,5 e 4,9 dB | 0,8, 0,7 e 0,7 dB |
| Orange Turbo, idem, Dist em 2,5, 5, 7,5 e 10 | 2,5, 3,1, 4,0 e 4,6 dB | 2,4, 2,4, 2,5 e 3,1 dB |

### Noise Gate

O gate foi testado com a DI somada a zumbido de 60 Hz e chiado. Três defeitos explicam por que ele parecia não funcionar:

1. Só fechava com o pico do ruído uns 8 dB abaixo do Threshold. No ajuste de fábrica, um ruído de −50 dBFS RMS não era cortado.
2. O Threshold era linear em amplitude: quase todos os ruídos de guitarra cabiam no primeiro décimo do botão.
3. O fechamento era lento. Com Release em 0,5 não havia tempo de fechar entre as frases.

A voz 1 (`voice` = 1) segura o pico por 25 ms, abre no Threshold, fecha 4 dB abaixo e cai em linha reta em dB até o silêncio total. O detector ouve de 72 Hz a 3 kHz. Os dois botões viram posições: Threshold de −70 a −15 dBFS de pico e Release de 10 a 1000 ms para cair 60 dB, por igual no curso. De fábrica, Threshold no 6 e Release no 4 (63 ms). O painel mostra de 0 a 10.

| Ruído de −50 dBFS na entrada, ajuste de fábrica | Antes | Agora |
| --- | ---: | ---: |
| Corte do ruído na pausa, só o gate | 0 dB | silêncio total |
| Ruído na pausa depois do Modern Hi-Gain (sem gate: −34 dBFS) | −34 dBFS | silêncio total |
| Perda na nota forte | 0 dB | 0 dB |

Falta a audição com guitarra.

### Saturator, Bit Crusher e Ring Modulator

- Saturator: o Drive era quase só volume. A curva preservava o fundo de escala, e uma guitarra direta fica bem abaixo dele. A voz 1 mantém o volume no nível da guitarra e roda a curva sobreamostrada, com o seco do Mix atrasado junto. Drive de fábrica: de 6 para 12. A latência passa a ser a dos outros drives, 31 amostras.
- Bit Crusher: com 1 a 3 bits a guitarra quase não chegava ao primeiro degrau, e o som sumia. A voz 1 mede os bits a partir do nível da guitarra, com degraus 4 vezes menores. O ajuste de fábrica passa de 8 para 6 bits e soa igual ao de antes. O pedal equivalente da referência não tem botão de bits: é ganho, corte, redução de taxa e filtro.
- Ring Modulator: a referência faz a mesma conta, com o mesmo cruzamento entre limpo e efeito (−4,7 dB nos dois com 60% de efeito). Ficou como estava.

| Guitarra direta, pedal sozinho | Antes | Agora |
| --- | ---: | ---: |
| Saturator, volume com Drive 12, 24 e 36 | +11,4, +19,7 e +23,6 dB | −0,2, +0,5 e +3,6 dB |
| Saturator, aliasing numa nota de 4 kHz com Drive 24 (Green Screamer: −46 dB) | −20 dB | abaixo de −48 dB |
| Bit Crusher, volume com 2 bits | −13,0 dB | +0,6 dB |

A saturação de fita da referência muda o volume em até 3 dB entre o mínimo e o máximo.

### Room, Hall e Stereo Hall

Os três racks ainda usavam o primeiro reverb do projeto, com quatro combs. Três defeitos apareceram na medição com um impulso:

1. A cauda era metálica. O espectro dela varia de 12 a 15 dB em torno da média; numa sala de verdade, como em ruído puro, varia uns 6 dB.
2. Nada soava nos primeiros 25 ms, e o Room acabava em 0,2 s.
3. Room e Hall saíam iguais dos dois lados.

O motor novo é o [`SpaceReverb`](../src/SpaceReverb.h): reflexões iniciais, difusão e uma rede de 16 linhas, em estéreo. A duração e o volume por faixa e a distribuição da energia no tempo seguem a sala e o salão da referência; os tempos das linhas e das reflexões são próprios. O Room usa `voice` = 1, o Hall `voice` = 2 e o Stereo Hall `voice` = 1. O Mix passa a ser de potência igual.

| Impulso, só a cauda | Referência | Antes | Agora |
| --- | ---: | ---: | ---: |
| Hall, aspereza do espectro | 5,9 dB | 14,7 dB | 5,9 dB |
| Room, aspereza do espectro | 6,9 dB | 11,9 dB | 6,6 dB |
| Hall de fábrica, duração em 1 kHz | 4,3 s | 1,1 s | 4,0 s |
| Room de fábrica, duração em 1 kHz | 2,2 s | 0,2 s | 1,6 s |

Com a mesma duração da referência, a energia no tempo fica a até 1,5 dB dela e a duração por faixa a até 11%, entre 250 Hz e 4 kHz, nas três taxas testadas. O custo no motor nativo passa de 0,05% para 0,32% de um núcleo. Como os outros racks estéreo, Room e Hall abrem os dois canais: o que vem depois deles na cadeia roda duas vezes.

### Slapback, Digital Delay e Long Echo

Os três racks eram o mesmo eco com tempos diferentes: cópia exata e Mix linear, que baixava a guitarra ao ligar. Agora cada um tem a sua voz no módulo `Delay`:

- Digital Delay, `voice` = 1: continua uma cópia exata, como na referência.
- Slapback, `voice` = 2: eco de fita. Cada repetição perde grave e agudo, escurece a cada volta e oscila uns 7 cents.
- Long Echo, `voice` = 3: um passa-baixas em 1830 Hz dentro da volta, o valor mais usado nos presets da referência. As repetições vão para trás do solo.

Nas três, o Mix é de potência igual e girar o Time não estala mais: as vozes 1 e 3 cruzam do tempo antigo para o novo, e a fita desliza. O Mix de fábrica foi ajustado para o eco ficar no mesmo volume em relação à guitarra.

| Medida | Referência | Antes | Agora |
| --- | ---: | ---: | ---: |
| Digital Delay, queda da guitarra com Mix em 20% | 0,4 dB | 1,9 dB | 0,4 dB |
| Long Echo, corte em 4 kHz no segundo eco, contra 125 Hz | 25,8 dB | 0 dB | 25,7 dB |
| Slapback, corte em 4 kHz no primeiro eco, contra 1 kHz | 9,2 dB | 0 dB | 9,0 dB |

## Ping-Pong, compressores, racks e EQs

Última parte da lista. Comparação com a referência quando ela tem um equivalente, e com o que o botão promete quando não tem.

**Mudou:**

- Ping-Pong Delay, `voice` = 1: Mix de potência igual e Time que cruza em 30 ms, como os outros ecos. O Mix de fábrica foi de 0,35 para 0,31, para o eco ficar no mesmo volume em relação à guitarra.
- Frequency Shifter, `voice` = 1: Mix de potência igual. O linear do projeto de origem baixava o som em 3 dB no ajuste de fábrica.
- Iron Clamp, `taper` = 1: o Sensitivity move o limiar de −8 a −44 dBFS. Antes ia de −28 a −44, abaixo de qualquer nota tocada, e girar o botão não mudava nada. O som de fábrica é o mesmo, agora em 0,78.
- Studio Compressor: Makeup de fábrica em 1,5 dB. Sem ele, ligar o rack baixava a guitarra em 1,3 dB.

| Medida | Referência | Antes | Agora |
| --- | ---: | ---: | ---: |
| Ping-Pong, queda da guitarra com Mix em 20% | 0,4 dB | 1,9 dB | 0,4 dB |
| Ping-Pong, queda da guitarra com Mix em 50% | 3,0 dB | 6,0 dB | 3,0 dB |
| Frequency Shifter de fábrica, volume ao ligar | — | −2,9 dB | +0,1 dB |

Diferença entre os trechos fortes e fracos de uma frase de guitarra (11,6 dB sem pedal) conforme o Sensitivity do Iron Clamp, no Blend de fábrica:

| Sensitivity | 0 | 0,2 | 0,3 | 0,4 | 0,5 | 1 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Antes | 5,6 dB | 5,6 dB | 5,6 dB | 5,6 dB | 5,6 dB | 5,6 dB |
| Agora | 11,6 dB | 10,5 dB | 8,7 dB | 6,7 dB | 5,7 dB | 5,6 dB |

**Conferido e sem mudança:**

- Auto Pan: a mesma lei da referência, com potência constante e até 3 dB a menos em mono.
- Tape Finish: volume estável e distorção parecida com a do rack de fita da referência.
- Channel Strip, Maximizer e Output Limiter: fazem o que o botão diz. De fábrica quase não mexem no som, porque são peças de fim de cadeia.
- Studio EQ, 3-Band Tone Stack, High Pass e o EQ do Channel Strip: ganho e frequência medidos batem com o painel.

## Critério para concluir cada rodada

- A medição mostra o efeito esperado dentro da faixa combinada para a revisão, e o A/B com nível ajustado confirma que a mudança ajuda no uso pretendido.
- A saída permanece finita, os controles cobrem uma faixa útil e a operação normal de controles e bypass não introduz estalos ou saltos de volume indesejados.
- Os presets anteriores abrem com áudio e controles consistentes. Quando a assinatura sonora precisar mudar de forma incompatível, a migração tem um caminho explícito.
- O registro deixa reproduzíveis a referência, a configuração, a versão anterior, a versão candidata e a decisão.

A sincronização por BPM fica como evolução do Analog Echo após revisar tempo, cauda e transições. O IbiFX já tem BPM no [Master Transport](../src/MasterTransport.h). A revisão desse recurso pode começar pelo relógio interno, com o tempo em segundos ainda disponível e um teste de subdivisão, como 500 ms em 1/4 e 250 ms em 1/8 a 120 BPM.
