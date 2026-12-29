# SoundCraft + IbiFX: um fluxo de guitarra em um app

> **Situação em 29/12/2026:** o plugin `com.ibifx.studio` cobre o marco 2 e a janela do marco 3 no
> macOS, além da taxa e do tamanho de bloco livres do marco 5. Ainda não foi aberto no SoundCraft.
> O texto abaixo é o plano original. Ver [Plugin CLAP](plugin-clap.md).

## Resultado desejado

O SoundCraft é a aplicação principal. Em uma pista de guitarra, o usuário abre
**IbiFX Guitar** como insert CLAP, monta pedais, amplificador e cabinet em uma
janela própria, grava a DI e ouve o timbre em tempo real. O mixer do SoundCraft
cuida de pistas, buses, envios, automação e bounce. Um único instalador traz o
app e o plugin; a sessão reabre com o mesmo timbre.

```mermaid
flowchart LR
    G[Guitarra / interface] --> SC[SoundCraft: pista e gravação DI]
    SC --> P[IbiFX Guitar: pedais → amp → cabinet]
    P --> M[SoundCraft: mixer, buses e automação]
    M --> O[Monitores / bounce]
```

CLAP é a fronteira entre o motor C++ do IbiFX e o host Rust do SoundCraft.
Cada projeto continua responsável por seu código, enquanto a distribuição e
o fluxo de uso formam um único produto. O bridge offline atual segue útil
para imprimir um timbre e compartilhar áudio sem depender de um plugin ativo.

## Dois tipos de amp, uma cadeia de sinal

O slot **Amp** do IbiFX aceita tanto uma simulação própria quanto uma captura
NAM. Pedais antes do amp, cabinet/IR e efeitos depois dele funcionam do mesmo
jeito nos dois casos:

`DI → Gate/Boost/Drive → Amp modelado OU NAM → Cabinet/IR → efeitos → SoundCraft`

O NAM também é um módulo de processamento geral: uma captura de pedal pode
ficar antes do amp. As duas capturas atuais são de **amp head**, portanto usam
o slot Amp e recebem um cabinet/IR depois. Uma captura que já inclua cabinet
deve ser identificada para evitar aplicar outro cabinet sem querer.

| Tipo de amp | Controles no IbiFX Guitar |
| --- | --- |
| **Modelado pelo IbiFX** (Ironheart, Modern Hi-Gain, Brit etc.) | Controles implementados para aquele modelo, como gain, EQ, presence, sag ou master quando disponíveis. |
| **NAM** | Seleção da captura, nível de entrada e saída. EQ, boost, sag adicional ou outros ajustes podem ser colocados ao redor do NAM como módulos do IbiFX; não são knobs internos da captura. |

Trocar o tipo de amp preserva os pedais e o cabinet da cadeia. O estado da
sessão guarda qual amp foi escolhido e seus parâmetros. No modo de dois
caminhos, A pode usar um amp modelado e B um NAM, ou qualquer outra combinação.
A interface deve separar visualmente os controles próprios do amp dos efeitos
adicionados antes/depois da captura.

## Ponto de partida

| Já funciona | Falta para o fluxo completo |
| --- | --- |
| SoundCraft descobre e processa os três rigs CLAP do IbiFX. | Instalar e descobrir o plugin automaticamente, sem `CLAP_PATH`. |
| SoundCraft hospeda CLAP com parâmetros, estado e janelas próprias. | O plugin IbiFX ainda expõe apenas portas de áudio, sem `clap.params`, `clap.state` ou `clap.gui`. |
| IbiFX tem pedais, Ironheart, NAM, cabinet, presets e split estéreo. | Escolher módulos e arquivos, editar controles e salvar a cadeia dentro do SoundCraft. |
| O mixer tem pistas, pan, buses e Ø por pista. | Nível, pan, polaridade e alinhamento temporal independentes dentro do rig de dois amps/cabinets. |
| Os presets atuais usam capturas locais em 48 kHz. | Resolver arquivos ausentes e taxas de amostragem de forma clara e recuperável. |

## Marcos de implementação

### 1. Primeiro app instalável

- Compilar SoundCraft e IbiFX CLAP juntos no pipeline de distribuição do fork.
- Incluir o binário CLAP no pacote do app e registrar sua pasta na busca de
  plugins durante a inicialização. Assinar o plugin junto com o app no macOS.
- Expor **IbiFX Guitar** na categoria de guitarra e oferecer um template de
  sessão que já cria DI, pista de amp, Guitar Bus e doubles.
- Incluir um timbre inicial reproduzível com o Ironheart e uma IR sintética
  própria do IbiFX. Remover a exigência atual de NAM para que o plugin aceite
  qualquer amp implementado na cadeia.
- Mostrar no app quando um preset, NAM ou IR local estiver faltando, com o
  caminho esperado e uma ação para localizar o arquivo.

**Aceite:** em uma instalação limpa no macOS, o usuário cria uma sessão de
guitarra, insere IbiFX, monitora a entrada e grava DI + som processado sem
configurar variáveis de ambiente.

### 2. Um plugin de timbre editável e recuperável

