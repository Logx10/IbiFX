import type { CSSProperties } from 'react';
import { gearImage, parameterKey, parameterText, type GearAsset, type GearParameter } from './catalog';

type Props = { gear: GearAsset; values: Record<string, number>; powered: boolean; bypassed?: boolean; grille?: boolean;
  disabled: boolean; onParameter: (control: GearParameter, value: number) => void; onPower: () => void };

function position(center: number[], width: number): CSSProperties {
  return { left: `${center[0] * 100}%`, top: `${center[1] * 100}%`, width: `${width * 100}%` };
}

// Só o objeto físico. A moldura e as ações pertencem ao editor que o contém.
export function GearModel({ gear, values, powered, bypassed, grille = true, disabled, onParameter, onPower }: Props) {
  return <div className="gear-art" data-bypassed={bypassed} style={{ aspectRatio: `${gear.W} / ${gear.H}` }}>
    <img className="gear-body" src={gearImage(gear, !grille && gear.category === 'Gabinetes' ? 'open' : 'body')} alt={gear.name} draggable={false} />
    {[...gear.controls, ...gear.decorations ?? []].filter((control) => control.center && control.width).map((control) => {
      const key = parameterKey(control);
      const value = control.decorative ? control.value : values[key];
      const ratio = (value - control.min) / (control.max - control.min);
      const center = [...control.center!];
      let image = typeof control.asset === 'string' ? gearImage(gear, control.asset, true) : gearImage(gear, 'knob');
      let rotation = -135 + ratio * 270;
      if (control.type === 'switch') {
        const name = Array.isArray(control.asset) ? control.asset[ratio < 0.5 ? 0 : 1] : ratio < 0.5 ? 'switch-left' : 'switch-right';
        image = gearImage(gear, name, true); rotation = 0;
      } else if (control.type === 'slider') {
        image = gearImage(gear, 'fader', true); center[1] -= (ratio - 0.5) * (control.travel ?? 0) / gear.H; rotation = 0;
      } else if (control.type === 'treadle') {
        image = gearImage(gear, ratio < 1 / 3 ? 'tread-heel' : ratio > 2 / 3 ? 'tread-toe' : 'tread-mid'); rotation = 0;
      }
      return <label key={key} className="gear-piece gear-control" style={position(center, control.width!)} title={control.decorative ? `${control.label}: ilustrativo` : `${control.label}: ${parameterText(control, value)}`}>
        <img src={image} alt="" draggable={false} style={{ transform: `rotate(${rotation}deg)` }} />
        {!control.decorative && <input type="range" aria-label={`${gear.name} — ${control.label}`} aria-valuetext={parameterText(control, value)}
          min={control.min} max={control.max} step={control.type === 'switch' ? 1 : 'any'} disabled={disabled} value={value}
          onChange={(event) => onParameter(control, Number(event.target.value))} />}
      </label>;
    })}
    {gear.statusLed && [gear.statusLed, ...gear.unlitLeds].map((center, index) => <img key={index} className="gear-piece gear-led" style={position(center, gear.ledDiameter!)} alt="" src={gearImage(gear, index === 0 && powered ? 'led-on' : 'led-off', true)} />)}
    {gear.footCenter && <button type="button" className="gear-piece gear-footswitch" style={position(gear.footCenter, gear.footWidth!)} aria-label={`Acionador de ${gear.name}`} aria-pressed={powered} onClick={onPower} disabled={disabled}><img src={gearImage(gear, 'footswitch', true)} alt="" draggable={false} /></button>}
    {gear.rockerCenter && <button type="button" className="gear-piece gear-footswitch" style={position(gear.rockerCenter, 30 / gear.W)} aria-label={`Power de ${gear.name}`} aria-pressed={powered} onClick={onPower} disabled={disabled}><img src={gearImage(gear, powered ? 'power-on' : 'power-off', true)} alt="" draggable={false} /></button>}
  </div>;
}
