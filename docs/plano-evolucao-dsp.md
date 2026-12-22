# Evolução do DSP do IbiFX

Esta sequência complementa o histórico de ROADMAP.md. O primeiro marco é a
segurança da cadeia atual. Medir o custo vem antes de rodar dois rigs juntos.
Cada entrega deve compilar, passar pelos testes da plataforma afetada e deixar
registradas as diferenças entre medição, teste automático e escuta.

| Ordem | Entrega e dependência | Risco principal e critério de aceitação |
| --- | --- | --- |
| 1 | Concorrência, comandos e buffers da cadeia atual | Corridas, controles perdidos e dados inválidos. Testar com sanitizadores, filas cheias, blocos variáveis e comparação offline. |
| 2 | Medição do callback com a cadeia estável | Telemetria alterar o custo. Medir percentis e prazos, com coleta limitada e sem bloqueio. |
| 3 | Troca de rigs preparados fora do callback | Dois rigs excederem o orçamento. Validar transição, erro de carga e descarte fora do áudio sem reiniciar o dispositivo. |
| 4 | Bypass suave e caudas por efeito | Eco congelado e sinal direto duplicado. Medir impulsos, silêncio e retomada. |
| 5 | Cenas sobre a mesma topologia | Aplicação parcial. Publicar um conjunto completo por bloco e preservar NAM e IR. |
| 6 | Contrato comum dos motores | Divergência entre interfaces. Testar comandos, estados e métricas sem transportar áudio pela UI. |
| 7 | Estéreo WASM a partir de processStereo | Vazamento entre canais. Verificar pan, mute, soma mono e controles depois do Merge. |
| 8 | Rotas no React sobre o motor estéreo | Estruturas inválidas. Validar edição e restauração de caminhos pelo núcleo. |
| 9 | Presets versionados com cenas e rotas | Perder recursos ou compatibilidade. Exercitar migração, caminhos relativos e arquivos ausentes. |
| 10 | NAM com diagnóstico por modelo | Taxas incompatíveis e custo variável. Comparar com o core oficial e testar modelos inválidos. |
| 11 | Oversampling por módulo com medição | Aliasing e custo. Comparar espectro, resposta e atraso de cada modo. |
| 12 | Compensação de latência por caminho | Apagar atrasos acústicos intencionais. Usar impulsos e compensar apenas latência declarada. |
| 13 | Gabinetes com dois microfones | Cancelamento de fase. Validar mistura e documentar origem das IRs e aproximações. |
| 14 | Transposição | Artefatos e latência. Medir atraso e escutar notas, acordes e transientes. |
| 15 | Efeitos estéreo | Cancelamento em mono. Testar canais separados, correlação e soma. |
| 16 | Distribuição web e integração desktop | Divergência entre builds. Validar artefatos estáticos em CI e paridade do adaptador nativo antes de substituir ImGui. |

O processamento permanece local em C++20. Presets e algoritmos existentes são
a referência de compatibilidade. A [memória de implementação](implementation-progress.md)
registra o ponto de retomada.
