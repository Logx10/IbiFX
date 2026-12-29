# Amps: assets e adaptações pendentes

Situação em 28/12/2026. Nada aqui impede o uso: todos os controles já funcionam
no painel lateral. O som de cada amp está em [Canais dos amps](canais-amps.md).

## Assets a gerar

O pedido completo, com os prompts prontos, está em [Pedido da Série 06](pedido-serie-06/PEDIDO.md)
e [Prompts](pedido-serie-06/PROMPTS.md). Onde houver diferença, vale o pedido.

O motor tem nove controles, em sete amps, que não aparecem no desenho.

| Amp | Controle | Módulo / id | Posições, na ordem do valor | De fábrica |
|---|---|---|---|---|
| American Clean | Channel | 0 / `channel` | Normal, Vibrato | Normal |
| American Clean | Bright | 0 / `bright` | Off, On | On |
| Tweed '59 | Channel | 2 / `channel` | Both, Bright, Normal | Both |
| Brit 45 (`amp.brit-plexi`) | Channel | 2 / `channel` | Both, Bright, Normal | Both |
| Brit 200 | Channel | 2 / `channel` | Both, Bright, Normal | Both |
| Chime 30 | Channel | 2 / `channel` | Top Boost, Normal, Brilliant | Top Boost |
| Modern Hi-Gain | Channel | 2 / `channel` | Clean, Vintage, Modern | Modern |
| Brit Silver | Channel | 2 / `channel` | Lead, Rhythm, Rhythm Clip | Lead |
| Brit Silver | Lead Master | 2 / `lead` | knob, 0 a 1 | 0,5 |

O Brit 800 não precisa de nada: o original tem um canal só. O Ironheart 120 e o
Ironheart Preamp já têm os canais no desenho.

### O que refazer em cada amp

Na pasta do amp, em `assets/gear/serie-02/` (Chime 30 em `serie-05/`):

- `body.png`: a placa com o furo e o rótulo do controle novo, sem a peça. Mantenha o
  tamanho e o enquadramento da imagem atual, para as posições dos outros controles
  continuarem valendo.
- `preview.png`: a mesma placa com todas as peças montadas. No Chime 30, também `thumb.png`.
- `models/<id>.glb`: a textura nova e um pivô para o controle.
- `catalogo.json`: a entrada do controle, com módulo, id, posição e tamanho.

### O que dá para reaproveitar

- Chaves de três posições: `select-3-0.png` a `select-3-2.png`, em `serie-05/_shared`. Para os
  amps da Série 02, copie para `serie-02/_shared`.
- Chaves de duas posições: `toggle-off.png` e `toggle-on.png`, em `serie-02/_shared`.
- Lead Master do Brit Silver: o knob `darkgold.png`, que o amp já usa.

Ou seja, só as sete placas são desenho novo.

### Cuidados

- Sem nome nem logotipo de fabricante. Parecer com o amp real pode.
- No Brit Silver entram dois controles numa placa que já tem oito. É a mais apertada: vale
  começar por ela, para definir o tamanho da chave.
- A cena `serie-02/source/ibiFX-Amps.blend` ainda traz o nome antigo do Brit 45. Corrija
  antes de exportar de novo, ou a placa volta a dizer Brit Plexi.
- O passo a passo para gerar as imagens está em [Prompt dos assets](prompt-assets.md).

## Adaptações possíveis no som

Nenhuma está decidida. A primeira coisa é a escuta com guitarra: os últimos
ajustes só foram conferidos por medição.

| Amp | O que pode mudar | Quando vale a pena |
|---|---|---|
| Brit 200 | Gain mais curto. O 3 da referência equivale ao nosso 7 | Se ele parecer limpo demais. Hoje é escolha: é o amp de limpo firme |
| American Clean | Menos grave e mais agudo com Bright ligado e pouco Volume | Se soar abafado perto do Twin. Afasta do Showman, a outra referência |
| Tweed '59 | Gain mais curto. O 10 da referência fica no nosso 9 | Se o fim do botão saturar demais |
| Modern, canal Clean | Distorcer menos com nota forte: 9% contra 2% na referência | Se o limpo sujar com captador forte |
| Brit 45 e Brit 200, canal Both; American Clean, Vibrato | Ajuste de ouvido, porque não há referência medida | Se destoarem dos outros canais |

A carga do falante (`load`) foi medida no Brit 800, no Brit Silver e no Modern em 29/12/2026
e não entra: com ela, os três ficam mais longe da referência na maioria dos ajustes. O
Ironheart não tem equivalente lá para medir.

## Caixas de fábrica

As seis caixas novas já têm som próprio: ver [Caixas de fábrica](caixas-de-fabrica.md). Falta a
arte. Por enquanto elas usam a de outra caixa, com o nome dela na placa:

| Caixa | Arte usada hoje | O que gerar |
|---|---|---|
| Chime 2×12 | Studio 2×12 | Caixa aberta com dois falantes de 12", marrom com losangos dourados, par do Chime 30 |
| Tweed 4×10 | Brit 4×12 | Caixa aberta com quatro falantes de 10", tweed com tecido marrom listrado, par do Tweed '59 |
| Brit 4×12 Closed | Brit 4×12 | Só a placa com o nome novo |
| Open 1×12 American | Open 1×12 | Só a placa com o nome novo |

As placas dos lugares "Sua IR" também entram no [pedido](pedido-serie-06/PEDIDO.md). Quando a arte
chegar, ela vai para `assets/gear/serie-06/`; depois tire o empréstimo em `factoryCabinets`, no `apps/web/src/gear/catalog.ts`. Sem marcas de fabricantes.

As antigas ficam como estão: trocar os arquivos delas mudaria os presets salvos.

Qualquer mudança de som deve entrar como um valor novo dos parâmetros internos
(`voice`, `load`, `taper`), nunca trocando o sentido de um valor existente. É isso que
mantém os presets salvos com o som que tinham.
