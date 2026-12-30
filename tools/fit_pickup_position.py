#!/usr/bin/env python3
"""Efeito médio da posição do captador: single da Strat -> humbucker da Les Paul.

Uso: python3 tools/fit_pickup_position.py
Só biblioteca padrão. Imprime a curva, a sensibilidade às medidas e os
filtros usados em src/PickupSimulator.cpp.

Modelo (Tillman, https://till.com/articles/PickupResponse): um captador a X da
ponte responde sin(pi*X*f / (L*f0)), e a janela W da bobina multiplica por
sinc(W*f / (2*L*f0)). O humbucker são duas bobinas separadas por S, o que
multiplica por cos(pi*S*f / (2*L*f0)). Os zeros dependem da corda solta (f0),
não da casa, mas são diferentes em cada corda: num sinal mono só dá para
aplicar a razão entre as médias de energia das seis cordas.
"""

import math

STRINGS = (82.41, 110.0, 146.83, 196.0, 246.94, 329.63)
COIL_MM = 25.4          # janela de uma bobina (Tillman: cerca de 1 pol.)
COIL_SPACING_MM = 18.0  # entre os dois pólos de um humbucker comum
STRAT_MM, LP_MM = 647.7, 628.65
# Strat: medidas de Tillman (1,625 e 6,375 pol.); o da ponte é inclinado, com o
# grave mais longe da ponte. Les Paul: molde de uma '59 (577,9 e 477,8 mm da
# pestana), descontada a compensação da ponte.
SLANT_MM = 4.6
BRIDGE = (41.3, SLANT_MM, 48.0)
NECK = (161.9, 0.0, 147.0)


def response(f, f0, scale, distance, humbucker):
    u = math.pi * f / (scale * f0)
    window = u * COIL_MM / 2
    value = math.sin(u * distance) * math.sin(window) / window
    return value * math.cos(u * COIL_SPACING_MM / 2) if humbucker else value


def curve(place, coil_spacing=True):
    """[(Hz, dB)] em 1/12 de oitava, com média de 1/3 de oitava, 80 Hz-10 kHz."""
    strat, slant, lp = place
    grid = [80 * 2 ** (i / 48) for i in range(int(48 * math.log2(10000 / 80)) + 1)]
    source, target = [], []
    for f in grid:
        a = b = 0.0
        for index, f0 in enumerate(STRINGS):
            if f < f0 * 0.97:
                continue
            offset = slant * (1 - 2 * index / 5)
            a += response(f, f0, STRAT_MM, strat + offset, False) ** 2
            b += response(f, f0, LP_MM, lp, coil_spacing) ** 2
        source.append(a)
        target.append(b)
    result = []
    for i in range(0, len(grid), 4):
        low, high = max(0, i - 8), min(len(grid), i + 9)
        if sum(source[low:high]) > 0:
            result.append((grid[i], 10 * math.log10(sum(target[low:high]) / sum(source[low:high]))))
    # O volume fica com os 5 dB do simulador: aqui só a forma, zero em 100-1000 Hz.
    reference = [db for f, db in result if 100 <= f <= 1000]
    mean = sum(reference) / len(reference)
    return [(f, db - mean) for f, db in result]


def section(kind, f0, q, gain, f, rate=192000.0):
    """dB de uma seção RBJ (peak, high), a mesma do C++."""
    a, w = 10 ** (gain / 40), 2 * math.pi * f0 / rate
    alpha, c, r = math.sin(w) / (2 * q), math.cos(w), 2 * math.sqrt(a)
    if kind == "peak":
        b = (1 + alpha * a, -2 * c, 1 - alpha * a)
        d = (1 + alpha / a, -2 * c, 1 - alpha / a)
    else:
        b = (a * ((a + 1) + (a - 1) * c + r * alpha), -2 * a * ((a - 1) + (a + 1) * c),
             a * ((a + 1) + (a - 1) * c - r * alpha))
        d = ((a + 1) - (a - 1) * c + r * alpha, 2 * ((a - 1) - (a + 1) * c),
             (a + 1) - (a - 1) * c - r * alpha)
    z = complex(math.cos(2 * math.pi * f / rate), -math.sin(2 * math.pi * f / rate))
    return 20 * math.log10(abs((b[0] + b[1] * z + b[2] * z * z) / (d[0] + d[1] * z + d[2] * z * z)))


def fit(points, kinds, start):
    """Busca por coordenadas, com passo que encolhe. Devolve (parâmetros, erro rms)."""
    def error(p):
        total = 0.0
        for f, db in points:
            total += (p[0] + sum(section(k, *p[1 + 3 * i:4 + 3 * i], f) for i, k in enumerate(kinds)) - db) ** 2
        return math.sqrt(total / len(points))

    p, best = list(start), error(start)
    step = 1.0
    while step > 0.02:
        improved = False
        for i in range(len(p)):
            for direction in (1, -1):
                trial = list(p)
                role = (i - 1) % 3 if i else 2
                if role == 0:
                    trial[i] = min(9000, max(60, p[i] * 2 ** (direction * step * 0.5)))
                elif role == 1:
                    trial[i] = min(1, max(0.3, p[i] * 2 ** (direction * step * 0.5)))
                else:
                    trial[i] = min(9, max(-12, p[i] + direction * step * 2))
                value = error(trial)
                if value < best - 1e-6:
                    p, best, improved = trial, value, True
        if not improved:
            step /= 2
    return p, best


def main():
    for name, place, kinds, start in (
        ("ponte", BRIDGE, ("peak", "high"), (0, 3700, 0.7, -4, 7500, 0.7, -5)),
        ("braço", NECK, ("high",), (0, 2500, 0.7, -5)),
    ):
        points = curve(place)
        print(f"{name}\n     Hz   médio   LP -6 mm   LP +6 mm   uma bobina")
        variants = [curve((place[0], place[1], place[2] + d)) for d in (-6, 6)] + [curve(place, False)]
        for i in range(0, len(points), 4):
            f, db = points[i]
            print(f"  {f:6.0f}  {db:+5.1f}   " + "      ".join(f"{v[i][1]:+5.1f}" for v in variants))
        p, error = fit(points, kinds, start)
        print(f"  ajuste: ganho {p[0]:+.2f} dB, erro {error:.2f} dB")
        for i, kind in enumerate(kinds):
            print(f"    {kind}: {p[1+3*i]:.0f} Hz, Q {p[2+3*i]:.2f}, {p[3+3*i]:+.2f} dB")


if __name__ == "__main__":
    main()
