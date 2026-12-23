import { useEffect, useRef, useState } from 'react';
import { useLevels, useSpectrum } from '../audio/analysis';
import { parameterKey, parameterText, type GearParameter } from './catalog';
import { Stage, type Hover, type Unit, type View } from './three/stage';
import './three/stage.css';

type Props = {
  units: Unit[]; selected?: string; disabled: boolean;
  onParameter: (unit: Unit, control: GearParameter, value: number) => void;
  onPower: (unit: Unit) => void;
  onSelect: (unit: Unit) => void;
};

const views: { id: View; label: string; title: string }[] = [
  { id: 'all', label: 'Conjunto', title: 'Pedaleira, amps e racks' },
  { id: 'board', label: 'Pedaleira', title: 'Só os pedais, vistos de cima' },
  { id: 'stack', label: 'Amp e caixa', title: 'Amps, caixas e racks de frente' },
  { id: 'focus', label: 'Foco', title: 'Só o equipamento selecionado, de perto' },
];

// Carregado sob demanda (React.lazy): three.js só baixa quando o 3D abre.
export default function Rig3D({ units, selected, disabled, onParameter, onPower, onSelect }: Props) {
  const host = useRef<HTMLDivElement>(null);
  const stage = useRef<Stage | null>(null);
  const [view, setView] = useState<View>(() => (localStorage.getItem('ibifx.view3d') as View | null) ?? 'all');
  const [status, setStatus] = useState<'loading' | 'ready' | 'error' | 'empty'>('loading');
  const [hover, setHover] = useState<Hover | null>(null);
  const [failed, setFailed] = useState(false);
  const callbacks = useRef({ onParameter, onPower, onSelect });
  callbacks.current = { onParameter, onPower, onSelect };

  useEffect(() => {
    if (!host.current) return;
    let created: Stage;
    try {
      created = new Stage(host.current, {
        onParameter: (unit, control, value) => callbacks.current.onParameter(unit, control, value),
        onPower: (unit) => callbacks.current.onPower(unit),
        onSelect: (unit) => callbacks.current.onSelect(unit),
        onFocus: (unit) => { callbacks.current.onSelect(unit); setView('focus'); },
        onHover: setHover,
        onStatus: setStatus,
      });
    } catch (error) {
      console.error(error);
      setFailed(true);
      return;
    }
    stage.current = created;
    return () => { created.dispose(); stage.current = null; };
  }, []);
  useEffect(() => { void stage.current?.setUnits(units); }, [units]);
  // Visores da Série 04: o espectro só é pedido ao motor com o EQ ligado.
  const levels = useLevels();
  const spectrum = useSpectrum(units.some((unit) => unit.gear.id === 'eq.studio' && unit.powered));
  useEffect(() => { stage.current?.setLive({ levels, spectrum }); }, [levels, spectrum]);
  useEffect(() => { stage.current?.setSelected(selected); }, [selected]);
  useEffect(() => { stage.current?.setDisabled(disabled); }, [disabled]);
  useEffect(() => {
    stage.current?.setView(view);
    localStorage.setItem('ibifx.view3d', view);
  }, [view]);

  const hovered = hover && units.find((unit) => unit.id === hover.unit.id);
  const value = hover?.control && hovered?.values[parameterKey(hover.control)];
  return <div className="stage3d" ref={host}>
    <div className="stage3d-views" role="tablist" aria-label="Vista 3D">
      {views.map((entry) => <button key={entry.id} type="button" role="tab" aria-selected={view === entry.id} title={entry.title}
        disabled={entry.id === 'focus' && !selected} onClick={() => { setView(entry.id); stage.current?.reframe(); }}>{entry.label}</button>)}
    </div>
    <div className="stage3d-zoom" role="group" aria-label="Zoom 3D">
      <button type="button" title="Aproximar" aria-label="Aproximar" onClick={() => stage.current?.zoom(1.3)}>＋</button>
      <button type="button" title="Afastar" aria-label="Afastar" onClick={() => stage.current?.zoom(1 / 1.3)}>−</button>
      <button type="button" title="Reenquadrar" aria-label="Reenquadrar" onClick={() => stage.current?.reframe()}>⌂</button>
    </div>
    <p className="stage3d-hint">Arraste para girar · Role para ampliar · Botão direito move · Duplo clique foca</p>
    {(failed || status !== 'ready') && <p className="stage3d-status" role="status">
      {failed || status === 'error' ? 'Não consegui abrir os modelos 3D neste navegador. O modo 2D continua disponível.'
        : status === 'empty' ? 'Adicione equipamentos ao rig para vê-los em 3D.' : 'Montando o rig em 3D…'}
    </p>}
    {hover && hovered && <div className="stage3d-tip" style={{ left: hover.x, top: hover.y }} aria-hidden="true">
      <span>{hovered.gear.name}</span>
      {hover.control ? <>{hover.control.label} <strong>{value !== undefined ? parameterText(hover.control, value) : '—'}</strong>
        {!disabled && <small>{hover.control.type === 'switch' ? 'Clique · alternar' : 'Arraste · ajustar · Shift fino · Duplo clique restaura'}</small>}</>
        : <>{hovered.powered ? 'Ligado' : 'Desligado'} <small>Clique · liga e desliga</small></>}
    </div>}
  </div>;
}
