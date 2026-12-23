import { lazy, Suspense, useEffect, useMemo, useRef, useState } from 'react';
import { parameterKey, parameterStep, parameterText, visibleControls, type GearAsset, type GearParameter } from './catalog';
import type { RigItem, RigUpdate } from '../audio/rig';
import { useElementSize } from '../useElementSize';
import { GearModel } from './GearModel';
import { ModelFileInput } from './ModelFileInput';
import { OversamplingSelect } from './OversamplingSelect';
import { maxZoom, useStageZoom } from './useStageZoom';
import type { Unit } from './three/stage';

// three.js e os modelos só baixam quando alguém abre o 3D.
const Rig3D = lazy(() => import('./Rig3D'));
type Entry = { item: RigItem; gear: GearAsset; position: string };

// Centro dos controles na arte: o "+" amplia mirando o painel.
function panelCenter(gear: GearAsset) {
  const placed = gear.controls.filter((control) => control.center && control.width);
  if (!placed.length) return { fx: 0.5, fy: 0.5 };
  const xs = placed.map((control) => control.center![0]), ys = placed.map((control) => control.center![1]);
  return { fx: (Math.min(...xs) + Math.max(...xs)) / 2, fy: (Math.min(...ys) + Math.max(...ys)) / 2 };
}

type Props = {
  gear: GearAsset; item: RigItem; inRig: boolean; position: string; onReturn?: () => void;
  rig: Entry[]; disabled: boolean; locked: boolean; canAdd: boolean;
  onUpdate: (instanceId: string, changes: RigUpdate) => void; onSelect: (instanceId: string) => void;
  onAdd: () => void; onLibrary: () => void;
  // O amp ou a caixa da prévia troca o do rig em vez de entrar como outro.
  swaps?: boolean;
  onStep?: (step: -1 | 1) => void;
};

