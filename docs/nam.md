# Modelos NAM

O IbiFX toca capturas `.nam` com o
[NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore)
fixado no commit `d3189ed`. `src/NamModel` adapta o core à cadeia mono.
Antes de o core ver o arquivo, `src/NamFile` confere o conteúdo. Depois,
`src/NamDiagnostics` mede o custo do modelo.

## O que é conferido

O core confia no arquivo. Ele lê os pesos em sequência e só confere a
contagem no fim. Com pesos a menos, lê memória além do vetor; o LSTM nem
confere. Um campo ausente cai num `assert` do nlohmann::json, e em Release
isso é acesso indefinido. Os testes com ASan mostraram as duas falhas.

`namfile::validate` recusa o arquivo antes do core quando:

- o JSON é inválido ou falta `version`, `architecture`, `config` ou `weights`;
- algum campo tem o tipo errado, por exemplo pesos ou loudness em texto;
- a versão está fora da faixa aceita pelo core (0.5.0 a 0.7.0);
- a taxa declarada não está entre 8 e 384 kHz. Sem taxa, o modelo roda na
  taxa do motor;
- a arquitetura é desconhecida ou alguma dimensão passa de 65.536;
- o campo receptivo passa de 2²⁰ amostras;
- a contagem de pesos difere da configuração.

A contagem cobre WaveNet, inclusive A2, slimmable, FiLM, grupos, cabeça
pós-pilha e `condition_dsp`, além de LSTM e ConvNet. Usa a configuração
que o próprio core interpreta. Contêineres e sequências são conferidos em
cada submodelo. O Linear confere o tamanho antes de ler. Os testes conferem
a conta em todos os modelos de exemplo do core.

`src/JsonAssert.h` entra em todos os arquivos do projeto pelo CMake. Ele
transforma o `assert` do nlohmann em exceção, para os campos que o core lê
e a validação não cobre.

Uma recusa mantém o modelo anterior tocando. A mensagem diz o motivo, por
exemplo: `o arquivo tem 108 pesos, e a configuração LSTM pede 109`.

## Taxas diferentes

Um modelo treinado a 48 kHz num motor a 44,1 kHz não é mais recusado. O
`RateAdapter` (`src/StreamResampler`) converte a entrada para a taxa do
modelo, roda o modelo e converte de volta. É o mesmo princípio do plugin
oficial.

- A conversão usa sinc janelado por Kaiser com razão racional exata. Entre
  44,1 e 48 kHz a tabela tem 160 ou 147 fases, e o tempo avança em inteiros.
- O corte fica em 92% da menor Nyquist. A resposta é plana até cerca de
  18 kHz a 44,1 kHz. Um tom de 23,5 kHz descendo de 48 para 44,1 kHz sai
  a -91 dB.
- A ida e volta de senos de 100 Hz a 15 kHz erra entre -87 e -120 dB.
- Uma fila absorve a variação de amostras por bloco e começa com o atraso
  em zeros. O atraso é fixo, declarado em `latencySamples()` e somado pela
  cadeia: 55 amostras (1,25 ms) de 44,1 para 48 kHz e 60 no sentido
  contrário. O impulso sai exatamente nesse atraso.
- As taxas precisam ser inteiras. Razões sem forma simples, como 47.999 e
  48.000 Hz, são recusadas.

A web continua pedindo um contexto de 48 kHz quando há NAM. Assim, um
modelo de 48 kHz roda sem conversão e um de 44,1 kHz passa a funcionar.

## Saída corrigida

A saída bruta do modelo passa por um limite antes do ganho de saída. Uma
amostra não finita vira zero, e uma acima de ±16 (+24 dBFS) é limitada.
O core não realimenta a saída, então o resto do sinal não muda.
`correctedSamples()` conta as correções desde o último `prepare`. Um
modelo saudável fica em zero.

## Diagnóstico

`namdiag::analyzeFile` e `analyzeText` carregam o modelo numa instância
própria, fora da cadeia que toca. Depois cronometram o processamento de
notas sintéticas na taxa e no bloco pedidos. O relatório traz:

- nome, autor, equipamento, arquitetura e versão do arquivo;
- taxa de treino, taxa do motor e conversão, com o atraso;
- loudness, níveis de entrada e saída em dBu e o ESR do treino, quando o
  arquivo informa;
- pesos e tamanhos de um contêiner. O IbiFX usa o maior, como o core;
- custo médio, em fração de um núcleo, e o pior bloco, em fração do prazo;
- avisos: conversão, custo moderado (20%) ou alto (50%), loudness
  ausente e saída corrigida.

Onde aparece:

- **Terminal:** `ibifx --nam-info arquivo.nam [taxa] [bloco]`. O padrão é
  48 kHz e bloco 128.
- **Desktop:** o painel do NAM mostra o relatório. A medição roda em
  segundo plano na taxa e no bloco do motor, uma de cada vez. Correções da
  saída aparecem ao vivo.
- **Web:** ao escolher o `.nam`, a faixa do arquivo mostra arquitetura,
  taxa e CPU. Clicar abre o relatório. Um arquivo inválido aparece como
  **Modelo inválido**, com o motivo, antes de ligar o áudio. A medição usa
  o módulo `ibifx-presets.mjs`, na thread da interface, a 48 kHz com
  blocos de 128.

Num Apple M4, uma captura WaveNet slimmable real (14.017 pesos no arquivo,
12.146 no maior tamanho) custou de 2,7% a 3,8% de um núcleo em bloco 128,
conforme a rodada. A 44,1 kHz com conversão, o custo fica perto do de
48 kHz sem conversão; o pior bloco varia mais que a média.

## Comparação com o core oficial

`tests/test_nam_model.cpp` usa o core diretamente, como o plugin oficial:
`get_dsp`, `Reset` e `process`.

- Em todos os modelos de exemplo do core, a saída do adaptador é igual à
  do core nos mesmos blocos. O teste usa blocos variáveis e tolerância de
  1e-7. O próprio core arredonda diferente conforme o tamanho do bloco,
  até 5e-6 no `slimmable_wavenet`. Por isso a comparação usa a mesma
  partição. Esse exemplo tem pesos sintéticos e passa de +24 dBFS; o teste
  confere que só essas amostras foram limitadas.
- Um tom de 1 kHz a -12 dBFS em `A2.nam`, `lstm.nam` e `wavenet.nam`: o
  core a 48 kHz e o IbiFX a 44,1 kHz com conversão. A fundamental difere
  menos de 0,1 dB e os harmônicos 2 a 5, menos de 0,5 dB.
- 30 arquivos inválidos são recusados com mensagem, sem derrubar o
  processo, inclusive no ASan.

## Pendências

- Escolher o tamanho menor de um contêiner para economizar CPU. O core
  troca de tamanho com uma reinicialização que não é segura durante o áudio.
- Normalizar o volume pelo loudness, como a opção do plugin oficial.
- Calibrar a entrada pelo nível em dBu, quando o arquivo informa.
- Escutar com guitarra os modelos convertidos.
