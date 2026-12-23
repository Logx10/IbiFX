import { parameterKey, parameterStep, parameterText, type PlainAsset } from './catalog';
import type { RigItem, RigUpdate } from '../audio/rig';
import { OversamplingSelect } from './OversamplingSelect';
import { EqGraph } from './EqGraph';

type Props = {
  gear: PlainAsset; item: RigItem; position: string; disabled: boolean; locked: boolean;
  onUpdate: (instanceId: string, changes: RigUpdate) => void;
  onLibrary: () => void;
};

// Equipamento do motor ainda sem arte: nome, bypass e um controle por knob
// do painel, nas faixas do catálogo. Os outros parâmetros do preset seguem
// guardados no item.
export function PlainEditor({ gear, item, position, disabled, locked, onUpdate, onLibrary }: Props) {
  const restore = Object.fromEntries(gear.controls.map((control) => [parameterKey(control), control.value]));
  // O Studio EQ ganha o gráfico com a curva e o espectro, como numa DAW.
  const graph = gear.id === 'eq.studio';
  const named = Object.fromEntries(gear.controls.map((control) => [control.id, item.values[parameterKey(control)] ?? control.value]));
  const ranges = Object.fromEntries(gear.controls.map((control) => [control.id, { min: control.min, max: control.max }]));
  return <div className="gear-editor plain-editor" data-graph={graph}>
    <div className="gear-editor-toolbar">
      <h2>{gear.name}<small>{position} · SEM ARTE</small></h2>
      <div className="gear-preview-actions">
        <button className="library-toggle" type="button" onClick={onLibrary}>Biblioteca</button>
        <OversamplingSelect item={item} name={gear.name} locked={locked} onUpdate={onUpdate} />
        <button type="button" aria-pressed={!item.bypassed} disabled={disabled}
          aria-label={item.bypassed ? `Ligar ${gear.name}` : `Desligar ${gear.name}`}
          onClick={() => onUpdate(item.instanceId, { bypassed: !item.bypassed })}>⏻</button>
        <button type="button" aria-label={`Restaurar controles de ${gear.name}`} disabled={disabled}
          onClick={() => onUpdate(item.instanceId, { values: restore })}>↺</button>
      </div>
    </div>
    {graph && <EqGraph values={named} ranges={ranges} disabled={disabled} bypassed={item.bypassed}
      onChange={(values) => onUpdate(item.instanceId, { values })} />}
    <div className="plain-controls" role="group" aria-label={`Controles de ${gear.name}`} data-bypassed={item.bypassed}>
      {gear.controls.map((control) => {
        const key = parameterKey(control);
        const value = item.values[key] ?? control.value;
        return <label key={key} className="route-slider">{control.label}<output>{parameterText(control, value)}</output>
          <input type="range" min={control.min} max={control.max} step={parameterStep(control)} value={value}
            disabled={disabled} aria-valuetext={parameterText(control, value)}
            onChange={(event) => onUpdate(item.instanceId, { values: { [key]: Number(event.target.value) } })} />
        </label>;
      })}
    </div>
  </div>;
}