export function GearPreview({ gear, item, inRig, position, onReturn, rig, disabled, locked, canAdd, onUpdate, onSelect, onAdd, onLibrary, swaps, onStep }: Props) {
  const dock = useRef<HTMLDivElement>(null);
  const [grille, setGrille] = useState(true);
  const [showControls, setShowControls] = useState(false);
  const [page, setPage] = useState(0);
  useEffect(() => setPage(0), [item.instanceId]);
  const [stageRef, stageSize] = useElementSize<HTMLDivElement>();
  const [mode, setMode] = useState<'2d' | '3d'>(() => localStorage.getItem('ibifx.mode') === '3d' ? '3d' : '2d');
  const [showValues, setShowValues] = useState(() => localStorage.getItem('ibifx.values') !== 'off');
  useEffect(() => localStorage.setItem('ibifx.mode', mode), [mode]);
  useEffect(() => localStorage.setItem('ibifx.values', showValues ? 'on' : 'off'), [showValues]);
  const zoomTarget = useRef<HTMLDivElement>(null);
  const pedals = rig.filter((entry) => entry.gear.category === 'Pedais');
  const { zoom, zoomTo, panHandlers } = useStageZoom(stageRef, zoomTarget, `${item.instanceId}:${mode}`);
  const perPage = stageSize.width >= 900 ? 8 : stageSize.width >= 640 ? 6 : stageSize.width >= 400 ? 4 : 2;
  const controls = visibleControls(gear, item);
  const pages = Math.max(1, Math.ceil(controls.length / perPage));
  const currentPage = Math.min(page, pages - 1);
  const board = inRig && gear.category === 'Pedais';
  const gap = Math.min(18, Math.max(4, stageSize.width / Math.max(1, pedals.length * 8))) * zoom;
  const boardScale = zoom * Math.max(0, Math.min(
    (stageSize.width - Math.max(0, pedals.length - 1) * gap) / Math.max(1, pedals.reduce((sum, entry) => sum + entry.gear.W, 0)),
    (stageSize.height - 40) / Math.max(1, ...pedals.map((entry) => entry.gear.H)),
  ));
  const artWidth = zoom * Math.max(0, Math.min(stageSize.width, stageSize.height * gear.W / gear.H));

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
  // O 3D mostra o rig inteiro; uma prévia da biblioteca aparece sozinha.
  const units = useMemo<Unit[]>(() => (inRig ? rig : [{ item, gear, position }]).map(({ item: target, gear: asset }) =>
    ({ id: target.instanceId, gear: asset, values: target.values, powered: powered(target, asset) })), [inRig, rig, item, gear, position]);
  const itemFor = (unit: Unit) => rig.find((entry) => entry.item.instanceId === unit.id)?.item ?? (unit.id === item.instanceId ? item : undefined);

  return <div className="gear-editor">
    <div className="gear-editor-toolbar">
      <h2 title={gear.name + ' · ' + position}>
        {onReturn && <button className="preview-back" type="button" onClick={onReturn} aria-label="Voltar ao rig" title="Voltar ao rig">←<span> Voltar ao rig</span></button>}
        <span>{gear.name}</span>
        {onStep && <span className="model-step" role="group" aria-label="Trocar o modelo">
          <button type="button" aria-label="Modelo anterior" title="Modelo anterior" onClick={() => onStep(-1)}>▲</button>
          <button type="button" aria-label="Próximo modelo" title="Próximo modelo" onClick={() => onStep(1)}>▼</button>
        </span>}
        <small data-preview={!inRig}>{position}{item.bypassed ? ' · Bypass' : ''}</small>
      </h2>
      <div className="gear-preview-actions">
        <button className="library-toggle" type="button" onClick={onLibrary}>Biblioteca</button>
        <div className="mode-switch" role="group" aria-label="Vista do equipamento">
          <button type="button" aria-pressed={mode === '2d'} title="Painel 2D" onClick={() => setMode('2d')}>2D</button>
          <button type="button" aria-pressed={mode === '3d'} title="Rig em 3D" onClick={() => setMode('3d')}>3D</button>
        </div>
        <OversamplingSelect item={item} name={gear.name} locked={locked} onUpdate={onUpdate} />
        {!(inRig && swaps) && (() => {
          // Amp e caixa não se duplicam: a prévia troca o do rig.
          const label = inRig ? 'Duplicar no fim da cadeia' : swaps ? 'Trocar no rig' : 'Adicionar ao rig';
          return <button type="button" className={inRig ? undefined : 'add-preview'} aria-label={label}
            title={locked ? 'Aguarde o áudio…' : label} disabled={!canAdd} onClick={onAdd}>
            {swaps ? '⇄' : '＋'}<span> {inRig ? 'Duplicar' : label}</span></button>;
        })()}
        {gear.category === 'Gabinetes' && <button type="button" aria-label={grille ? 'Mostrar falantes' : 'Mostrar grade'} title={grille ? 'Mostrar falantes' : 'Mostrar grade'} aria-pressed={!grille} onClick={() => setGrille(!grille)}>◉</button>}
        <button type="button" aria-label={item.bypassed ? 'Reativar equipamento' : 'Bypass do equipamento'} title="Bypass" aria-pressed={item.bypassed} disabled={disabled} onClick={() => onUpdate(item.instanceId, { bypassed: !item.bypassed })}>⏻</button>
        <button type="button" aria-label="Restaurar controles" title="Restaurar controles" disabled={disabled} onClick={() => onUpdate(item.instanceId, { values: Object.fromEntries(gear.controls.map((control) => [parameterKey(control), control.value])), bypassed: false })}>↺</button>
        <button type="button" aria-expanded={showControls} aria-controls="equipment-controls" onClick={() => setShowControls(!showControls)}>Controles</button>
      </div>
    </div>
    <div className="gear-stage-frame">
    <div className="gear-stage" ref={stageRef} data-mode={mode} data-zoomed={mode === '2d' && zoom > 1} {...(mode === '2d' ? panHandlers : {})}>
      {mode === '3d' ? <Suspense fallback={<p className="stage3d-status">Carregando o 3D…</p>}>
        <Rig3D units={units} selected={item.instanceId} disabled={disabled}
          onParameter={(unit, control, value) => { const target = itemFor(unit); if (target) setValue(target, control, value); }}
          onPower={(unit) => { const target = itemFor(unit); if (target) togglePower(target, unit.gear); }}
          onSelect={(unit) => { if (inRig && unit.id !== item.instanceId) onSelect(unit.id); }} />
      </Suspense> : <div className="gear-zoom">{board ? <div className="pedalboard-models" style={{ gap }} role="group" aria-label="Pedaleira">
        {pedals.map(({ item: pedal, gear: asset, position: place }) => <div className="pedal-unit" key={pedal.instanceId} style={{ width: asset.W * boardScale }}>
          <div className="model-card" data-selected={pedal.instanceId === item.instanceId} role="group" aria-label={asset.name}
            ref={pedal.instanceId === item.instanceId ? zoomTarget : undefined}
            onPointerDownCapture={() => onSelect(pedal.instanceId)} onFocusCapture={() => onSelect(pedal.instanceId)}>
            <GearModel gear={asset} instanceId={pedal.instanceId} values={pedal.values} powered={powered(pedal, asset)} bypassed={pedal.bypassed} disabled={disabled} showValues={showValues}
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
      </div> : <div className="model-card single-model" style={{ width: artWidth }} ref={zoomTarget}>
        <GearModel key={item.instanceId} instanceId={inRig ? item.instanceId : undefined} dock={dock} oversampling={item.oversampling} gear={gear} values={item.values} powered={powered(item, gear)} bypassed={item.bypassed} grille={grille} disabled={disabled} showValues={showValues}
          onParameter={(control, value) => setValue(item, control, value)} onPower={() => togglePower(item, gear)} />
      </div>}</div>}
    </div>
    {mode === '2d' && <div className="stage-zoom" role="group" aria-label="Zoom do equipamento">
      <button type="button" aria-pressed={showValues} onClick={() => setShowValues(!showValues)}
        title={showValues ? 'Esconder os valores sob os controles' : 'Mostrar os valores sob os controles'}>Valores</button>
      <button type="button" aria-label="Afastar" title="Afastar (Ctrl/⌘ + roda)" disabled={zoom <= 1} onClick={() => zoomTo(zoom / 1.4, panelCenter(gear))}>−</button>
      <button type="button" className="stage-zoom-level" title="Encaixar no palco" disabled={zoom <= 1} onClick={() => zoomTo(1)}>{Math.round(zoom * 100)}%</button>
      <button type="button" aria-label="Aproximar do painel" title="Aproximar do painel (Ctrl/⌘ + roda ou pinça)" disabled={zoom >= maxZoom} onClick={() => zoomTo(zoom * 1.4, panelCenter(gear))}>＋</button>
    </div>}
    </div>
    {gear.meter && <div ref={dock} />}
    <ModelFileInput key={item.instanceId} gear={gear} item={item} locked={locked} onChange={(file) => onUpdate(item.instanceId, { file })}
      onSecondMic={(micB) => onUpdate(item.instanceId, { micB, micBName: undefined })}
      onMicColor={(micColor) => onUpdate(item.instanceId, { micColor, micColorName: undefined })} />
    <section className="gear-inspector" id="equipment-controls" hidden={!showControls} aria-label={`Controles de ${gear.name}`}>
      <div className="parameter-heading"><span>{gear.id === 'stomp.chrome-wah' ? 'Depth e Range ilustrativos · ajuste Pedal e Resonance' : gear.name}</span><div className="pagination"><button type="button" aria-label="Página anterior dos controles" disabled={currentPage === 0} onClick={() => setPage(currentPage - 1)}>‹</button><span>{currentPage + 1}/{pages}</span><button type="button" aria-label="Próxima página dos controles" disabled={currentPage === pages - 1} onClick={() => setPage(currentPage + 1)}>›</button></div></div>
      <div className="gear-parameters" style={{ gridTemplateColumns: `repeat(${perPage}, minmax(0, 1fr))` }}>{controls.slice(currentPage * perPage, (currentPage + 1) * perPage).map((control) => {
        const key = parameterKey(control);
        const id = `preview-${item.instanceId}-${key}`;
        return <div className="gear-parameter" key={key}>
          <label htmlFor={id}><span title={control.label}>{control.label}</span><output htmlFor={id}>{parameterText(control, item.values[key])}</output></label>
          {control.type === 'switch' ? <select id={id} value={item.values[key]} disabled={disabled} onChange={(event) => setValue(item, control, Number(event.target.value))}>
            {control.choices?.map((name, index) => <option key={name} value={control.min + index}>{name}</option>)}
          </select> : <input id={id} type="range" min={control.min} max={control.max} step={parameterStep(control)} value={item.values[key]} disabled={disabled}
            aria-valuetext={parameterText(control, item.values[key])} onChange={(event) => setValue(item, control, Number(event.target.value))} />}
        </div>;
      })}</div>
    </section>
  </div>;
}
