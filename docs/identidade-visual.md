# Identidade visual

Como a identidade da marca ibiFX ("Vintage × Modular × Preciso × Boutique")
aparece na interface desktop (ImGui) e na interface React do Studio e da web.

## Logo

O logo em script fica em `assets/brand/ibifx-logo.png`, com fundo
transparente, lido pelo `stb_image` (`third_party/stb`).

O app procura o arquivo em `assets/brand/` a partir do diretório de trabalho, como
já faz com `presets` e `irs`. Se o arquivo não existir, o cabeçalho mostra o
nome em texto. O pacote do CI copia a pasta `assets`.

## Paleta

| Nome | Hex | Uso na interface |
|---|---|---|
| Ivory | `#E8E0CC` | Texto principal, controles das miniaturas |
| Charcoal | `#111315` | Fundo da janela, corpo dos amps |
| Warm Gray | `#9D978A` | Texto secundário, bordas e separadores |
| Vintage Gold | `#C7B08A` | Único acento: títulos, seleção, aba ativa, placa dos amps |

As constantes ficam no topo de `src/gui/DesktopUI.cpp` (`kIvory`, `kCharcoal`,
`kWarmGray`, `kVintageGold`). Cores com função própria continuam fora da
paleta: verde, amarelo e vermelho dos medidores, LED vermelho do pedal e o
indicador de gravação.

## Tipografia

- **Script da marca:** só no logo, como imagem.
- **Rótulos e nomes:** [Unbounded](https://github.com/googlefonts/unbounded)
  SemiBold, uma sans larga com licença OFL, no lugar da Monument Extended
  (comercial) da folha de marca. É usada em caixa alta com espaçamento largo
  (`trackedCaps()`) nos títulos de seção e no slogan, nas abas Pedaleira e
  Prática e no nome serigrafado dos painéis de equipamento.
- **Texto corrido:** a fonte padrão do ImGui.

O arquivo fica em `assets/fonts/Unbounded-SemiBold.ttf`, com a licença em
`assets/fonts/Unbounded-OFL.txt`. Se o arquivo não existir, o app usa a fonte
padrão em todos os lugares.

## Equipamentos

Os equipamentos são homenagens white label aos modelos que inspiraram a
modelagem. O visual pode lembrar o original (formato, cor, disposição dos
knobs), mas nunca leva logo, nome ou marca do fabricante; o nome exibido é o
do catálogo do IbiFX. A lista está em `assets-equipamentos.md`.

## Elementos

- Botões, campos e abas em pílula (`FrameRounding` 12).
- Linha dourada fina sob os títulos de seção.
- Os quatro traços inclinados (`drawBrandStripes()`) no canto do editor de
  equipamento.
- O swoosh não é desenhado pela interface; aparece só no logo.

## Interface React (Studio e web)

A mesma paleta vale em `apps/web/src/styles.css` e `gear/gear.css`:

- As variáveis ficam no `:root`: `--ivory`, `--charcoal`, `--warm-gray`,
  `--gold` e `--display` (Unbounded).
- Os fundos e bordas formam uma escala que vai do carvão ao cinza quente; os
  textos, do cinza quente ao marfim. Os antigos tons verde-oliva saíram.
- O dourado vintage é o acento: seleção, aba ativa, títulos, botão de áudio.
- Cores com função própria continuam: verde de ligado, vermelho de gravação
  e de clip, e as cores dos caminhos da cadeia (dourado, cobre e azul aço,
  em tons envelhecidos). O fio principal da cadeia é cinza quente.
- Rótulos em pílula, em caixa alta: abas da biblioteca (na fonte do
  sistema, para caberem as cinco), e na Unbounded "No rig", "+ Loop", o
  timbre no navegador de presets e a etiqueta **L·R** dos efeitos estéreo.
- Títulos de seção (Biblioteca, nomes de rota, afinador, prática, presets)
  na Unbounded.
- As quatro listras inclinadas em dourado ao lado do logo, e uma linha
  dourada fina sob o cabeçalho.
