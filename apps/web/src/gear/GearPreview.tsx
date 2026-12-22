import { useEffect, useState } from 'react';
import { parameterKey, parameterText, visibleControls, type GearAsset, type GearParameter } from './catalog';
import type { RigItem, RigUpdate } from '../audio/rig';
import { useElementSize } from '../useElementSize';
import { GearModel } from './GearModel';
import { ModelFileInput } from './ModelFileInput';
import { OversamplingSelect } from './OversamplingSelect';

type Props = {
  gear: GearAsset; item: RigItem; inRig: boolean; position: string; onReturn?: () => void;
  pedals: { item: RigItem; gear: GearAsset; position: string }[]; disabled: boolean; locked: boolean; canAdd: boolean;
  onUpdate: (instanceId: string, changes: RigUpdate) => void; onSelect: (instanceId: string) => void;
  onAdd: () => void; onLibrary: () => void;
};

export function GearPreview({ gear, item, inRig, position, onReturn, pedals, disabled, locked, canAdd, onUpdate, onSelect, onAdd, onLibrary }: Props) {
  const [grille, setGrille] = useState(true);
  const [showControls, setShowControls] = useState(false);
  const [page, setPage] = useState(0);
  useEffect(() => setPage(0), [item.instanceId]);
  const [stageRef, stageSize] = useElementSize<HTMLDivElement>();
  const perPage = stageSize.width >= 900 ? 8 : stageSize.width >= 640 ? 6 : stageSize.width >= 400 ? 4 : 2;
  const controls = visibleControls(gear, item);
  const pages = Math.max(1, Math.ceil(controls.length / perPage));
  const currentPage = Math.min(page, pages - 1);
  const board = inRig && gear.category === 'Pedais';
  const gap = Math.min(18, Math.max(4, stageSize.width / Math.max(1, pedals.length * 8)));
  const boardScale = Math.max(0, Math.min(
    (stageSize.width - Math.max(0, pedals.length - 1) * gap) / Math.max(1, pedals.reduce((sum, entry) => sum + entry.gear.W, 0)),
    (stageSize.height - 40) / Math.max(1, ...pedals.map((entry) => entry.gear.H)),
  ));
  const artWidth = Math.max(0, Math.min(stageSize.width, stageSize.height * gear.W / gear.H));

  function setValue(target: RigItem, control: GearParameter, value: number) {
    onUpdate(target.instanceId, { values: { [parameterKey(control)]: value } });
  }
  function powered(target: RigItem, asset: GearAsset) {
    const power = asset.controls.find((control) => control.id === 'power');
    return !target.bypassed && (!power || target.values[parameterKey(power)] > 0);
  }
  function togglePower(target: RigItem, asset: GearAsset) {
    const power = asset.controls.find((control) => control.id === 'power');
    if (target.bypassed) onUpdate(target.instanceId, { bypassed: false });
    else if (power) setValue(target, power, powered(target, asset) ? 0 : 1);
    else onUpdate(target.instanceId, { bypassed: !target.bypassed });
  }

  return <div className="gear-editor">
    <div className="gear-editor-toolbar">
      <h2 title={gear.name + ' · ' + position}>
        {onReturn && <button className="preview-back" type="button" onClick={onReturn} aria-label="Voltar ao rig" title="Voltar ao rig">←<span> Voltar ao rig</span></button>}
        <span>{gear.name}</span><small data-preview={!inRig}>{position}{item.bypassed ? ' · Bypass' : ''}</small>
      </h2>
      <div className="gear-preview-actions">
        <button className="library-toggle" type="button" onClick={onLibrary}>Biblioteca</button>
        <OversamplingSelect item={item} name={gear.name} locked={locked} onUpdate={onUpdate} />
        <button type="button" className={inRig ? undefined : 'add-preview'} aria-label={inRig ? 'Duplicar no fim da cadeia' : 'Adicionar ao rig'}
          title={locked ? 'Aguarde o áudio…' : inRig ? 'Duplicar no fim da cadeia' : 'Adicionar ao rig'}
          disabled={!canAdd} onClick={onAdd}>＋<span>{inRig ? ' Duplicar' : ' Adicionar ao rig'}</span></button>
        {gear.category === 'Gabinetes' && <button type="button" aria-label={grille ? 'Mostrar falantes' : 'Mostrar grade'} title={grille ? 'Mostrar falantes' : 'Mostrar grade'} aria-pressed={!grille} onClick={() => setGrille(!grille)}>◉</button>}
        <button type="button" aria-label={item.bypassed ? 'Reativar equipamento' : 'Bypass do equipamento'} title="Bypass" aria-pressed={item.bypassed} disabled={disabled} onClick={() => onUpdate(item.instanceId, { bypassed: !item.bypassed })}>⏻</button>
        <button type="button" aria-label="Restaurar controles" title="Restaurar controles" disabled={disabled} onClick={() => onUpdate(item.instanceId, { values: Object.fromEntries(gear.controls.map((control) => [parameterKey(control), control.value])), bypassed: false })}>↺</button>
        <button type="button" aria-expanded={showControls} aria-controls="equipment-controls" onClick={() => setShowControls(!showControls)}>Controles</button>
      </div>
    </div>
    <div className="gear-stage" ref={stageRef}>
      {board ? <div className="pedalboard-models" style={{ gap }} role="group" aria-label="Pedaleira">
        {pedals.map(({ item: pedal, gear: asset, position: place }) => <div className="pedal-unit" key={pedal.instanceId} style={{ width: asset.W * boardScale }}>
          <div className="model-card" data-selected={pedal.instanceId === item.instanceId} role="group" aria-label={asset.name}
            onPointerDownCapture={() => onSelect(pedal.instanceId)} onFocusCapture={() => onSelect(pedal.instanceId)}>
            <GearModel gear={asset} values={pedal.values} powered={powered(pedal, asset)} bypassed={pedal.bypassed} disabled={disabled}
              onParameter={(control, value) => setValue(pedal, control, value)} onPower={() => togglePower(pedal, asset)} />
          </div>
          <div className="pedal-strip" data-selected={pedal.instanceId === item.instanceId}>
            <button className="pedal-bypass" type="button" aria-label={'Bypass de ' + asset.name + ' · ' + place}
              disabled={disabled} aria-pressed={pedal.bypassed} title={pedal.bypassed ? 'Reativar' : 'Bypass'}
              onClick={() => { onSelect(pedal.instanceId); onUpdate(pedal.instanceId, { bypassed: !pedal.bypassed }); }}>⏻</button>
            <button className="pedal-name" type="button" title={asset.name + ' · ' + place} onClick={() => onSelect(pedal.instanceId)}>
              <span>{asset.name}</span><small>{place}</small>
            </button>
          </div>
        </div>)}
      </div> : <div className="model-card single-model" style={{ width: artWidth }}>
        <GearModel key={item.instanceId} gear={gear} values={item.values} powered={powered(item, gear)} bypassed={item.bypassed} grille={grille} disabled={disabled}
          onParameter={(control, value) => setValue(item, control, value)} onPower={() => togglePower(item, gear)} />
      </div>}
    </div>
    <ModelFileInput key={item.instanceId} gear={gear} item={item} locked={locked} onChange={(file) => onUpdate(item.instanceId, { file })}
      onSecondMic={(micB) => onUpdate(item.instanceId, { micB, micBName: undefined })} />
    <section className="gear-inspector" id="equipment-controls" hidden={!showControls} aria-label={`Controles de ${gear.name}`}>
      <div className="parameter-heading"><span>{gear.id === 'stomp.chrome-wah' ? 'Depth e Range ilustrativos · ajuste Pedal e Resonance' : gear.name}</span><div className="pagination"><button type="button" aria-label="Página anterior dos controles" disabled={currentPage === 0} onClick={() => setPage(currentPage - 1)}>‹</button><span>{currentPage + 1}/{pages}</span><button type="button" aria-label="Próxima página dos controles" disabled={currentPage === pages - 1} onClick={() => setPage(currentPage + 1)}>›</button></div></div>
      <div className="gear-parameters" style={{ gridTemplateColumns: `repeat(${perPage}, minmax(0, 1fr))` }}>{controls.slice(currentPage * perPage, (currentPage + 1) * perPage).map((control) => {
        const key = parameterKey(control);
        const id = `preview-${item.instanceId}-${key}`;
        return <div className="gear-parameter" key={key}>
          <label htmlFor={id}><span title={control.label}>{control.label}</span><output htmlFor={id}>{parameterText(control, item.values[key])}</output></label>
          {control.type === 'switch' ? <select id={id} value={item.values[key]} disabled={disabled} onChange={(event) => setValue(item, control, Number(event.target.value))}>
            {control.choices?.map((name, index) => <option key={name} value={control.min + index}>{name}</option>)}
          </select> : <input id={id} type="range" min={control.min} max={control.max} step="any" value={item.values[key]} disabled={disabled}
            aria-valuetext={parameterText(control, item.values[key])} onChange={(event) => setValue(item, control, Number(event.target.value))} />}
        </div>;
      })}</div>
    </section>
  </div>;
}
