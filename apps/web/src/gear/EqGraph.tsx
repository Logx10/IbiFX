import { useMemo, useRef, type KeyboardEvent, type PointerEvent } from 'react';
import { studioEqResponse, studioEqDefaults, type EqValues } from '../audio/eqResponse';
import { spectrumBandHz, useSpectrum } from '../audio/analysis';
import { useElementSize } from '../useElementSize';

type Range = { min: number; max: number };
type Props = {
  values: EqValues; ranges: Record<string, Range>; disabled: boolean; on: boolean; sampleRate?: number;
  onChange: (changes: EqValues) => void;
};

// Nós do gráfico: cada um move a frequência na horizontal e o ganho na
// vertical; os sinos mudam a largura (Q) com a roda do mouse ou Alt+setas.
type Node = { id: string; label: string; short: string; freq: string; gain?: string; q?: string };
const nodes: Node[] = [
  { id: 'lowCut', label: 'Low Cut', short: 'LC', freq: 'lowCut' },
  { id: 'low', label: 'Low', short: 'L', freq: 'lowFreq', gain: 'lowGain' },
  { id: 'lowMid', label: 'Low Mid', short: 'LM', freq: 'lowMidFreq', gain: 'lowMidGain', q: 'lowMidQ' },
  { id: 'mid', label: 'Mid', short: 'M', freq: 'midFreq', gain: 'midGain', q: 'midQ' },
  { id: 'highMid', label: 'High Mid', short: 'HM', freq: 'highMidFreq', gain: 'highMidGain', q: 'highMidQ' },
  { id: 'high', label: 'High', short: 'H', freq: 'highFreq', gain: 'highGain' },
  { id: 'highCut', label: 'High Cut', short: 'HC', freq: 'highCut' },
];

const minHz = 20, maxHz = 20000, rangeDb = 18, spectrumFloor = -90;
const plot = Array.from({ length: 240 }, (_, i) => minHz * (maxHz / minHz) ** (i / 239));
const hzText = (hz: number) => hz >= 1000 ? `${(hz / 1000).toFixed(hz >= 10000 ? 0 : 1)} kHz` : `${Math.round(hz)} Hz`;
const dbText = (db: number) => `${db > 0 ? '+' : db < 0 ? '−' : ''}${Math.abs(db).toFixed(1)} dB`;

