import { LiveDisplay } from './display/LiveDisplay';
import { StudioDisplays } from './StudioDisplays';
import { useRef, useState, type CSSProperties, type RefObject } from 'react';
import { createPortal } from 'react-dom';
import { dragValue } from './workspace';
import { gearImage, parameterKey, parameterStep, parameterText, type GearAsset, type GearParameter } from './catalog';

type Props = { gear: GearAsset; values: Record<string, number>; powered: boolean; bypassed?: boolean; grille?: boolean;
  // Item do rig: os visores da Série 04 leem a redução de ganho dele.
  instanceId?: string;
  dock?: RefObject<HTMLDivElement | null>; oversampling?: number; showValues?: boolean;
  disabled: boolean; onParameter: (control: GearParameter, value: number) => void; onPower: () => void };

function position(center: number[], width: number): CSSProperties {
  return { left: `${center[0] * 100}%`, top: `${center[1] * 100}%`, width: `${width * 100}%` };
}

// Só o objeto físico. A moldura e as ações pertencem ao editor que o contém.
export function GearModel({ dock, oversampling, showValues, instanceId, gear, values, powered, bypassed, grille = true, disabled, onParameter, onPower }: Props) {
  const drag = useRef<{ pointer: number; y: number; x: number; value: number } | null>(null);
  const [tip, setTip] = useState<{ control: GearParameter; left: number; top: number }>();
  function showValue(target: HTMLElement, control: GearParameter) {
    const rect = target.getBoundingClientRect();
    setTip({ control, left: Math.max(90, Math.min(window.innerWidth - 90, rect.left + rect.width / 2)),
      top: rect.top > 86 ? rect.top - 8 : rect.bottom + 80 });
  }
  return <div className="gear-art" data-bypassed={bypassed} style={{ aspectRatio: `${gear.W} / ${gear.H}` }}>
    {tip && values[parameterKey(tip.control)] !== undefined && createPortal(
      <div className="gear-value" style={{ left: tip.left, top: tip.top }} aria-hidden="true">
        {tip.control.label} <strong>{parameterText(tip.control, values[parameterKey(tip.control)])}</strong>
        {tip.control.type !== 'switch' && !disabled && <small>Shift · ajuste fino<br />Duplo clique · restaurar</small>}
      </div>, document.body)}
    {/* O compressor usa a base sem ponteiro: o ponteiro é desenhado e anda. */}
    <img className="gear-body" src={gearImage(gear, !grille && gear.category === 'Gabinetes' ? 'open' : gear.needle ? 'body-sem-ponteiro' : 'body')} alt={gear.name} draggable={false} />
    {gear.meter && gear.probe && <LiveDisplay gear={gear} values={values} on={powered} dock={dock} oversampling={oversampling} />}
    {(gear.series === 'serie-04' || (gear.series === 'serie-05' && gear.needle)) && <StudioDisplays gear={gear} values={values} instanceId={instanceId} powered={powered}
      disabled={disabled} onParameter={onParameter} />}
    {[...gear.controls, ...gear.decorations ?? []].filter((control) => control.center && control.width).map((control) => {
      const key = parameterKey(control);
      const value = control.decorative ? control.value : values[key];
      const ratio = (value - control.min) / (control.max - control.min);
      const center = [...control.center!];
      let image = typeof control.asset === 'string' ? gearImage(gear, control.asset, true) : gearImage(gear, 'knob');
      let rotation = -135 + ratio * 270;
      if (control.type === 'switch') {
        const name = Array.isArray(control.asset) ? control.asset[Math.round(Math.max(0, Math.min(1, ratio)) * (control.asset.length - 1))] : ratio < 0.5 ? 'switch-left' : 'switch-right';
        image = gearImage(gear, name, true); rotation = 0;
      } else if (control.type === 'slider') {
        image = gearImage(gear, 'fader', true); center[1] -= (ratio - 0.5) * (control.travel ?? 0) / gear.H; rotation = 0;
      } else if (control.type === 'treadle') {
        image = gearImage(gear, ratio < 1 / 3 ? 'tread-heel' : ratio > 2 / 3 ? 'tread-toe' : 'tread-mid'); rotation = 0;
      }
      const relative = !disabled && !control.decorative && control.type !== 'switch';
      return <label key={key} className="gear-piece gear-control" style={position(center, control.width!)}
        data-relative={relative}
        onPointerEnter={(event) => { if (!control.decorative && !drag.current) showValue(event.currentTarget, control); }}
        onPointerLeave={() => { if (!drag.current) setTip(undefined); }}
        onFocus={(event) => showValue(event.currentTarget, control)}
        onBlur={() => setTip(undefined)}
        onPointerDown={(event) => {
          if (!relative || !event.isPrimary || event.button !== 0) return;
          event.preventDefault();
          event.currentTarget.querySelector('input')?.focus({ preventScroll: true });
          event.currentTarget.setPointerCapture(event.pointerId);
          drag.current = { pointer: event.pointerId, x: event.clientX, y: event.clientY, value };
          showValue(event.currentTarget, control);
        }}
        onPointerMove={(event) => {
          const gesture = drag.current;
          if (!relative || !gesture || gesture.pointer !== event.pointerId) return;
          const dx = event.clientX - gesture.x, dy = gesture.y - event.clientY;
          gesture.x = event.clientX; gesture.y = event.clientY;
          gesture.value = dragValue(gesture.value, control.min, control.max, Math.abs(dy) >= Math.abs(dx) ? dy : dx, event.shiftKey);
          // Acumule a fração do gesto para que movimentos lentos também avancem.
          onParameter(control, parameterStep(control) === 1 ? Math.round(gesture.value) : gesture.value);
        }}
        onPointerUp={(event) => {
          if (drag.current?.pointer !== event.pointerId) return;
          drag.current = null;
          if (event.pointerType !== 'mouse' || !event.currentTarget.matches(':hover')) setTip(undefined);
        }}
        onLostPointerCapture={(event) => {
          if (drag.current?.pointer === event.pointerId) { drag.current = null; setTip(undefined); }
        }}
        onClick={(event) => { if (relative) event.preventDefault(); }}
        onDoubleClick={() => { if (relative) onParameter(control, control.value); }}
        title={control.decorative ? `${control.label}: ilustrativo` : undefined}>
        <img src={image} alt="" draggable={false} style={{ transform: `rotate(${rotation}deg)` }} />
        {showValues && !control.decorative && control.switchStyle !== 'toggle' && <span className="gear-chip" data-above={gear.chipAbove && control.type !== 'switch' || undefined} aria-hidden="true">{parameterText(control, value)}</span>}
        {!control.decorative && <input type="range" aria-label={`${gear.name} — ${control.label}`} aria-valuetext={parameterText(control, value)}
          min={control.min} max={control.max} step={parameterStep(control)} disabled={disabled} value={value}
          onChange={(event) => onParameter(control, Number(event.target.value))} />}
      </label>;
    })}
    {gear.statusLed && [gear.statusLed, ...gear.unlitLeds].map((center, index) => <img key={index} className="gear-piece gear-led" style={position(center, gear.ledDiameter!)} alt="" src={gearImage(gear, index === 0 && powered ? 'led-on' : 'led-off', true)} />)}
    {gear.footCenter && <button type="button" className="gear-piece gear-footswitch" style={position(gear.footCenter, gear.footWidth!)} aria-label={`Acionador de ${gear.name}`} aria-pressed={powered} onClick={onPower} disabled={disabled}><img src={gearImage(gear, 'footswitch', true)} alt="" draggable={false} /></button>}
    {gear.rockerCenter && <button type="button" className="gear-piece gear-footswitch" style={position(gear.rockerCenter, 30 / gear.W)} aria-label={`Power de ${gear.name}`} aria-pressed={powered} onClick={onPower} disabled={disabled}><img src={gearImage(gear, powered ? 'power-on' : 'power-off', true)} alt="" draggable={false} /></button>}
  </div>;
}
