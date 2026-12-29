import { useEffect, useRef, useState, type PointerEvent, type RefObject } from 'react';
import type { GuitarPiece, GuitarState, ToolCommand } from './contract';
import { columnPeaks, snapToBeat, trimPiece, type BeatGrid, type View } from './waveView';

const edgeGrab = 8;

type Drag = { id: number; edge: 'start' | 'end'; to: number };

// A guitarra gravada, embaixo da música e na mesma escala. Cada pedaço vem de
// uma tomada: clicar escolhe o pedaço e leva o cursor, puxar uma borda apara.
export function GuitarLane({ guitar, peaks, speed, position, view, width, height, beats, length, selected, onSelect, headRef, run }: {
  guitar: GuitarState; peaks: ReadonlyMap<number, number[]>; speed: number; position: number; view: View; width: number; height: number;
  beats: BeatGrid | null; length: number; selected: number | null; onSelect: (piece: number | null) => void;
  headRef: RefObject<HTMLSpanElement | null>; run: (command: ToolCommand) => Promise<unknown>;
}) {
  const canvas = useRef<HTMLCanvasElement>(null);
  const [drag, setDrag] = useState<Drag | null>(null);
  // Feita em outra velocidade, a guitarra não tem lugar nesta escala.
  const fits = Math.abs(guitar.speed - speed) < 1e-6;
  const limits = (piece: GuitarPiece) => {
    const at = guitar.pieces.findIndex((entry) => entry.id === piece.id);
    const take = guitar.takes.find((entry) => entry.id === piece.take);
    return { from: Math.max(take?.from ?? 0, guitar.pieces[at - 1]?.end ?? 0), to: Math.min(take?.to ?? length, guitar.pieces[at + 1]?.start ?? length) };
  };
  const pieces = !fits || guitar.recording ? []
    : guitar.pieces.map((piece) => drag?.id === piece.id ? { ...piece, ...trimPiece({ ...piece, ...limits(piece) }, drag.edge, drag.to) } : piece);
  const span = Math.max(view.end - view.start, 1e-6);
  const toX = (seconds: number) => ((seconds - view.start) / span) * width;
  // O estado chega de novo a cada 250 ms; o desenho só se refaz se mudou.
  const drawn = JSON.stringify([pieces, guitar.takes.map((take) => [take.id, take.from, take.to])]);

  useEffect(() => {
    const element = canvas.current, context = element?.getContext('2d');
    if (!element || !context || !width || !height) return;
    const ratio = window.devicePixelRatio || 1;
    element.width = Math.round(width * ratio);
    element.height = Math.round(height * ratio);
    context.scale(ratio, ratio);
    const [shown, takes] = JSON.parse(drawn) as [GuitarPiece[], [number, number, number][]];
    // A guitarra seca é baixa: o desenho usa a altura toda.
    const loudest = Math.max(1, ...shown.map((piece) => (peaks.get(piece.take) ?? []).reduce((most, peak) => Math.max(most, peak), 0))) / 255;
    const perPixel = (view.end - view.start) / width;
    context.fillStyle = '#8fb3a5';
    for (const piece of shown) {
      const take = takes.find(([id]) => id === piece.take);
      if (!take) continue;
      const [, from, to] = take;
      const first = Math.max(0, Math.floor((piece.start - view.start) / perPixel)), last = Math.min(width, Math.ceil((piece.end - view.start) / perPixel));
      if (last <= first) continue;
      columnPeaks(peaks.get(piece.take) ?? [], { start: view.start + first * perPixel - from, end: view.start + last * perPixel - from }, to - from, last - first)
        .forEach((peak, x) => {
          const bar = Math.max(1, (peak / loudest) * (height - 8));
          context.fillRect(first + x, (height - bar) / 2, 1, bar);
        });
    }
  }, [peaks, view, width, height, drawn]);

  const seconds = (event: PointerEvent<HTMLDivElement>) => {
    const box = event.currentTarget.getBoundingClientRect();
    return Math.min(Math.max(view.start + ((event.clientX - box.left) / box.width) * span, 0), length);
  };
  function edgeAt(event: PointerEvent<HTMLDivElement>): { piece: GuitarPiece; edge: 'start' | 'end' } | null {
    const x = event.clientX - event.currentTarget.getBoundingClientRect().left, at = seconds(event);
    // Num corte, as duas bordas estão no mesmo ponto: vale a do pedaço sob o mouse.
    const near = pieces.flatMap((piece) => (['start', 'end'] as const).map((edge) => ({ piece, edge, far: Math.abs(x - toX(piece[edge])), inside: at >= piece.start && at < piece.end })))
      .filter(({ far }) => far <= edgeGrab).sort((a, b) => Number(b.inside) - Number(a.inside) || a.far - b.far);
    return near[0] ?? null;
  }
  const aim = (event: PointerEvent<HTMLDivElement>) => snapToBeat(seconds(event), beats, length);

  function down(event: PointerEvent<HTMLDivElement>) {
    if (!length || event.button !== 0 || guitar.recording) return;
    const edge = edgeAt(event);
    if (edge) {
      event.currentTarget.setPointerCapture(event.pointerId);
      setDrag({ id: edge.piece.id, edge: edge.edge, to: edge.piece[edge.edge] });
      onSelect(edge.piece.id);
      return;
    }
    const at = seconds(event);
    onSelect(pieces.find((piece) => at >= piece.start && at < piece.end)?.id ?? null);
    void run({ action: 'seek', seconds: at });
  }
  function move(event: PointerEvent<HTMLDivElement>) {
    if (drag) setDrag({ ...drag, to: aim(event) });
    else event.currentTarget.style.cursor = edgeAt(event) ? 'ew-resize' : '';
  }
  async function up(event: PointerEvent<HTMLDivElement>) {
    if (!drag) return;
    const piece = guitar.pieces.find((entry) => entry.id === drag.id);
    // Só um clique na borda não muda nada.
    if (piece && drag.to !== piece[drag.edge])
      await run({ action: 'guitar', command: 'trim', piece: piece.id, ...trimPiece({ ...piece, ...limits(piece) }, drag.edge, aim(event)) });
    setDrag(null);
  }

  return <div className="practice-timeline practice-guitar-lane" aria-label="Guitarra gravada" data-muted={!guitar.listen}
    title={pieces.length ? 'Clique num pedaço para escolher; puxe as bordas para aparar. O arquivo original não muda.' : undefined}
    onPointerDown={down} onPointerMove={move} onPointerUp={(event) => void up(event)} onPointerCancel={() => setDrag(null)}>
    <canvas ref={canvas} aria-hidden="true" />
    {pieces.filter((piece) => piece.end > view.start && piece.start < view.end).map((piece) => <span key={piece.id} className="practice-piece"
      data-selected={piece.id === selected} style={{ left: toX(piece.start), width: Math.max(toX(piece.end) - toX(piece.start), 2) }}>
      <i>{piece.take}</i></span>)}
    {guitar.recording && <span className="practice-taking"
      style={{ left: toX(Math.min(guitar.from, position)), width: Math.max(toX(position) - toX(Math.min(guitar.from, position)), 2) }} />}
    {!pieces.length && !guitar.recording && <span className="practice-lane-hint">{guitar.pieces.length
      ? `A guitarra foi gravada a ${Math.round(guitar.speed * 100)}%.`
      : guitar.takes.length ? 'Clique no número de uma tomada para ela entrar aqui.' : 'A sua guitarra aparece aqui depois de gravar.'}</span>}
    <span ref={headRef} className="practice-head" />
  </div>;
}
