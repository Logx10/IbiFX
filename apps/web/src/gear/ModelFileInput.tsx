import { useEffect, useId, useRef, useState } from 'react';
import { analyzeNamFile, type NamReport } from '../audio/presets';
import type { RigItem } from '../audio/rig';
import type { GearAsset } from './catalog';

type Props = {
  gear: GearAsset; item: RigItem; locked: boolean; onChange: (file: File | null) => void;
  onSecondMic?: (file: File | null) => void;
  onMicColor?: (file: File | null) => void;
};
type Analysis = { file: File; report?: NamReport; error?: string };

const percent = (fraction: number) => `${(fraction * 100).toLocaleString('pt-BR', { maximumFractionDigits: fraction < 0.1 ? 1 : 0 })}%`;
const kilohertz = (rate: number | null) => rate ? `${(rate / 1000).toLocaleString('pt-BR', { maximumFractionDigits: 1 })} kHz` : 'taxa ?';

// Confere e mede o .nam assim que ele é escolhido, antes de ligar o áudio.
function NamStatus({ file }: { file: File }) {
  const [analysis, setAnalysis] = useState<Analysis>({ file });
  useEffect(() => {
    let live = true;
    setAnalysis({ file });
    analyzeNamFile(file).then(
      (report) => { if (live) setAnalysis({ file, report }); },
      (error: unknown) => { if (live) setAnalysis({ file, error: error instanceof Error ? error.message : String(error) }); });
    return () => { live = false; };
  }, [file]);

  const { report, error } = analysis;
  if (!report && !error) return <span className="nam-status" role="status">Medindo…</span>;
  const heavy = report && (report.load >= 0.5 || report.corrected > 0);
  const label = error ? 'Modelo inválido' : `${report!.core} · ${kilohertz(report!.modelRate)} · ${percent(report!.load)} CPU`;
  return <details className="nam-status" data-state={error ? 'error' : heavy ? 'warning' : report!.resampled ? 'note' : 'ok'}>
    <summary aria-label={`Diagnóstico do modelo: ${label}`}>{label}</summary>
    <div className="nam-report" role="note">
      {error ? <p>{error}</p> : report!.lines.map((line, index) => <p key={index}>{line}</p>)}
    </div>
  </details>;
}

// Segundo microfone de um gabinete. A mistura aparece nos controles Mic B,
// Atraso B e Fase B; o desktop mede a fase e alinha.
function SecondMicInput({ gear, item, locked, onChange }: { gear: GearAsset; item: RigItem; locked: boolean; onChange: (file: File | null) => void }) {
  const id = useId();
  const input = useRef<HTMLInputElement>(null);
  const name = item.micB?.name ?? item.micBName;
  return <div className="model-file second-mic" aria-label={`Mic B de ${gear.name}`}>
    <label className="model-file-picker" data-disabled={locked} htmlFor={id}>
      Carregar mic B
      <input ref={input} id={id} type="file" accept=".wav,audio/wav" disabled={locked} aria-label={`IR do mic B — ${gear.name}`}
        onChange={(event) => onChange(event.target.files?.[0] ?? null)} />
    </label>
    <span title={name}>{item.micB?.name ?? (item.micBName ? `Preset pede ${item.micBName}` : 'Opcional · outro microfone')}</span>
    {name && <button type="button" aria-label={`Remover mic B de ${gear.name}`} disabled={locked} onClick={() => { onChange(null); if (input.current) input.current.value = ''; }}>×</button>}
  </div>;
}

// Timbre do microfone: IR só do microfone, em série depois da caixa. Serve
// para bibliotecas que medem o microfone sem alto-falante.
function MicColorInput({ gear, item, locked, onChange }: { gear: GearAsset; item: RigItem; locked: boolean; onChange: (file: File | null) => void }) {
  const id = useId();
  const input = useRef<HTMLInputElement>(null);
  const name = item.micColor?.name ?? item.micColorName;
  return <div className="model-file mic-color" aria-label={`Timbre do microfone de ${gear.name}`}>
    <label className="model-file-picker" data-disabled={locked} htmlFor={id}
      title="IR só do microfone, sem alto-falante. Entra em série depois da caixa.">
      Timbre do mic
      <input ref={input} id={id} type="file" accept=".wav,audio/wav" disabled={locked} aria-label={`IR de microfone — ${gear.name}`}
        onChange={(event) => onChange(event.target.files?.[0] ?? null)} />
    </label>
    <span title={name}>{item.micColor?.name ?? (item.micColorName ? `Preset pede ${item.micColorName}` : 'Opcional · IR só do microfone')}</span>
    {name && <button type="button" aria-label={`Remover timbre do microfone de ${gear.name}`} disabled={locked} onClick={() => { onChange(null); if (input.current) input.current.value = ''; }}>×</button>}
  </div>;
}

export function ModelFileInput({ gear, item, locked, onChange, onSecondMic, onMicColor }: Props) {
  const id = useId();
  const input = useRef<HTMLInputElement>(null);
  const nam = gear.id === 'amp.nam';
  if (!nam && gear.category !== 'Gabinetes') return null;
  return <>
  <div className="model-file" aria-label={`Arquivo de ${gear.name}`}>
    <label className="model-file-picker" data-disabled={locked} htmlFor={id}>
      {nam ? 'Carregar NAM' : 'Carregar IR'}
      <input ref={input} id={id} type="file" accept={nam ? '.nam' : '.wav,audio/wav'} disabled={locked} aria-label={`${nam ? 'Captura NAM' : 'IR de gabinete'} — ${gear.name}`}
        onChange={(event) => onChange(event.target.files?.[0] ?? null)} />
    </label>
    <span title={item.file?.name ?? item.fileName}>{item.file?.name ?? (item.fileName ? `Preset pede ${item.fileName}`
      : !nam && !gear.requiresFile ? 'IR de fábrica' : nam ? '.nam · até 32 MB' : '.wav · até 4 MB')}</span>
    {nam && item.file && <NamStatus file={item.file} />}
    {item.file && <button type="button" aria-label={`Remover arquivo de ${gear.name}`} disabled={locked} onClick={() => { onChange(null); if (input.current) input.current.value = ''; }}>×</button>}
  </div>
  {!nam && onSecondMic && <SecondMicInput gear={gear} item={item} locked={locked} onChange={onSecondMic} />}
  {!nam && onMicColor && <MicColorInput gear={gear} item={item} locked={locked} onChange={onMicColor} />}
  </>;
}
