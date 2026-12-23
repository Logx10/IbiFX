// Resposta do Studio EQ calculada na tela, com as mesmas fórmulas do motor
// (src/StudioEQ.cpp: biquads do Audio EQ Cookbook de Robert Bristow-Johnson).
// O gráfico desenha a curva sem perguntar nada ao áudio.

export type EqValues = Record<string, number>;
type Shape = 'lowPass' | 'highPass' | 'peak' | 'lowShelf' | 'highShelf';
type Coefficients = [number, number, number, number, number];

const butterworthQ = Math.SQRT1_2;

export const studioEqDefaults: EqValues = {
  lowCut: 20, lowFreq: 100, lowGain: 0, lowMidFreq: 300, lowMidGain: 0, lowMidQ: 1,
  midFreq: 1200, midGain: 0, midQ: 1, highMidFreq: 3500, highMidGain: 0, highMidQ: 1,
  highFreq: 8000, highGain: 0, highCut: 20000, level: 0,
};

function cookbook(shape: Shape, frequency: number, q: number, gainDb: number, sampleRate: number): Coefficients {
  const f = Math.min(Math.max(frequency, 1), sampleRate * 0.49);
  const w0 = 2 * Math.PI * f / sampleRate;
  const sw = Math.sin(w0), cw = Math.cos(w0);
  const alpha = sw / (2 * Math.min(Math.max(q, 0.025), 100));
  const a = 10 ** (Math.min(Math.max(gainDb, -48), 48) / 40);
  let b0: number, b1: number, b2: number, a0: number, a1: number, a2: number;
  if (shape === 'lowPass') {
    b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
  } else if (shape === 'highPass') {
    b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
  } else if (shape === 'peak') {
    b0 = 1 + alpha * a; b1 = -2 * cw; b2 = 1 - alpha * a; a0 = 1 + alpha / a; a1 = -2 * cw; a2 = 1 - alpha / a;
  } else {
    const s = 2 * Math.sqrt(a) * alpha;
    const sign = shape === 'lowShelf' ? 1 : -1;
    b0 = a * ((a + 1) - sign * (a - 1) * cw + s);
    b1 = sign * 2 * a * ((a - 1) - sign * (a + 1) * cw);
    b2 = a * ((a + 1) - sign * (a - 1) * cw - s);
    a0 = (a + 1) + sign * (a - 1) * cw + s;
    a1 = -sign * 2 * ((a - 1) + sign * (a + 1) * cw);
    a2 = (a + 1) + sign * (a - 1) * cw - s;
  }
  return [b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0];
}

function magnitudeDb([b0, b1, b2, a1, a2]: Coefficients, frequency: number, sampleRate: number) {
  const w = 2 * Math.PI * frequency / sampleRate;
  const c1 = Math.cos(w), s1 = -Math.sin(w), c2 = Math.cos(2 * w), s2 = -Math.sin(2 * w);
  const nr = b0 + b1 * c1 + b2 * c2, ni = b1 * s1 + b2 * s2;
  const dr = 1 + a1 * c1 + a2 * c2, di = a1 * s1 + a2 * s2;
  return 10 * Math.log10(Math.max((nr * nr + ni * ni) / (dr * dr + di * di), 1e-30));
}

// As seções ativas, como em StudioEQ::design: cortes nas pontas e bandas em
// 0 dB ficam de fora.
function sections(v: EqValues, sampleRate: number) {
  const value = (key: string) => v[key] ?? studioEqDefaults[key];
  const list: Coefficients[] = [];
  if (value('lowCut') > 20.5) list.push(cookbook('highPass', value('lowCut'), butterworthQ, 0, sampleRate));
  if (Math.abs(value('lowGain')) > 1e-3) list.push(cookbook('lowShelf', value('lowFreq'), butterworthQ, value('lowGain'), sampleRate));
  for (const band of ['lowMid', 'mid', 'highMid'])
    if (Math.abs(value(`${band}Gain`)) > 1e-3)
      list.push(cookbook('peak', value(`${band}Freq`), value(`${band}Q`), value(`${band}Gain`), sampleRate));
  if (Math.abs(value('highGain')) > 1e-3) list.push(cookbook('highShelf', value('highFreq'), butterworthQ, value('highGain'), sampleRate));
  if (value('highCut') < 19999 && value('highCut') < sampleRate * 0.49)
    list.push(cookbook('lowPass', value('highCut'), butterworthQ, 0, sampleRate));
  return list;
}

// Resposta em dB, com o Level, em cada frequência pedida.
export function studioEqResponse(values: EqValues, frequencies: number[], sampleRate = 48000) {
  const list = sections(values, sampleRate);
  const level = values.level ?? 0;
  return frequencies.map((frequency) => frequency >= sampleRate / 2 ? level
    : list.reduce((sum, section) => sum + magnitudeDb(section, frequency, sampleRate), level));
}
