#pragma once

#include <string>

#include "Preset.h"

// Serialization — conversão entre Preset e um texto humano e depurável
// (AI_GUIDELINES §35).
//
// POR QUE NÃO JSON
// JSON pediria uma dependência nova, e o projeto não tem nenhuma além do
// miniaudio (vendorizado, um único header) — o próprio WavFile.h escreve seu
// parser de RIFF à mão pelo mesmo motivo. O formato aqui segue a mesma
// escolha: orientado a linha, cada uma começando com uma palavra que diz o
// que ela é, legível sem ferramenta nenhuma e pequeno o bastante para caber
// em poucas dezenas de linhas de parser.
//
// O FORMATO, EM UM EXEMPLO
//
//     preset Lead Classico
//     module NoiseGate 0
//     param threshold 0.02
//     param release 0.15
//     module Cabinet 0
//     ir audio/ir/bassman.wav
//     param mix 1
//     item amp.brit-800 7 loop 1
//     item rack.digital-delay 1
//     item cab.4x12-brit.sm57 1
//
// `module <tipo> <0 ou 1 de bypass>` abre um módulo novo; as linhas `param`
// e `ir` seguintes pertencem a ele, até o próximo `module`. `item` descreve
// o agrupamento visual da lista e pode aparecer antes ou depois dos módulos.
// `loop N` diz que os N itens seguintes estão no loop de efeitos do amp. Um
// último campo opcional traz os grupos do item ("item ... 5 loop 2 AC", ver
// PedalGroups.h). `groupkey A 1` guarda a tecla que aciona o grupo A.
// `oversampling N`, dentro de um módulo, escolhe o fator 1, 2, 4 ou 8; sem a
// linha, o módulo usa o padrão de 4×. `ir2 <caminho>`, num Cabinet, é a IR
// do segundo microfone.
// Linhas em branco e começadas com '#' são ignoradas.
//
// VERSÕES
// `format 5` é o atual: o Gain dos amps virou um potenciômetro e o Sag ganhou
// a escala da queda real da fonte. Os anteriores são convertidos ao abrir
// (ver migrateAmpFeel). O formato 4 acrescentou `ir2`. O formato 3
// acrescentou `oversampling`. Os formatos 2 e 3 leem igual, sem as linhas. Arquivos sem a linha são o formato
// 1 e passam pelas migrações de receitas antigas, deduzidas da estrutura dos
// módulos. Um formato maior que o deste executável é recusado, em vez de
// carregado pela metade. Executáveis anteriores ao formato 2 recusam a
// linha `format` como desconhecida.
namespace preset
{
inline constexpr int kFormat = 5;

// Converte um Preset no seu texto. Sempre termina em '\n'.
std::string serialize(const Preset& p);

// Lê um Preset a partir do texto no formato acima.
//
// Lança std::runtime_error em linha malformada (module/param/ir sem os
// campos esperados, ou palavra-chave desconhecida). Um tipo de módulo que
// não existe não é erro AQUI — só vira erro em preset::apply(), que é quem
// de fato tenta construir o módulo.
Preset deserialize(const std::string& text);
}
