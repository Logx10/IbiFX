"""Cria as IRs de fábrica do IbiFX por cálculo, sem áudio de terceiros.

Execute na raiz do projeto: python3 tools/generate_factory_irs.py

Brit 4x12 e Open 1x12 são filtros simples e ficam como estão, porque presets
salvos apontam para elas. As outras seis simulam uma caixa: ver CabinetModel e
docs/caixas-de-fabrica.md.
"""

import cmath
from dataclasses import dataclass
import math
from pathlib import Path
import random
import struct
import wave


SAMPLE_RATE = 48_000
TAPS = 512
OUTPUT = Path("irs/Factory")


def impulse_response(high_pass_hz: float, low_pass_hz: tuple[float, float]) -> list[float]:
    dt = 1.0 / SAMPLE_RATE
    rc = 1.0 / (2.0 * math.pi * high_pass_hz)
    high_pass_alpha = rc / (rc + dt)
    low_pass_alpha = [1.0 - math.exp(-2.0 * math.pi * hz * dt) for hz in low_pass_hz]

    previous_input = 0.0
    high_pass_state = 0.0
    low_pass_states = [0.0, 0.0]
    taps = []

    for n in range(TAPS):
        sample = 1.0 if n == 0 else 0.0
        high_pass_state = high_pass_alpha * (high_pass_state + sample - previous_input)
        previous_input = sample
        filtered = high_pass_state
        for stage, alpha in enumerate(low_pass_alpha):
            low_pass_states[stage] += alpha * (filtered - low_pass_states[stage])
            filtered = low_pass_states[stage]
        taps.append(filtered)

    # O cabinet não deve alterar arbitrariamente o nível de referência em 1 kHz.
    response_at_1k = sum(
        tap * cmath.exp(-2j * math.pi * 1000.0 * n / SAMPLE_RATE)
        for n, tap in enumerate(taps)
    )
    return [tap / abs(response_at_1k) for tap in taps]


