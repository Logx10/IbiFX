// Contas do desenho da faixa, sem tela: o trecho visível, os picos por pixel
// e a batida mais próxima. As posições são segundos da faixa como ela está
// tocando (já na velocidade escolhida).
export type View = { start: number; end: number };
export type BeatGrid = { bpm: number; first: number };

// Menos que isto na tela inteira não ajuda a marcar nada.
export const minimumView = 1;

export function clampView(view: View, length: number): View {
  const span = Math.min(Math.max(view.end - view.start, Math.min(minimumView, length)), length);
  const start = Math.min(Math.max(view.start, 0), length - span);
  return { start, end: start + span };
}

// Aproxima (factor < 1) ou afasta, mantendo parado o ponto `around`.
export function zoomView(view: View, factor: number, around: number, length: number): View {
  const span = Math.min(Math.max((view.end - view.start) * factor, Math.min(minimumView, length)), length);
  const place = (around - view.start) / (view.end - view.start);
  return clampView({ start: around - place * span, end: around + (1 - place) * span }, length);
}

// Durante a reprodução, a tela vira a página quando o cursor sai dela.
export function followView(view: View, position: number, length: number): View {
  if (position >= view.start && position <= view.end) return view;
  const span = view.end - view.start;
  return clampView({ start: position, end: position + span }, length);
}

// Um pico (0 a 1) por coluna. `peaks` cobre a faixa inteira por igual.
export function columnPeaks(peaks: number[], view: View, length: number, columns: number): number[] {
  if (!peaks.length || length <= 0 || columns <= 0) return [];
  const scale = peaks.length / length;
  return Array.from({ length: columns }, (_, column) => {
    const from = Math.floor((view.start + ((view.end - view.start) * column) / columns) * scale);
    const to = Math.max(from + 1, Math.ceil((view.start + ((view.end - view.start) * (column + 1)) / columns) * scale));
    let peak = 0;
    for (let i = Math.max(from, 0); i < Math.min(to, peaks.length); i++) peak = Math.max(peak, peaks[i]);
    return peak / 255;
  });
}

// Uma borda do pedaço puxada até `to`, sem passar da outra borda nem dos
// limites (o que foi gravado ou o pedaço vizinho).
export function trimPiece(piece: { from: number; to: number; start: number; end: number }, edge: 'start' | 'end', to: number) {
  const minimum = 0.02;
  return edge === 'start'
    ? { start: Math.min(Math.max(to, piece.from), piece.end - minimum), end: piece.end }
    : { start: piece.start, end: Math.max(Math.min(to, piece.to), piece.start + minimum) };
}

export function snapToBeat(seconds: number, grid: BeatGrid | null, length: number): number {
  if (!grid) return Math.min(Math.max(seconds, 0), length);
  const beat = 60 / grid.bpm;
  let snapped = grid.first + Math.round((seconds - grid.first) / beat) * beat;
  if (snapped < 0) snapped += beat;
  if (snapped > length) snapped -= beat;
  return Math.min(Math.max(snapped, 0), length);
}

// Batidas visíveis; vazio se ficariam a menos de `minimumGap` pixels.
export function visibleBeats(grid: BeatGrid | null, view: View, columns: number, minimumGap = 14): { at: number; bar: boolean }[] {
  if (!grid) return [];
  const beat = 60 / grid.bpm;
  const pixels = (columns * beat) / (view.end - view.start);
  const step = pixels >= minimumGap ? 1 : pixels * 4 >= minimumGap ? 4 : 0;
  if (!step) return [];
  const beats = [];
  for (let n = Math.ceil((view.start - grid.first) / beat); grid.first + n * beat <= view.end; n++)
    if (n % step === 0) beats.push({ at: grid.first + n * beat, bar: n % 4 === 0 });
  return beats;
}

// Trecho arrastado, na ordem certa e preso às batidas. null se for curto
// demais para ser um trecho.
export function dragRange(from: number, to: number, grid: BeatGrid | null, length: number): { start: number; end: number } | null {
  const start = snapToBeat(Math.min(from, to), grid, length), end = snapToBeat(Math.max(from, to), grid, length);
  return end - start >= 0.1 ? { start, end } : null;
}
