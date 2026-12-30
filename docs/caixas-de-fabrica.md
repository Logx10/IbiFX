# Caixas de fábrica

O IbiFX vem com seis caixas próprias. Cada uma tem um som diferente, e cada amp já puxa a
caixa do seu tipo quando entra num rig novo na web.

| Caixa | Tipo | Som | Amps que a usam |
|---|---|---|---|
| Brit 4×12 Closed | Fechada, quatro falantes de 12" | Corpo cheio, topo macio | Brit 45, Brit 200, Brit 800, Brit Silver e os demais |
| V30 4×12 | Fechada e maior | Grave fundo, presença forte | Modern Hi-Gain, Ironheart |
| Studio 2×12 | Fechada e compacta | Grave curto, topo discreto | Uso geral |
| Open 1×12 American | Aberta, um falante | Grave solto, agudo aberto | American Clean |
| Chime 2×12 | Aberta, dois falantes | Grave leve, agudo aberto | Chime 30 |
| Tweed 4×10 | Aberta, quatro falantes de 10" | Médio-grave cheio, topo escuro | Tweed '59 |

## Como são feitas

`tools/generate_factory_irs.py` calcula os arquivos de `irs/Factory/`. Nenhuma captura entra na
conta. Cada `CabinetModel` descreve a caixa e soma:

- a ressonância do falante dentro da caixa, que dá o corpo;
- o som dos falantes vizinhos, o que sai por trás nas caixas abertas e a reflexão na madeira;
- as faixas de corpo, cava e presença, e o ponto em que o cone para de responder;
- quebras finas do cone, sorteadas com semente fixa, e o grave a mais do microfone de perto.

Os valores são nossos, ajustados até a resposta ficar na faixa medida nas caixas da referência.
O resultado é sempre o mesmo arquivo: rodar o script de novo não muda nada no git.

## Medidas

Comparação com dez caixas da referência, de 100 Hz a 5 kHz. A distância é a diferença média
entre as respostas de duas caixas, sem contar o volume.

| | Distância média entre duas caixas | Menor | Maior |
|---|---:|---:|---:|
| Referência | 3,3 dB | 0,5 dB | 5,8 dB |
| Seis caixas novas | 3,3 dB | 1,6 dB | 4,6 dB |
| Duas caixas antigas | 0,6 dB | | |

As dez caixas da referência têm corpo em 125 Hz, cava em 1,25 kHz e quase nada acima de
8 kHz. As seis novas também. `test_cabinet` confere essas três coisas e exige mais de 1,5 dB
entre quaisquer duas. São caixas próprias do IbiFX, não cópias de um modelo da referência.

## Caixas antigas

`Brit 4x12.wav` e `Open 1x12.wav` continuam iguais, porque presets salvos e de fábrica apontam
para elas. Na web, saem da biblioteca e aparecem como "(antiga)" nos rigs que já as usam.

## Sua IR

Os lugares para carregar uma IR própria na web se chamam **Sua IR 4×12** e **Sua IR 2×12**.
São os antigos "V30 4×12" e "Studio 2×12", com os mesmos IDs `visual.*`.

## Arte

| Caixa | Desenho |
|---|---|
| Chime 2×12, Tweed 4×10, Brit 4×12 Closed, Open 1×12 American | Série 06A |
| V30 4×12, Studio 2×12 | Série 02, que já traz o nome delas na placa |
| Sua IR 4×12, Sua IR 2×12 | Série 06A |
| As duas "(antiga)" | Série 02 |

As duas "Sua IR" têm arte nas duas séries, com o mesmo ID. Por isso o endereço do modelo 3D no
site inclui a série: `models/<série>/<id>.glb.gz`.