def write_ir(name: str, high_pass_hz: float, low_pass_hz: tuple[float, float]) -> None:
    taps = impulse_response(high_pass_hz, low_pass_hz)
    with wave.open(str(OUTPUT / name), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(SAMPLE_RATE)
        wav.writeframes(b"".join(struct.pack("<h", round(max(-1.0, min(1.0, x)) * 32767)) for x in taps))


SOUND_SPEED = 343.0
MODEL_TAPS = 2048  # 43 ms: a caixa e o começo da sala


@dataclass(frozen=True)
class CabinetModel:
    """Uma caixa com um microfone dinâmico perto de um dos falantes.

    Medidas em metros, frequências em Hz e ganhos em dB. Os valores são
    escolhas do projeto para cada tipo de caixa, mantidas na faixa medida em
    docs/caixas-de-fabrica.md. Nenhum copia uma captura.
    """

    name: str
    seed: int                 # sorteia as quebras finas do cone
    size: tuple[float, float, float]             # largura, altura, profundidade
    speakers: tuple[tuple[float, float], ...]    # centro de cada falante; o primeiro tem o microfone
    open_back: bool
    resonance: tuple[float, float]               # falante na caixa: frequência e Q
    bands: tuple[tuple[float, float, float], ...]  # corpo, cava e presença: frequência, ganho e Q
    top: tuple[float, float]                     # onde o cone para de responder: frequência e Q
    breakup: float                               # tamanho das quebras finas
    proximity: float = 3.0                       # grave a mais do microfone de perto
    mic_distance: float = 0.06


FOUR_TWELVES = ((-0.17, 0.17), (0.17, 0.17), (-0.17, -0.17), (0.17, -0.17))
FOUR_TENS = ((-0.14, 0.14), (0.14, 0.14), (-0.14, -0.14), (0.14, -0.14))

MODELS = (
    # Fechada, falantes de 25 W: corpo cheio, médio presente e topo macio.
    CabinetModel("Brit 4x12 Closed", 11, (0.76, 0.75, 0.35), FOUR_TWELVES, False, (108.0, 1.25),
                 ((220.0, 2.5, 0.9), (720.0, 1.5, 1.4), (1300.0, -5.0, 1.5), (2500.0, 3.5, 1.4)), (4100.0, 0.85), 3.0),
    # Fechada e maior, falantes de 60 W: grave fundo, médio cavado e presença forte.
    CabinetModel("V30 4x12", 29, (0.78, 0.76, 0.36), FOUR_TWELVES, False, (82.0, 1.1),
                 ((490.0, 2.0, 1.6), (1200.0, -5.5, 1.1), (2300.0, 3.0, 1.4), (3300.0, -3.5, 1.4)),
                 (4900.0, 0.95), 3.4, 3.0),
    # Fechada e compacta, dois falantes: grave curto, médio para a frente e topo discreto.
    CabinetModel("Studio 2x12", 37, (0.72, 0.50, 0.30), ((-0.16, -0.04), (0.16, -0.04)), False, (118.0, 1.15),
                 ((420.0, 3.0, 0.8), (1350.0, -5.5, 1.3), (2300.0, 1.5, 1.2), (4200.0, -3.0, 1.2)), (4300.0, 0.75), 2.4, 1.5),
    # Aberta, um falante de ímã cerâmico: grave solto, médio cavado e agudo aberto.
    CabinetModel("Open 1x12 American", 41, (0.58, 0.48, 0.27), ((0.0, 0.0),), True, (92.0, 1.1),
                 ((170.0, 3.0, 0.9), (520.0, 2.0, 1.6), (780.0, -3.0, 1.0), (1400.0, -4.5, 1.2), (3300.0, 3.0, 1.2)), (4900.0, 0.85), 2.8),
    # Aberta, dois falantes de alnico: grave leve e agudo aberto.
    CabinetModel("Chime 2x12", 53, (0.70, 0.52, 0.26), ((-0.16, 0.0), (0.16, 0.0)), True, (105.0, 0.8),
                 ((330.0, 2.0, 0.8), (620.0, 4.0, 2.0), (1200.0, -6.0, 1.3), (2200.0, 4.5, 1.8), (3900.0, 1.0, 2.0)), (5400.0, 0.85), 3.0, 2.2),
    # Aberta, quatro falantes de 10 polegadas: médio-grave cheio e topo escuro.
    CabinetModel("Tweed 4x10", 67, (0.60, 0.58, 0.27), FOUR_TENS, True, (108.0, 1.1),
                 ((300.0, 1.5, 0.9), (560.0, 5.0, 1.4), (1300.0, -6.5, 1.4), (2300.0, -1.5, 1.0)), (3800.0, 0.8), 3.0, 2.5),
)


def biquad(kind: str, hz: float, q: float, db: float = 0.0) -> tuple[float, ...]:
    w = 2.0 * math.pi * hz / SAMPLE_RATE
    c, alpha, a = math.cos(w), math.sin(w) / (2.0 * q), 10.0 ** (db / 40.0)
    if kind == "bell":
        b, d = (1 + alpha * a, -2 * c, 1 - alpha * a), (1 + alpha / a, -2 * c, 1 - alpha / a)
    elif kind == "high_pass":
        b, d = ((1 + c) / 2, -(1 + c), (1 + c) / 2), (1 + alpha, -2 * c, 1 - alpha)
    elif kind == "low_pass":
        b, d = ((1 - c) / 2, 1 - c, (1 - c) / 2), (1 + alpha, -2 * c, 1 - alpha)
    else:  # low_shelf
        r = 2.0 * math.sqrt(a) * alpha
        b = (a * ((a + 1) - (a - 1) * c + r), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - r))
        d = ((a + 1) + (a - 1) * c + r, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - r)
    return tuple(x / d[0] for x in (*b, *d[1:]))


def apply(samples: list[float], *sections: tuple[float, ...]) -> list[float]:
    for b0, b1, b2, a1, a2 in sections:
        z1 = z2 = 0.0
        out = []
        for x in samples:
            y = b0 * x + z1
            z1, z2 = b1 * x - a1 * y + z2, b2 * x - a2 * y
            out.append(y)
        samples = out
    return samples


def add_path(total: list[float], samples: list[float], seconds: float, db: float, sign: float = 1.0) -> None:
    """Soma uma cópia atrasada, com interpolação linear entre amostras."""
    gain = sign * 10.0 ** (db / 20.0)
    whole, part = divmod(seconds * SAMPLE_RATE, 1.0)
    for n, x in enumerate(samples):
        index = n + int(whole)
        if index + 1 >= len(total):
            break
        total[index] += gain * (1.0 - part) * x
        total[index + 1] += gain * part * x