// Curva do Studio EQ com o espectro da saída por baixo, desenhada no visor
// da arte (a grade logarítmica de 20 Hz a 20 kHz vem pintada nela).
export function EqGraph({ values, ranges, disabled, on, sampleRate = 48000, onChange }: Props) {
  const svg = useRef<SVGSVGElement>(null);
  const drag = useRef<Node | null>(null);
  const spectrum = useSpectrum(on);
  // O SVG usa a medida real do visor: pontos redondos e texto sem esticar.
  const [frame, size] = useElementSize<HTMLDivElement>();
  const width = Math.max(size.width, 120), height = Math.max(size.height, 40);
  const pad = Math.min(10, height * 0.08);
  const xOf = (hz: number) => width * Math.log(hz / minHz) / Math.log(maxHz / minHz);
  const hzOf = (x: number) => minHz * (maxHz / minHz) ** Math.min(Math.max(x / width, 0), 1);
  const yOf = (db: number) => height / 2 - db / rangeDb * (height / 2 - pad);
  const dbOf = (y: number) => (height / 2 - y) / (height / 2 - pad) * rangeDb;
  const ySpectrum = (db: number) => height * Math.min(Math.max(db / spectrumFloor, 0), 1);
  const dot = Math.max(3.5, Math.min(7, height / 22));
  const value = (key: string) => values[key] ?? studioEqDefaults[key];
  const clamp = (key: string, next: number) => Math.min(Math.max(next, ranges[key]?.min ?? next), ranges[key]?.max ?? next);
  // A curva mostra a forma do EQ; o Level tem knob próprio na arte.
  const shape = useMemo(() => ({ ...values, level: 0 }), [values]);
  const response = useMemo(() => studioEqResponse(shape, plot, sampleRate), [shape, sampleRate]);
  const curve = plot.map((hz, i) => `${i ? 'L' : 'M'}${xOf(hz).toFixed(1)},${yOf(Math.max(-rangeDb * 1.3, Math.min(rangeDb * 1.3, response[i]))).toFixed(1)}`).join('');
  const area = spectrum ? `M0,${height}` + spectrum.map((db, band) => {
    const hz = spectrumBandHz(band);
    return hz <= maxHz ? `L${xOf(hz).toFixed(1)},${ySpectrum(db).toFixed(1)}` : '';
  }).join('') + `L${xOf(Math.min(spectrumBandHz(spectrum.length - 1), maxHz)).toFixed(1)},${height}Z` : null;

  function nodePoint(node: Node) {
    const hz = value(node.freq);
    const db = node.gain ? value(node.gain) : studioEqResponse(shape, [hz], sampleRate)[0];
    return { x: xOf(hz), y: yOf(Math.max(-rangeDb, Math.min(rangeDb, db))) };
  }
  function move(node: Node, event: PointerEvent) {
    const box = svg.current?.getBoundingClientRect();
    if (!box) return;
    const x = (event.clientX - box.left) / box.width * width;
    const y = (event.clientY - box.top) / box.height * height;
    const changes: EqValues = { [node.freq]: clamp(node.freq, Math.round(hzOf(x))) };
    if (node.gain) changes[node.gain] = clamp(node.gain, Math.round(dbOf(y) * 10) / 10);
    onChange(changes);
  }
  function key(node: Node, event: KeyboardEvent) {
    const step = event.shiftKey ? 4 : 1;
    const changes: EqValues = {};
    if (event.key === 'ArrowLeft' || event.key === 'ArrowRight') {
      const factor = 2 ** ((event.key === 'ArrowRight' ? 1 : -1) * step / 24);
      changes[node.freq] = clamp(node.freq, Math.round(value(node.freq) * factor));
    } else if ((event.key === 'ArrowUp' || event.key === 'ArrowDown') && event.altKey && node.q) {
      changes[node.q] = clamp(node.q, Math.round((value(node.q) * (event.key === 'ArrowUp' ? 1.1 : 1 / 1.1)) * 100) / 100);
    } else if ((event.key === 'ArrowUp' || event.key === 'ArrowDown') && node.gain) {
      changes[node.gain] = clamp(node.gain, Math.round((value(node.gain) + (event.key === 'ArrowUp' ? 0.5 : -0.5) * step) * 10) / 10);
    } else return;
    event.preventDefault();
    event.stopPropagation();
    onChange(changes);
  }
  function wheel(node: Node, deltaY: number) {
    if (!node.q || disabled) return;
    onChange({ [node.q]: clamp(node.q, Math.round(value(node.q) * (deltaY < 0 ? 1.08 : 1 / 1.08) * 100) / 100) });
  }

  return <div ref={frame} className="eq-graph" data-on={on} data-live={Boolean(spectrum)}>
    <svg ref={svg} width={width} height={height} viewBox={`0 0 ${width} ${height}`} role="group"
      aria-label="Curva do Studio EQ. Arraste os pontos ou use as setas: esquerda e direita mudam a frequência, cima e baixo o ganho, Alt com cima e baixo a largura.">
      {area && <path className="eq-spectrum" d={area} />}
      <line className="eq-zero" x1={0} x2={width} y1={yOf(0)} y2={yOf(0)} />
      <path className="eq-curve" d={curve} />
      {nodes.map((node) => {
        const point = nodePoint(node);
        const active = node.gain ? Math.abs(value(node.gain)) > 1e-3
          : node.id === 'lowCut' ? value('lowCut') > 20.5 : value('highCut') < 19999;
        const text = `${hzText(value(node.freq))}${node.gain ? `, ${dbText(value(node.gain))}` : active ? '' : ', desligado'}${node.q ? `, Q ${value(node.q).toFixed(2)}` : ''}`;
        return <g key={node.id} className="eq-node" data-active={active} tabIndex={disabled ? -1 : 0} role="slider"
          aria-label={node.label} aria-valuetext={text} aria-valuenow={value(node.freq)}
          aria-valuemin={ranges[node.freq]?.min} aria-valuemax={ranges[node.freq]?.max} aria-disabled={disabled}
          onKeyDown={(event) => !disabled && key(node, event)}
          onWheel={(event) => wheel(node, event.deltaY)}
          onPointerDown={(event) => {
            if (disabled || event.button !== 0) return;
            event.preventDefault();
            event.stopPropagation();
            (event.currentTarget as Element).setPointerCapture(event.pointerId);
            (event.currentTarget as SVGGElement).focus({ preventScroll: true });
            drag.current = node;
          }}
          onPointerMove={(event) => { if (drag.current === node) move(node, event); }}
          onPointerUp={() => { drag.current = null; }} onPointerCancel={() => { drag.current = null; }}>
          <circle className="eq-node-hit" cx={point.x} cy={point.y} r={dot * 2.6} />
          <circle className="eq-node-dot" cx={point.x} cy={point.y} r={dot} />
          <text x={point.x} y={point.y - dot - 3} textAnchor="middle" style={{ fontSize: Math.max(7, dot * 1.5) }}>{node.short}</text>
          <title>{`${node.label}: ${text}`}</title>
        </g>;
      })}
    </svg>
  </div>;
}
