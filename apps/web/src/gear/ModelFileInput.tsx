import { useId, useRef } from 'react';
import type { RigItem } from '../audio/rig';
import type { GearAsset } from './catalog';

type Props = { gear: GearAsset; item: RigItem; locked: boolean; onChange: (file: File | null) => void };

export function ModelFileInput({ gear, item, locked, onChange }: Props) {
  const id = useId();
  const input = useRef<HTMLInputElement>(null);
  const nam = gear.id === 'amp.nam';
  if (!nam && gear.category !== 'Gabinetes') return null;
  return <div className="model-file" aria-label={`Arquivo de ${gear.name}`}>
    <label className="model-file-picker" data-disabled={locked} htmlFor={id}>
      {nam ? 'Carregar NAM' : 'Carregar IR'}
      <input ref={input} id={id} type="file" accept={nam ? '.nam' : '.wav,audio/wav'} disabled={locked} aria-label={`${nam ? 'Captura NAM' : 'IR de gabinete'} — ${gear.name}`}
        onChange={(event) => onChange(event.target.files?.[0] ?? null)} />
    </label>
    <span title={item.file?.name}>{item.file?.name ?? (!nam && !gear.requiresFile ? 'IR de fábrica' : nam ? '.nam · até 32 MB' : '.wav · até 4 MB')}</span>
    {item.file && <button type="button" aria-label={`Remover arquivo de ${gear.name}`} disabled={locked} onClick={() => { onChange(null); if (input.current) input.current.value = ''; }}>×</button>}
  </div>;
}
