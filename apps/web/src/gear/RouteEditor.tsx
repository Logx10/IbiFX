import { createRigItem, itemName, routeCatalog } from './catalog';
import { maxRigItems, type RigItem, type RigUpdate } from '../audio/rig';
import { addLane, laneBegin, laneEnd, laneName, maxLanes, removeItem, routeIds, sectionOf } from '../audio/routes';

type Props = {
  items: RigItem[]; item: RigItem; disabled: boolean; locked: boolean;
  onUpdate: (instanceId: string, changes: RigUpdate) => void;
  onChange: (items: RigItem[], select?: string) => void;
  onSelect: (instanceId: string) => void;
  onLibrary: () => void;
};

const defaults = Object.fromEntries(routeCatalog.find((route) => route.id === routeIds.split)!.controls
  .map((control) => [`${control.module}:${control.id}`, control.value]));
const decibels = (level: number) => level <= 0 ? '−∞ dB' : `${(20 * Math.log10(level)).toFixed(1).replace('-', '−')} dB`;
const panText = (pan: number) => Math.abs(pan) < 0.005 ? 'C' : `${pan < 0 ? 'L' : 'R'} ${Math.round(Math.abs(pan) * 100)}`;

// Mixer do trecho paralelo. Level, Pan, polaridade, mudo e solo mudam o
// áudio em execução. Acrescentar ou remover caminhos remonta o rig.
export function RouteEditor({ items, item, disabled, locked, onUpdate, onChange, onSelect, onLibrary }: Props) {
  const index = items.findIndex((entry) => entry.instanceId === item.instanceId);
  const section = sectionOf(items, index);
  if (!section) return null;
  const split = items[section.heads[0]];
  const withLane = addLane(items, split.instanceId, (gearId) => createRigItem(gearId));
  const set = (head: RigItem, key: string, value: number) => onUpdate(head.instanceId, { values: { [key]: value } });

  return <div className="gear-editor route-editor">
    <div className="gear-editor-toolbar">
      <h2>Caminhos paralelos<small>{section.heads.length} DE {maxLanes} · SAÍDA ESTÉREO</small></h2>
      <div className="gear-preview-actions">
        <button className="library-toggle" type="button" onClick={onLibrary}>Biblioteca</button>
        <button type="button" title="Novo caminho, mudo até receber um equipamento"
          disabled={locked || withLane === items || items.length >= maxRigItems}
          onClick={() => onChange(withLane, withLane[section.merge].instanceId)}>＋ Caminho</button>
        <button type="button" aria-label="Restaurar mixer dos caminhos" title="Level 0 dB, centro e polaridade normal" disabled={disabled}
          onClick={() => section.heads.forEach((head) => onUpdate(items[head].instanceId, { values: defaults }))}>↺</button>
        <button type="button" disabled={locked}
          onClick={() => onChange(removeItem(items, split.instanceId))}>Remover trecho</button>
      </div>
    </div>
    <div className="route-mixer" role="group" aria-label="Mixer dos caminhos">
      {section.heads.map((at, lane) => {
        const head = items[at];
        const contents = items.slice(laneBegin(section, lane), laneEnd(section, lane));
        const level = head.values['0:level'], pan = head.values['0:pan'], inverted = head.values['0:invert'] >= 0.5;
        const name = `Caminho ${laneName(lane)}`;
        return <section className="route-strip" key={head.instanceId} data-muted={head.bypassed} data-selected={head.instanceId === item.instanceId} aria-label={name}>
          <button type="button" className="route-strip-name" onClick={() => onSelect(head.instanceId)}>{name}</button>
          <ol className="route-lane" aria-label={`Equipamentos do ${name.toLowerCase()}`}>
            {contents.length ? contents.map((entry) => <li key={entry.instanceId}><button type="button" onClick={() => onSelect(entry.instanceId)}>{itemName(entry)}{entry.loop?.length ? ` + loop (${entry.loop.length})` : ''}</button></li>)
              : <li className="route-empty">Sinal seco · arraste um equipamento para cá</li>}
          </ol>
          <div className="route-toggles">
            <button type="button" aria-pressed={head.bypassed} disabled={disabled} onClick={() => onUpdate(head.instanceId, { bypassed: !head.bypassed })}>Mudo</button>
            <button type="button" className="route-solo" aria-pressed={!!head.solo} disabled={disabled} title="Ouvir só este caminho"
              onClick={() => onUpdate(head.instanceId, { solo: !head.solo })}>Solo</button>
            <button type="button" aria-pressed={inverted} aria-label={`Inverter polaridade do ${name.toLowerCase()}`} title="Polaridade 180°" disabled={disabled}
              onClick={() => set(head, '0:invert', inverted ? 0 : 1)}>Ø</button>
          </div>
          <label className="route-slider">Level<output>{decibels(level)}</output>
            <input type="range" min={0} max={2} step="any" value={level} disabled={disabled} aria-valuetext={decibels(level)}
              onChange={(event) => set(head, '0:level', Number(event.target.value))} onDoubleClick={() => set(head, '0:level', 1)} />
          </label>
          <label className="route-slider">Pan<output>{panText(pan)}</output>
            <input type="range" min={-1} max={1} step={0.01} value={pan} disabled={disabled} aria-valuetext={panText(pan)}
              onChange={(event) => set(head, '0:pan', Number(event.target.value))} onDoubleClick={() => set(head, '0:pan', 0)} />
          </label>
        </section>;
      })}
    </div>
    <p className="route-note">O mudo vale na hora, sem rampa. Depois do Merge, cada equipamento processa L e R com estado próprio.</p>
  </div>;
}
