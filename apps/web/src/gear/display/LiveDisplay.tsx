import { createContext, useContext, useEffect, useRef, useState, type RefObject } from 'react';
import { createPortal } from 'react-dom';
import { displayName, explanation, plotText, scopeDraw, type ResponseData } from './graph.js';
import { type GearAsset } from '../catalog';
import './screen.css';

export const MeterRate = createContext(48000);
type Props = {
  gear: GearAsset;
  values: Record<string, number>;
  on: boolean;
  oversampling?: number;
  dock?: RefObject<HTMLDivElement | null>;
};

type Request = { id: number; rate: number; p: number[]; on: boolean; os: number; tag: number };
type Result = { tag: number; response?: ResponseData; error?: string };

// One job at a time. While the worker measures the last change, only keep
// the latest pending knob position. This never touches the audio thread.
export function LiveDisplay({ gear, values, on, oversampling, dock }: Props) {
  const rate = useContext(MeterRate);
  const [open, setOpen] = useState(false);
  const [data, setData] = useState<ResponseData | null>(null);
  const [error, setError] = useState(false);
  const [cursor, setCursor] = useState<number | null>(null);
  const small = useRef<HTMLCanvasElement>(null);
  const large = useRef<HTMLCanvasElement>(null);
  const submit = useRef<((message: Request) => void) | null>(null);
  const revision = useRef(0);
  const [x, width, height] = gear.meter!;
  const aspect = (width - 5) / (height - 5);
  const ratio = rate >= 8000 && rate <= 192000 ? rate : 48000;
  const os = oversampling ?? 4;
  // The adapter's order follows the series catalog, including module 1 of the EQ.
  const packed = gear.probe!.parameters.map(key => values[key]).join(',');

  useEffect(() => {
    let engine: Worker | undefined;
    let pending: Request | undefined;
    let busy = false, disposed = false;
    function send(message: Request) {
      if (busy || !engine) { pending = message; return; }
      busy = true;
      engine.postMessage(message);
    }
    function flush() {
      if (pending) { const next = pending; pending = undefined; send(next); }
    }
    submit.current = send;
    // Defer the measurement engine until a rack display is actually mounted.
    void import('./probe.worker.js?worker&inline').then(({ default: WorkerSource }) => {
      if (disposed) return;
      engine = new WorkerSource();
      engine.onmessage = ({ data: result }: MessageEvent<Result>) => {
        busy = false;
        if (result.tag === revision.current) {
          setError(!result.response);
          setData(result.response ?? null);
        }
        flush();
      };
      engine.onerror = () => setError(true);
      flush();
    }).catch(() => { if (!disposed) setError(true); });
    return () => { disposed = true; engine?.terminate(); submit.current = null; };
  }, []);
  useEffect(() => {
    submit.current?.({ id: gear.probe!.index, rate: ratio, p: packed.split(',').map(Number),
      on, os, tag: ++revision.current });
  }, [gear, ratio, packed, on, os]);
  useEffect(() => {
    if (data && small.current) scopeDraw(small.current, data, { mini: true, aspect });
  }, [data, aspect]);
  useEffect(() => {
    const canvas = large.current;
    if (!open || !canvas || !data) return;
    const draw = () => scopeDraw(canvas, data, { cursor });
    const observer = new ResizeObserver(draw);
    observer.observe(canvas); draw();
    return () => observer.disconnect();
  }, [open, data, cursor]);

  const title = error ? 'Medição indisponível' : data ? displayName(data) : 'Calculando…';
  return <>
    <button type="button" className="ibifx-screen" title={title + ' · Clique para ampliar'}
      aria-label={'Visor de ' + gear.name} aria-expanded={open}
      style={{ left: (0.5 + x / gear.W) * 100 + '%', width: (width - 4.8) / gear.W * 100 + '%', height: (height - 4.8) / gear.H * 100 + '%' }}
      onClick={() => { setCursor(null); setOpen(!open); }}>
      <canvas ref={small} aria-hidden="true" hidden={error} />{error && '—'}
    </button>
    {open && dock?.current && createPortal(<section className="ibifx-bench" aria-label={title}>
      <div><strong>{title}{data?.unit ? ' · ' + data.unit : ''}</strong>
        <span>{data && (cursor === null ? explanation(data) : plotText(data, cursor))}</span>
        <small>{ratio / 1000} kHz</small>
        <button type="button" onClick={() => setOpen(false)} aria-label="Recolher gráfico">×</button></div>
      <canvas ref={large} aria-label={title} tabIndex={0}
        onPointerLeave={() => setCursor(null)}
        onPointerMove={event => {
          const r = event.currentTarget.getBoundingClientRect(), compact = r.width < 465;
          setCursor(Math.max(0, Math.min(1, (event.clientX - r.x - (compact ? 34 : 49)) / (r.width - (compact ? 49 : 75)))));
        }}
        onKeyDown={event => {
          if (event.key === 'Escape') { setOpen(false); return; }
          if (event.key !== 'ArrowRight' && event.key !== 'ArrowLeft') return;
          event.preventDefault();
          setCursor(Math.min(1, Math.max(0, (cursor ?? 0.5) + (event.key === 'ArrowRight' ? 0.01 : -0.01))));
        }} />
    </section>, dock.current)}
  </>;
}
