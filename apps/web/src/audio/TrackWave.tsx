import { useEffect, useImperativeHandle, useRef, useState, type PointerEvent, type Ref } from 'react';
import type { PracticeState, ToolCommand, Wave } from './contract';
import { GuitarLane } from './GuitarLane';
import { clock } from './useStudio';
import { clampView, columnPeaks, dragRange, followView, snapToBeat, visibleBeats, zoomView, type BeatGrid, type View } from './waveView';
import { useElementSize } from '../useElementSize';

type Drag = { kind: 'select'; from: number; to: number; x: number; moved: boolean } | { kind: 'start' | 'end'; fixed: number; to: number };

// O zoom, para as teclas da Prática.
export type ZoomControl = { zoom: (factor: number) => void; toggleFit: () => void };

const edgeGrab = 7;
// Altura da pista da guitarra, a mesma do styles.css.
const guitarHeight = 46;
const clickSlack = 4;

// A faixa desenhada: clicar vai até o ponto, arrastar marca o trecho e as
// bordas do trecho podem ser puxadas. A roda do mouse aproxima.
export function TrackWave({ practice, wave, takePeaks, snap, markA, selected, onSelect, zoomRef, run }: {
  practice: PracticeState; wave: Wave; takePeaks: ReadonlyMap<number, number[]>; snap: boolean; markA: number | null;
  selected: number | null; onSelect: (piece: number | null) => void; zoomRef: Ref<ZoomControl>; run: (command: ToolCommand) => Promise<unknown>;
}) {
  const { track, loop, position, playing } = practice;
  const length = track?.seconds ?? 0;
  const [frame, size] = useElementSize<HTMLDivElement>();
  const whole = useRef<HTMLDivElement>(null);
  const canvas = useRef<HTMLCanvasElement>(null);
  const head = useRef<HTMLSpanElement>(null);
  const laneHead = useRef<HTMLSpanElement>(null);
  const [view, setView] = useState<View>({ start: 0, end: length });
  const [drag, setDrag] = useState<Drag | null>(null);
  const width = Math.floor(size.width);
  const recording = practice.guitar?.recording ?? false;

  // Outra faixa mostra tudo; outra velocidade mantém o mesmo pedaço da música.
  const shown = useRef({ id: track?.id, length });
  useEffect(() => {
    const before = shown.current;
    shown.current = { id: track?.id, length };
    if (before.id !== track?.id || !before.length) setView({ start: 0, end: length });
    else if (before.length !== length)
      setView((now) => clampView({ start: (now.start * length) / before.length, end: (now.end * length) / before.length }, length));
  }, [track?.id, length]);

  const span = Math.max(view.end - view.start, 1e-6);
  const toX = (seconds: number) => ((seconds - view.start) / span) * width;
  const grid: BeatGrid | null = track?.tempo?.steady && practice.bpm > 0 ? { bpm: practice.bpm, first: practice.firstBeat ?? 0 } : null;
  const gridBpm = grid?.bpm ?? 0, gridFirst = grid?.first ?? 0;

  useEffect(() => {
    const element = canvas.current;
    const context = element?.getContext('2d');
    if (!element || !context || !width) return;
    const ratio = window.devicePixelRatio || 1, height = size.height;
    element.width = Math.round(width * ratio);
    element.height = Math.round(height * ratio);
    context.scale(ratio, ratio);
    // Pico por trás, nível médio na frente e as batidas por cima dos dois.
    for (const [values, color] of [[wave.peaks, '#5f553f'], [wave.levels, '#c7b08a']] as const) {
      context.fillStyle = color;
      columnPeaks(values, view, length, width).forEach((level, x) => {
        const bar = Math.max(1, level * (height - 6));
        context.fillRect(x, (height - bar) / 2, 1, bar);
      });
    }
    for (const { at, bar } of visibleBeats(gridBpm ? { bpm: gridBpm, first: gridFirst } : null, view, width)) {
      context.fillStyle = bar ? '#f0eadaa0' : '#f0eada3c';
      context.fillRect(Math.round(((at - view.start) / (view.end - view.start)) * width), 0, 1, height);
    }
  }, [wave, view, length, width, size.height, gridBpm, gridFirst]);

  // O motor informa a posição quatro vezes por segundo; entre uma e outra o
  // cursor anda sozinho.
  useEffect(() => {
    const read = performance.now();
    const counting = (practice.countIn?.left ?? 0) > 0;
    let request = 0;
    const draw = () => {
      let now = position;
      if (playing && !counting) now += Math.min((performance.now() - read) / 1000, 0.5);
      if (loop.enabled && loop.end > loop.start && position < loop.end && now >= loop.end) now = loop.start + (now - loop.end);
      now = Math.min(now, length);
      const x = ((now - view.start) / (view.end - view.start)) * width;
      for (const element of [head.current, laneHead.current]) {
        if (!element) continue;
        element.style.transform = `translateX(${x}px)`;
        element.hidden = x < 0 || x > width;
      }
      if (playing && !counting) request = requestAnimationFrame(draw);
    };
    draw();
    return () => cancelAnimationFrame(request);
  }, [position, playing, practice.countIn?.left, loop.enabled, loop.start, loop.end, view, width, length]);

  const dragging = drag !== null;
  useEffect(() => {
    if (playing && !dragging) setView((now) => (now.end - now.start < length ? followView(now, position, length) : now));
  }, [position, playing, dragging, length]);

  // React registra a roda como passiva; para não rolar a página, o ouvinte
  // precisa ser posto à mão.
  useEffect(() => {
    const element = whole.current;
    if (!element || !length) return;
    const wheel = (event: WheelEvent) => {
      event.preventDefault();
      const box = frame.current?.getBoundingClientRect();
      if (!box) return;
      setView((now) => {
        const seconds = now.end - now.start;
        if (Math.abs(event.deltaX) > Math.abs(event.deltaY) || event.shiftKey) {
          const shift = ((event.deltaX || event.deltaY) / box.width) * seconds;
          return clampView({ start: now.start + shift, end: now.end + shift }, length);
        }
        const around = now.start + ((event.clientX - box.left) / box.width) * seconds;
        return zoomView(now, Math.exp(Math.max(-60, Math.min(60, event.deltaY)) * 0.008), around, length);
      });
    };
    element.addEventListener('wheel', wheel, { passive: false });
    return () => element.removeEventListener('wheel', wheel);
  }, [frame, length]);

  const seconds = (event: PointerEvent<HTMLDivElement>) => {
    const box = event.currentTarget.getBoundingClientRect();
    return Math.min(Math.max(view.start + ((event.clientX - box.left) / box.width) * span, 0), length);
  };
  const beats = snap ? grid : null;
  const hasLoop = loop.end > loop.start && length > 0;

  function edgeAt(event: PointerEvent<HTMLDivElement>): 'start' | 'end' | null {
    if (!hasLoop) return null;
    const x = event.clientX - event.currentTarget.getBoundingClientRect().left;
    const toStart = Math.abs(x - toX(loop.start)), toEnd = Math.abs(x - toX(loop.end));
    if (Math.min(toStart, toEnd) > edgeGrab) return null;
    return toStart < toEnd ? 'start' : 'end';
  }
  function down(event: PointerEvent<HTMLDivElement>) {
    if (!length || event.button !== 0 || recording) return;
    event.currentTarget.setPointerCapture(event.pointerId);
    const at = seconds(event), edge = edgeAt(event);
    setDrag(edge ? { kind: edge, fixed: edge === 'start' ? loop.end : loop.start, to: edge === 'start' ? loop.start : loop.end }
      : { kind: 'select', from: at, to: at, x: event.clientX, moved: false });
  }
  function move(event: PointerEvent<HTMLDivElement>) {
    if (!drag) {
      event.currentTarget.style.cursor = edgeAt(event) ? 'ew-resize' : '';
      return;
    }
    const to = seconds(event);
    setDrag(drag.kind === 'select' ? { ...drag, to, moved: drag.moved || Math.abs(event.clientX - drag.x) > clickSlack } : { ...drag, to });
  }
  function up(event: PointerEvent<HTMLDivElement>) {
    if (!drag) return;
    setDrag(null);
    const to = seconds(event);
    if (drag.kind === 'select' && !drag.moved) {
      void run({ action: 'seek', seconds: to });
      return;
    }
    const range = dragRange(drag.kind === 'select' ? drag.from : drag.fixed, to, beats, length);
    if (!range) return;
    void run({ action: 'loop', ...range, enabled: true });
    // Um trecho novo toca do começo; puxar uma borda não tira do lugar.
    if (drag.kind === 'select') void run({ action: 'seek', seconds: range.start });
  }

  const preview = drag && (drag.kind !== 'select' || drag.moved)
    ? dragRange(drag.kind === 'select' ? drag.from : drag.fixed, drag.to, beats, length) : null;
  const range = preview ?? (hasLoop ? loop : null);
  const zoomed = length > 0 && span < length * 0.999;
  const zoom = (factor: number) => setView((now) =>
    zoomView(now, factor, position >= now.start && position <= now.end ? position : (now.start + now.end) / 2, length));

  const margin = (loop.end - loop.start) * 0.1;
  const around = clampView({ start: loop.start - margin, end: loop.end + margin }, length);
  useImperativeHandle(zoomRef, () => ({
    zoom,
    toggleFit: () => setView((now) => hasLoop && (now.start !== around.start || now.end !== around.end) ? around : { start: 0, end: length }),
  }));

  return <div ref={whole} className="practice-wave">
    <div ref={frame} className="practice-timeline" role="slider" aria-label="Posição na faixa" aria-valuemin={0} aria-valuemax={Math.round(length)}
      aria-valuenow={Math.round(position)} aria-valuetext={clock(position)} tabIndex={track ? 0 : -1} data-empty={!track}
      title={track ? 'Clique para ir até o ponto; arraste para marcar um trecho; use a roda para aproximar' : undefined}
      onPointerDown={down} onPointerMove={move} onPointerUp={up} onPointerCancel={() => setDrag(null)}>
      <canvas ref={canvas} aria-hidden="true" />
      {range && <span className="practice-loop" data-enabled={preview ? true : loop.enabled}
        style={{ left: toX(range.start), width: Math.max(toX(range.end) - toX(range.start), 2) }} />}
      {markA !== null && !range && <span className="practice-mark" style={{ left: toX(snapToBeat(markA, null, length)) }}>A</span>}
      <span ref={head} className="practice-head" />
    </div>
    {practice.guitar && length > 0 && <GuitarLane guitar={practice.guitar} peaks={takePeaks} speed={practice.speed} position={position}
      view={view} width={width} height={guitarHeight} beats={beats} length={length} selected={selected} onSelect={onSelect} headRef={laneHead} run={run} />}
    <div className="practice-zoom" role="group" aria-label="Zoom da faixa">
      <span>Zoom</span>
      <button type="button" aria-label="Afastar a faixa" disabled={!zoomed} onClick={() => zoom(2)}>−</button>
      <button type="button" aria-label="Aproximar a faixa" disabled={!track || span <= Math.min(1, length)} onClick={() => zoom(0.5)}>+</button>
      <button type="button" disabled={!zoomed} onClick={() => setView({ start: 0, end: length })}>Tudo</button>
      <button type="button" disabled={!hasLoop} onClick={() => setView(around)}>Trecho</button>
    </div>
  </div>;
}
