import { useMemo } from 'react';
import { useLevels } from '../audio/analysis';
import { parameterKey, type GearAsset, type GearParameter } from './catalog';
import { EqGraph } from './EqGraph';

// Visores da Série 04, ligados ao motor ao vivo:
// - Studio EQ: curva arrastável e espectro da saída no visor;
// - Studio Compressor: ponteiro do VU com a redução de ganho;
// - Maximizer: barra de redução e o loudness (LUFS) e true peak da saída.
type Props = {
  gear: GearAsset; values: Record<string, number>; instanceId?: string; powered: boolean; disabled: boolean;
  onParameter: (control: GearParameter, value: number) => void;
};

// Retângulo [x, y, largura, altura] em frações do quadro.
const box = ([x, y, width, height]: number[]) =>
  ({ left: `${x * 100}%`, top: `${y * 100}%`, width: `${width * 100}%`, height: `${height * 100}%` });

export function StudioDisplays(props: Props) {
  const { gear } = props;
  if (gear.screen && gear.id === 'eq.studio') return <EqScreen {...props} />;
  if (gear.needle) return <Needle {...props} />;
  if (gear.meterRect || gear.display) return <MaximizerMeters {...props} />;
  return null;
}

function EqScreen({ gear, values, powered, disabled, onParameter }: Props) {
  const named = useMemo(() => Object.fromEntries(gear.controls.map((control) =>
    [control.id, values[parameterKey(control)] ?? control.value])), [gear, values]);
  const ranges = useMemo(() => Object.fromEntries(gear.controls.map((control) =>
    [control.id, { min: control.min, max: control.max }])), [gear]);
  return <div className="studio-screen" style={box(gear.screen!)}>
    <EqGraph values={named} ranges={ranges} disabled={disabled} on={powered}
      onChange={(changes) => {
        for (const [id, value] of Object.entries(changes)) {
          const control = gear.controls.find((entry) => entry.id === id);
          if (control) onParameter(control, value);
        }
      }} />
  </div>;
}

// A redução (dB, positiva) do item, limitada à escala do medidor.
function useReduction(instanceId: string | undefined, powered: boolean, limit: number) {
  const levels = useLevels();
  const value = instanceId && powered ? levels.reduction?.[instanceId] ?? 0 : 0;
  return Math.min(limit, Math.max(0, value));
}

function Needle({ gear, instanceId, powered }: Props) {
  const needle = gear.needle!;
  const limit = -(gear.meterRangeDb?.[0] ?? -20);
  const reduction = useReduction(instanceId, powered, limit);
  // 0 dB fica em restDeg; o fim da escala, em minDeg.
  const degrees = needle.restDeg - (needle.restDeg - needle.minDeg) * reduction / limit;
  const [px, py] = [needle.pivot[0] * gear.W, needle.pivot[1] * gear.H];
  return <svg className="studio-needle" viewBox={`0 0 ${gear.W} ${gear.H}`} aria-hidden="true">
    <g transform={`translate(${px} ${py})`}>
      <g className="studio-needle-arm" style={{ transform: `rotate(${degrees}deg)` }}>
        <path d="M0 -2.8V-27.2" stroke="#a82913" strokeLinecap="round" strokeWidth=".69" />
        <path d="M0 -21.2V-27.42" stroke="#231d19" strokeLinecap="round" strokeWidth=".45" />
      </g>
    </g>
  </svg>;
}

const lufsText = (value?: number) => value === undefined || value < -70 ? '—' : value.toFixed(1).replace('-', '−');

function MaximizerMeters({ gear, instanceId, powered }: Props) {
  const levels = useLevels();
  const limit = -(gear.meterRangeDb?.[0] ?? -12);
  const reduction = useReduction(instanceId, powered, limit);
  const loudness = powered ? levels.loudness : undefined;
  return <>
    {gear.meterRect && <div className="studio-reduction" style={box(gear.meterRect)}
      role="meter" aria-label={`Redução de ganho do ${gear.name}`} aria-valuemin={0} aria-valuemax={limit}
      aria-valuenow={reduction} aria-valuetext={`${reduction.toFixed(1)} dB`}>
      {/* Cresce da direita (0 dB) para a esquerda. */}
      <span style={{ width: `${reduction / limit * 100}%` }} />
    </div>}
    {gear.display && <output className="studio-output" style={box(gear.display)}
      aria-label={`Saída: ${lufsText(loudness?.shortTerm)} LUFS, true peak ${lufsText(loudness?.truePeak)} dBTP`}>
      <strong>{lufsText(loudness?.shortTerm)}<small>LUFS</small></strong>
      <span data-hot={loudness !== undefined && loudness.truePeak > -1}>{lufsText(loudness?.truePeak)}<small>dBTP</small></span>
    </output>}
  </>;
}
