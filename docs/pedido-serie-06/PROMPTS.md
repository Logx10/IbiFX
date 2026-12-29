# Prompts da Série 06

Anexe o pacote do pedido (`PEDIDO.md`, `motor-serie-06.json` e as cenas `.blend`) e cole **um**
dos prompts. Faça a Parte A primeiro: é menor e aparece mais no app.

## Parte A · Caixas

```text
Você vai produzir a Parte A da Série 06 do ibiFX, um simulador de guitarra: duas caixas novas, Chime 2×12 e Tweed 4×10, e quatro caixas atuais com outra placa.

Leia o PEDIDO.md inteiro antes de começar. Faça só a Parte A. Parta da cena ibiFX-Amps.blend para manter a mesma luz, câmera, escala e materiais. Para o visual da Chime 2×12, use também a cena ibiFX-Serie-05.blend, onde está o amp Chime 30.

Ordem do trabalho:
1. Modele a Chime 2×12 e a Tweed 4×10.
2. Antes de seguir, me mostre o preview.png e o open.png das duas, ao lado dos amps Chime 30 e Tweed '59, e espere a minha aprovação.
3. Depois, troque as placas das quatro caixas atuais.
4. Exporte os PNGs, os GLBs, o catálogo e a cena, e faça a conferência da Parte A.

Nenhum nome, logotipo ou letra característica de fabricante real pode aparecer. A única marca é ibiFX.

Entregue ibiFX-Serie-06A.zip e diga o que conferiu e o que não conseguiu fazer.
```

## Parte B · Painéis dos amps

```text
Você vai produzir a Parte B da Série 06 do ibiFX, um simulador de guitarra: o painel de sete amps que ganharam chave de canal.

Leia o PEDIDO.md inteiro antes de começar. Faça só a Parte B. Parta das cenas ibiFX-Amps.blend (seis amps) e ibiFX-Serie-05.blend (Chime 30). Mude só o painel de controles. O resto de cada amp fica igual.

Ordem do trabalho:
1. Faça primeiro o Brit Silver, que tem dez controles e é o mais apertado.
2. Me mostre o preview.png dele no tamanho real e espere a minha aprovação do tamanho do seletor e das letras.
3. Aplique a mesma solução nos outros seis.
4. Exporte os PNGs, os GLBs, o catálogo e a cena, e rode o validador contra o motor-serie-06.json.

Os controles precisam bater exatamente com o motor-serie-06.json. Nenhum nome ou logotipo de fabricante real pode aparecer.

Entregue ibiFX-Serie-06B.zip, com o resultado do validador, e diga o que não conseguiu fazer.
```

## Se vier errado

| Problema | Responda |
|---|---|
| Placa com letra errada | `O texto da placa saiu errado. Refaça com a fonte Unbounded-SemiBold.ttf, escrito exatamente assim: CHIME 2×12` |
| Caixa inclinada ou com perspectiva | `Quero a vista frontal reta, com câmera ortográfica, igual ao preview.png das caixas da Série 02.` |
| Falantes da Tweed grandes demais | `São quatro falantes de 10 polegadas, com 254 mm de diâmetro cada, e espaço visível entre eles.` |
| Chime parecida com a Studio | `A Chime 2×12 é marrom com losangos dourados, igual ao amp Chime 30. O vinho é da Studio 2×12.` |
| Amp diferente do original | `Mude só o painel de controles. Vinil, tecido, placa, alça e tamanho da imagem ficam iguais aos atuais.` |

## Quando os arquivos chegarem

Guarde os ZIPs numa pasta do computador e passe o caminho. A conferência, a troca da arte
emprestada em `apps/web/src/gear/catalog.ts` e os testes são feitos no projeto.