def simulate(model: CabinetModel) -> list[float]:
    chance = random.Random(model.seed)
    impulse = [1.0] + [0.0] * (MODEL_TAPS - 1)

    # O falante na caixa, com as quebras do cone: modos estreitos que cada
    # modelo tem em lugares próprios.
    sections = [biquad("high_pass", *model.resonance), biquad("low_shelf", 180.0, 0.7, model.proximity)]
    sections += [biquad("bell", hz, q, db) for hz, db, q in model.bands]
    for step in range(15):
        hz = 380.0 * 2.0 ** (step * 0.26 + chance.uniform(-0.1, 0.1))
        sections.append(biquad("bell", hz, chance.uniform(6.0, 12.0), model.breakup * chance.choice((-1, 1)) * chance.uniform(0.5, 1.3)))
    sections += [biquad("low_pass", model.top[0], model.top[1]), biquad("low_pass", model.top[0] * 1.12, 0.6),
                 biquad("low_pass", model.top[0] * 2.6, 0.6)]
    cone = apply(impulse, *sections)

    total = list(cone)
    mic_x, mic_y = model.speakers[0]
    near = model.mic_distance
    # Os outros falantes chegam depois, mais fracos e sem agudo, porque o
    # microfone está fora do eixo deles.
    side = apply(cone, biquad("low_pass", 1900.0, 0.6))
    for x, y in model.speakers[1:]:
        away = math.sqrt((x - mic_x) ** 2 + (y - mic_y) ** 2 + near ** 2)
        add_path(total, side, (away - near) / SOUND_SPEED, 20.0 * math.log10(near / away) - 2.0)

    width, height, depth = model.size
    if model.open_back:
        # O som de trás dá a volta pela lateral com a polaridade trocada:
        # cancela parte do grave e risca o médio.
        rear = apply(cone, biquad("low_pass", 900.0, 0.6))
        for edge in (width / 2 - mic_x, width / 2 + mic_x, height / 2 - mic_y, height / 2 + mic_y):
            add_path(total, rear, (2.0 * depth * 0.6 + edge) / SOUND_SPEED, -17.0, -1.0)
        add_path(total, apply(cone, biquad("low_pass", 2500.0, 0.6)), 2.0 * 0.9 / SOUND_SPEED, -21.0, -1.0)  # parede atrás
    else:
        # O som de trás bate no fundo da caixa e volta através do cone.
        inside = apply(cone, biquad("low_pass", 1100.0, 0.6))
        for bounce in (1, 2, 3):
            add_path(total, inside, bounce * 2.0 * depth / SOUND_SPEED, -11.0 - 6.0 * bounce, -1.0 if bounce % 2 else 1.0)
        add_path(total, inside, 2.0 * height / SOUND_SPEED * 0.5, -19.0)

    # Quina da frente, chão e um resto curto de sala.
    front = apply(cone, biquad("low_pass", 3500.0, 0.6))
    for edge in (width / 2 - abs(mic_x), height / 2 - abs(mic_y)):
        add_path(total, front, (math.hypot(edge, near) - near + edge) / SOUND_SPEED, -22.0, -1.0)
    add_path(total, front, 2.0 * (height / 2 + mic_y + 0.1) / SOUND_SPEED, -23.0)
    room = apply([chance.gauss(0.0, 1.0) if n > 190 else 0.0 for n in range(MODEL_TAPS)],
                 *sections[:2], biquad("low_pass", 2600.0, 0.6))
    energy = math.sqrt(sum(x * x for x in total))
    loudest = math.sqrt(sum(x * x for x in room))
    for n, x in enumerate(room):
        total[n] += 0.03 * energy / loudest * x * math.exp(-n / (0.012 * SAMPLE_RATE)) * 3.0

    # Termina em zero, sem corte.
    fade = MODEL_TAPS // 4
    for n in range(fade):
        total[MODEL_TAPS - fade + n] *= 0.5 * (1.0 + math.cos(math.pi * (n + 1) / fade))
    peak = max(abs(x) for x in total)
    return [0.9 * x / peak for x in total]


def write_model(model: CabinetModel) -> None:
    with wave.open(str(OUTPUT / f"{model.name}.wav"), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(3)
        wav.setframerate(SAMPLE_RATE)
        wav.writeframes(b"".join(struct.pack("<i", round(x * 8388607))[:3] for x in simulate(model)))


def main() -> None:
    OUTPUT.mkdir(parents=True, exist_ok=True)
    write_ir("Open 1x12.wav", 70.0, (5500.0, 8000.0))
    write_ir("Brit 4x12.wav", 90.0, (4200.0, 6500.0))
    for model in MODELS:
        write_model(model)


if __name__ == "__main__":
    main()
