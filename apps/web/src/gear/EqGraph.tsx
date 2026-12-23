import { useMemo, useRef, type KeyboardEvent, type PointerEvent } from 'react';
import { studioEqResponse, studioEqDefaults, type EqValues } from '../audio/eqResponse';
import { spectrumBandHz, useSpectrum } from '../audio/analysis';
import { useElementSize } from '../useElementSize';

type Range = { min: number; max: number };
type Props = {
  values: EqValues; ranges: Record<string, Range>; disabled: boolean; bypassed: boolean; sampleRate?: number;
  onChange: (changes: EqValues) => void;
};

// Nós do gráfico: cada um move a frequência na horizontal e o ganho na
// vertical; os sinos mudam a largura (Q) com a roda do mouse ou Shift+setas.
type Node = { id: string; label: string; freq: string; gain?: string; q?: string };
const nodes: Node[] = [
  { id: 'lowCut', label: 'Low Cut', freq: 'lowCut' },
  { id: 'low', label: 'Low', freq: 'lowFreq', gain: 'lowGain' },
  { id: 'lowMid', label: 'Low Mid', freq: 'lowMidFreq', gain: 'lowMidGain', q: 'lowMidQ' },
  { id: 'mid', label: 'Mid', freq: 'midFreq', gain: 'midGain', q: 'midQ' },
  { id: 'highMid', label: 'High Mid', freq: 'highMidFreq', gain: 'highMidGain', q: 'highMidQ' },
  { id: 'high', label: 'High', freq: 'highFreq', gain: 'highGain' },
  { id: 'highCut', label: 'High Cut', freq: 'highCut' },
];

const minHz = 20, maxHz = 20000, rangeDb = 18, spectrumFloor = -90;
const plot = Array.from({ length: 240 }, (_, i) => minHz * (maxHz / minHz) ** (i / 239));
const hzText = (hz: number) => hz >= 1000 ? `${(hz / 1000).toFixed(hz >= 10000 ? 0 : 1)} kHz` : `${Math.round(hz)} Hz`;
const dbText = (db: number) => `${db > 0 ? '+' : db < 0 ? '−' : ''}${Math.abs(db).toFixed(1)} dB`;