- Substituir a escolha fixa entre três IDs por um plugin principal com presets
  selecionáveis. Manter a leitura dos presets antigos e um caminho de migração
  para sessões que usam os IDs atuais.
- Expor `clap.params` com IDs estáveis para bypass, ganho, drive, tone, gate,
  amp, cabinet e controles de cada caminho; enviar mudanças por uma fila sem
  travar a thread de áudio. O editor genérico do SoundCraft serve como primeiro
  controle e permite automação.
- Expor `clap.state` com versão, ordem dos módulos, parâmetros, roteamento,
  referências aos arquivos e hashes para relocalização. A sessão salva o estado
  completo do timbre; NAM e IR continuam na biblioteca local.
- Carregar NAM/IR e preparar o DSP fora da thread de áudio; trocar a cadeia
  pronta no limite de um bloco, sem interrupção ou alocação no callback.
- Expor no mesmo slot Amp a escolha entre os amps modelados pelo IbiFX e um
  módulo NAM de amp head, mantendo a possibilidade de usar NAMs de outros
  tipos como módulos da cadeia. A troca mantém os outros módulos; Cabinet/IR pode ser
  escolhido independentemente. Mostrar os controles nativos do amp modelado
  ou Input/Output e informações da captura no módulo NAM.

**Aceite:** montar **Gate → Screamer → Ironheart ou NAM → Cabinet** dentro de
uma sessão, alternar entre os dois tipos de amp, salvar, fechar e reabrir sem
perder a escolha nem os controles. O bounce e o monitoramento usam a mesma
cadeia.

### 3. Janela IbiFX dentro do fluxo do SoundCraft

- Criar uma janela `clap.gui` flutuante para macOS primeiro, porque o host já
  suporta esse modo. Reaproveitar a identidade visual e os componentes do
  pedalboard do IbiFX após separar a UI atual do motor de áudio próprio.
- Organizar a janela em biblioteca, cadeia de sinal, controles do módulo
  selecionado, presets e indicação de entrada/saída. O mixer e a timeline
  continuam no SoundCraft.
- Oferecer arrastar e soltar pedais, NAMs e IRs; ligar/desligar módulos;
  comparar A/B; desfazer/refazer; relocalizar arquivos ausentes.
- Garantir teclado, nomes/estados acessíveis e um editor genérico funcional
  caso a janela própria não abra.

**Aceite:** o usuário cria e ajusta um timbre de metal sem sair do SoundCraft
nem editar arquivos de preset manualmente. As mudanças aparecem na automação
e são restauradas na sessão.

### 4. Mixer de amps e cabinets

- Colocar dois caminhos independentes dentro do plugin: amp e cabinet A/B,
  cada um com volume, pan, mudo, solo e inversão de polaridade. Cada caminho
  escolhe livremente amp modelado ou NAM.
- Adicionar deslocamento temporal fino por caminho para alinhar IRs e
  microfones; mostrar o valor em amostras e milissegundos. Medir e informar ao
  host a latência fixa do plugin quando houver.
- Incluir soma mono para conferência e medidores L/R no editor. Automatizar
  os controles por `clap.params` e permitir usar duas instâncias em pistas
  separadas quando o usuário quiser mixer completo por amp.
- Manter um preset **Metal Rhythm** com Gate, Green Screamer, amp high gain e
  cabinet que o usuário possua. Um preset sem arquivos de terceiros pode usar
  apenas DSP e IRs próprias do projeto.

**Aceite:** um Ironheart no caminho A e um NAM no B podem ser equilibrados e
alinhados em estéreo e mono; a polaridade de A não altera B; sessão reaberta e
bounce preservam o resultado.

### 5. Robustez e lançamento

- Testar 48 kHz primeiro; depois aceitar 44,1/96 kHz quando o modelo permitir
  ou usar conversão validada, com erro claro nos casos incompatíveis.
- Remover o limite fixo de 8192 amostras por callback ou processar blocos
  maiores em partes pré-alocadas. Testar troca de preset durante playback,
  gravação, stop/start, undo, bounce e sessão com arquivo ausente.
- Medir CPU, latência, picos e equivalência entre render ao vivo/offline em
  macOS arm64. Adicionar Windows e Linux depois do fluxo macOS estabilizado.
- Empacotar apenas código, receitas e áudio cuja distribuição seja permitida;
  oferecer importação local e links dos packs externos usados nos exemplos.

**Aceite:** uma instalação nova abre o template, grava, reabre e exporta sem
passos de terminal; o plugin é encontrado automaticamente e falhas de arquivos
ou taxa de amostragem são explicadas na interface.

## Ordem de entrega

O primeiro marco já cria a experiência de **um app**. Os marcos 2 e 3 tornam
o IbiFX um instrumento de timbragem completo dentro dele. O marco 4 resolve o
mix de dois amps/cabinets; o marco 5 prepara a distribuição mais ampla.

Cada marco deve ter um PR no IbiFX para o plugin/DSP e outro no fork do
SoundCraft quando houver mudança no host, no template ou no empacotamento.
O teste de aceitação é sempre uma sessão real de guitarra: DI gravada, insert
ativo, projeto salvo/reaberto e bounce comparado ao monitoramento.
