#pragma once

#include <cmath>

// Impede que uma única amostra inválida contamine a memória de filtros,
// ecos e modelos. Mantém valores finitos acima de 1 para preservar headroom.
inline float cleanAudioSample(float sample) noexcept
{
    return std::isnormal(sample) ? sample : 0.0f;
}