// Curva do Studio EQ com o espectro da saída por baixo, como numa DAW.
export function EqGraph({ values, ranges, disabled, bypassed, sampleRate = 48000, onChange }: Props) {
  const svg = useRef<SVGSVGElement>(null);
  // O SVG usa a medida real da área: pontos redondos e texto sem esticar.
  const [frame, size] = useElementSize<HTMLDivElement>();
  const width = Math.max(size.width, 240), height = Math.max(size.height, 120);
  const xOf = (hz: number) => width * Math.log(hz / minHz) / Math.log(maxHz / minHz);
  const hzOf = (x: number) => minHz * (maxHz / minHz) ** Math.min(Math.max(x / width, 0), 1);
  const yOf = (db: number) => height / 2 - db / rangeDb * (height / 2 - 14);
  const dbOf = (y: number) => (height / 2 - y) / (height / 2 - 14) * rangeDb;
  const ySpectrum = (db: number) => height * Math.min(Math.max(db / spectrumFloor, 0), 1);
  const drag = useRef<Node | null>(null);
  const spectrum = useSpectrum(true);
  const value = (key: string) => values[key] ?? studioEqDefaults[key];
  const clamp = (key: string, next: number) => Math.min(Math.max(next, ranges[key]?.min ?? next), ranges[key]?.max ?? next);
  // A curva mostra a forma do EQ; o Level (volume de saída) fica no rodapé,
  // senão ele desloca a curva inteira e os pontos se descolam dela.
  const shape = useMemo(() => ({ ...values, level: 0 }), [values]);
  const response = useMemo(() => studioEqResponse(shape, plot, sampleRate), [shape, sampleRate]);
  const curve = plot.map((hz, i) => `${i ? 'L' : 'M'}${xOf(hz).toFixed(1)},${yOf(Math.max(-rangeDb * 1.2, Math.min(rangeDb * 1.2, response[i]))).toFixed(1)}`).join('');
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
    const changes: EqValues = { [`0:${node.freq}`]: clamp(node.freq, Math.round(hzOf(x))) };
    if (node.gain) changes[`0:${node.gain}`] = clamp(node.gain, Math.round(dbOf(y) * 10) / 10);
    onChange(changes);
  }
  function key(node: Node, event: KeyboardEvent) {
    const step = event.shiftKey ? 4 : 1;
    const changes: EqValues = {};
    if (event.key === 'ArrowLeft' || event.key === 'ArrowRight') {
      const factor = 2 ** ((event.key === 'ArrowRight' ? 1 : -1) * step / 24);
      changes[`0:${node.freq}`] = clamp(node.freq, Math.round(value(node.freq) * factor));
    } else if ((event.key === 'ArrowUp' || event.key === 'ArrowDown') && event.altKey && node.q) {
      changes[`0:${node.q}`] = clamp(node.q, Math.round((value(node.q) * (event.key === 'ArrowUp' ? 1.1 : 1 / 1.1)) * 100) / 100);
    } else if ((event.key === 'ArrowUp' || event.key === 'ArrowDown') && node.gain) {
      changes[`0:${node.gain}`] = clamp(node.gain, Math.round((value(node.gain) + (event.key === 'ArrowUp' ? 0.5 : -0.5) * step) * 10) / 10);
    } else return;
    event.preventDefault();
    onChange(changes);
  }
  function wheel(node: Node, deltaY: number) {
    if (!node.q || disabled) return;
    onChange({ [`0:${node.q}`]: clamp(node.q, Math.round(value(node.q) * (deltaY < 0 ? 1.08 : 1 / 1.08) * 100) / 100) });
  }

  const grid = [50, 100, 200, 500, 1000, 2000, 5000, 10000];
  return <figure className="eq-graph" data-bypassed={bypassed} data-live={Boolean(spectrum)}>
    <div ref={frame} className="eq-graph-frame">
    <svg ref={svg} width={width} height={height} viewBox={`0 0 ${width} ${height}`} role="group"
      aria-label="Curva do Studio EQ. Arraste os pontos ou use as setas: esquerda e direita mudam a frequência, cima e baixo o ganho, Alt com cima e baixo a largura.">
      {grid.map((hz) => <line key={hz} className="eq-grid" x1={xOf(hz)} x2={xOf(hz)} y1={0} y2={height} />)}
      {[-12, -6, 6, 12].map((db) => <line key={db} className="eq-grid" x1={0} x2={width} y1={yOf(db)} y2={yOf(db)} />)}
      <line className="eq-zero" x1={0} x2={width} y1={yOf(0)} y2={yOf(0)} />
      {area && <path className="eq-spectrum" d={area} />}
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
            if (disabled) return;
            event.preventDefault();
            (event.currentTarget as Element).setPointerCapture(event.pointerId);
            (event.currentTarget as SVGGElement).focus();
            drag.current = node;
          }}
          onPointerMove={(event) => { if (drag.current === node) move(node, event); }}
          onPointerUp={() => { drag.current = null; }} onPointerCancel={() => { drag.current = null; }}>
          <circle className="eq-node-hit" cx={point.x} cy={point.y} r={18} />
          <circle className="eq-node-dot" cx={point.x} cy={point.y} r={7} />
          <text x={point.x} y={point.y - 13} textAnchor="middle">{node.label}</text>
          <title>{`${node.label}: ${text}`}</title>
        </g>;
      })}
    </svg>
    </div>
    <figcaption>
      {grid.map((hz) => <span key={hz} style={{ left: `${xOf(hz) / width * 100}%` }}>{hzText(hz).replace(' Hz', '').replace(' kHz', 'k')}</span>)}
      <em>{`Level ${dbText(value('level'))} · `}{spectrum ? 'espectro da saída ao vivo' : 'ligue o áudio para ver o espectro'}</em>
    </figcaption>
  </figure>;
}
