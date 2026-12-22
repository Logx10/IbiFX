import { memo, useEffect, useMemo, useRef, useState, type CSSProperties, type DragEvent, type KeyboardEvent, type PointerEvent } from 'react';
import { createRigItem, gearCatalog, gearImage, itemName, loopRules, plainCatalog } from './catalog';
import { countItems, findItem, maxRigItems, needsFile, parentOf, type RigItem } from '../audio/rig';
import { addLane, canMove, insertSection, isRoute, laneName, maxLanes, moveBy, moveToSlot, removeItem, routeIds,
  sectionOf, type Target } from '../audio/routes';
import { CARD, chainLayout, nearestSlot, ROW, TAB, Y, type Placed } from './chainLayout';
import { useElementSize } from '../useElementSize';

export const gearDragType = 'application/x-ibifx-gear';
type Props = {
  items: RigItem[];
  selectedId: string | null;
  locked: boolean;
  onSelect: (instanceId: string) => void;
  onChange: (items: RigItem[], select?: string) => void;
  onInsert: (gearId: string, target: Target) => void;
  dropRequest?: { token: number; gearId: string; x: number; y: number };
  externalDragging?: boolean;
};

// Um quadro fixo, como uma pedaleira montada: cada caminho é uma faixa de
// cor, a cadeia cabe no painel e nada se move sozinho. Arrastar um bloco
// mostra onde ele vai entrar; soltar no mesmo lugar não muda nada.
const WIDTH = 94;
const ROUTE = 40;
const END = 38;
const PAD = 14;
// Identidade visual: o fio principal em cinza quente, as vias em dourado,
// cobre e azul aço (tons envelhecidos, que convivem com o marfim).
const laneColors = ['#c7b08a', '#c4835e', '#7e9bb5'];
const mainColor = '#9d978a';

type Box = { left: number; right: number; cx: number; cy: number; top: number; bottom: number };
function boxAt(x: number, y: number, width: number, route: boolean): Box {
  const left = x + (route ? (WIDTH - ROUTE) / 2 : 0);
  const cy = y + CARD / 2;
  return { left, right: left + width, cx: left + width / 2, cy, top: route ? cy - ROUTE / 2 : y, bottom: route ? cy + ROUTE / 2 : y + CARD };
}
const boxOf = (entry: Placed) => {
  const route = entry.kind === 'item' && isRoute(entry.item.gearId);
  return boxAt(entry.x, entry.kind === 'tab' ? entry.y - CARD - 4 : entry.y, route ? ROUTE : WIDTH, route);
};

// Linha em degrau com cantos arredondados: segue na altura de quem sai,
// sobe ou desce perto de quem recebe e entra pela esquerda. Do Split para
// um caminho de baixo, a linha desce reta.
function wire(from: Box, to: Box): string {
  if (Math.abs(from.cx - to.cx) < 1) return `M${from.cx},${from.bottom} V${to.top}`;
  const x1 = from.right;
  const x2 = to.left;
  if (Math.abs(from.cy - to.cy) < 1) return `M${x1},${from.cy} H${x2}`;
  const turn = Math.max(x1 + 8, x2 - 16);
  const r = Math.min(8, Math.abs(to.cy - from.cy) / 2, Math.abs(turn - x1), Math.abs(x2 - turn));
  const dir = to.cy > from.cy ? 1 : -1;
  return `M${x1},${from.cy} H${turn - r} Q${turn},${from.cy} ${turn},${from.cy + dir * r}`
    + ` V${to.cy - dir * r} Q${turn},${to.cy} ${turn + r},${to.cy} H${x2}`;
}

function routeText(items: RigItem[], index: number) {
  const item = items[index];
  if (item.gearId === routeIds.merge) return 'Merge: os caminhos voltam a um';
  const lane = sectionOf(items, index)?.heads.indexOf(index) ?? 0;
  return `${item.gearId === routeIds.split ? 'Split · caminho' : 'Caminho'} ${laneName(Math.max(0, lane))}${item.bypassed ? ' (mudo)' : ''}`;
}

type Drag = { id: string; gearId: string; startX: number; startY: number; x: number; y: number; active: boolean };

function ChainBoard({ items, selectedId, locked, onSelect, onChange, onInsert, dropRequest, externalDragging }: Props) {
  const [viewRef, size] = useElementSize<HTMLDivElement>();
  const stage = useRef<HTMLDivElement>(null);
  const layout = useMemo(() => chainLayout(items, loopRules.hasLoop), [items]);
  const [drag, setDrag] = useState<Drag | null>(null);
  const [hover, setHover] = useState<{ x: number; y: number } | null>(null);
  const handledDrop = useRef<number | null>(null);
  const count = countItems(items);

  const tabs = layout.placed.some((entry) => entry.kind === 'tab') ? TAB + 6 : 0;
  const stageWidth = layout.outputX + END + PAD * 2;
  const stageHeight = Y + (layout.rows - 1) * ROW + CARD + tabs + PAD * 2;
  // Cabe na largura e na altura; abaixo de 55% a cadeia rola na horizontal.
  const scale = size.width && size.height
    ? Math.max(0.55, Math.min(1.15, (size.width - 8) / stageWidth, (size.height - 8) / stageHeight)) : 1;

  const placedById = useMemo(() => new Map(layout.placed.map((entry) => [entry.id, entry])), [layout]);
  const input = boxAt(0, Y, END, false);
  const output = boxAt(layout.outputX, Y, END, false);
  const boxFor = (id: string) => id === 'input' ? input : id === 'output' ? output : boxOf(placedById.get(id)!);
  const wires = layout.edges.map(([from, to]) => {
    const source = placedById.get(from);
    const target = placedById.get(to);
    // Antes do Split e depois do Merge, a linha principal; entre eles, a cor
    // do caminho.
    const lane = !target || target.item.gearId === routeIds.split ? undefined
      : target.item.gearId === routeIds.merge ? source?.lane : target.lane ?? source?.lane;
    return { key: `${from}:${to}`, d: wire(boxFor(from), boxFor(to)),
      color: lane === undefined ? mainColor : laneColors[lane] ?? mainColor };
  });

  const toStage = (clientX: number, clientY: number) => {
    const rect = stage.current!.getBoundingClientRect();
    return { x: (clientX - rect.left) / scale - PAD, y: (clientY - rect.top) / scale - PAD };
  };
  // O cursor fica no centro do bloco; os pontos usam o canto superior esquerdo.
  const slotAt = (point: { x: number; y: number }, gearId: string) =>
    nearestSlot(layout, { x: point.x - WIDTH / 2, y: point.y - CARD / 2 }, loopRules.loopable(gearId));
  const marker = (point: { x: number; y: number }, gearId: string) => {
    const target = slotAt(point, gearId);
    return layout.slots.find((slot) => slot.index === target.index && slot.loop === target.loop);
  };

  useEffect(() => {
    if (!dropRequest || handledDrop.current === dropRequest.token) return;
    handledDrop.current = dropRequest.token;
    const bounds = viewRef.current?.getBoundingClientRect();
    if (locked || !bounds || !stage.current || dropRequest.x < bounds.left || dropRequest.x > bounds.right
      || dropRequest.y < bounds.top || dropRequest.y > bounds.bottom) return;
    // A biblioteca pode cobrir parte da cadeia em telas estreitas.
    const target = document.elementFromPoint(dropRequest.x, dropRequest.y);
    if (!target || !viewRef.current?.contains(target)) return;
    onInsert(dropRequest.gearId, slotAt(toStage(dropRequest.x, dropRequest.y), dropRequest.gearId));
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [dropRequest, locked, onInsert, viewRef, layout, scale]);

  // Arrasto próprio: sem seleção de texto e sem mover a tela. Um clique só
  // seleciona; passar de 5 px vira arrasto. Os ouvintes entram já no toque,
  // para um arrasto rápido não terminar antes de a tela redesenhar.
  const latest = useRef({ items, layout, scale, locked, onChange });
  latest.current = { items, layout, scale, locked, onChange };
  const stopDrag = useRef<(() => void) | null>(null);
  useEffect(() => () => stopDrag.current?.(), []);
  function press(event: PointerEvent, entry: Placed) {
    if (event.button !== 0) return;
    event.preventDefault();
    (event.currentTarget as HTMLElement).focus({ preventScroll: true });
    if (entry.kind !== 'item') { if (entry.loopOf) onSelect(entry.loopOf); return; }
    onSelect(entry.id);
    if (locked || isRoute(entry.item.gearId) || !canMove(items, entry.id)) return;
    stopDrag.current?.();
    const origin = toStage(event.clientX, event.clientY);
    let current: Drag = { id: entry.id, gearId: entry.item.gearId, startX: origin.x, startY: origin.y, ...origin, active: false };
    const move = (moved: globalThis.PointerEvent) => {
      const point = toStage(moved.clientX, moved.clientY);
      current = { ...current, ...point,
        active: current.active || Math.hypot(point.x - current.startX, point.y - current.startY) * latest.current.scale > 5 };
      if (current.active) setDrag(current);
    };
    const finish = () => {
      window.removeEventListener('pointermove', move);
      window.removeEventListener('pointerup', up);
      window.removeEventListener('pointercancel', finish);
      window.removeEventListener('keydown', cancel);
      stopDrag.current = null;
      setDrag(null);
    };
    const up = (released: globalThis.PointerEvent) => {
      move(released);
      finish();
      const { items: rig, locked: busy, onChange: change } = latest.current;
      if (!current.active || busy) return;
      const next = moveToSlot(rig, current.id, slotAt(toStage(released.clientX, released.clientY), current.gearId), loopRules);
      if (next !== rig) change(next);
    };
    const cancel = (key: globalThis.KeyboardEvent) => { if (key.key === 'Escape') finish(); };
    window.addEventListener('pointermove', move);
    window.addEventListener('pointerup', up);
    window.addEventListener('pointercancel', finish);
    window.addEventListener('keydown', cancel);
    stopDrag.current = finish;
  }

  function keys(event: KeyboardEvent, entry: Placed) {
    const id = entry.kind === 'item' ? entry.id : entry.loopOf;
    if (!id) return;
    if (event.key === 'Enter' || event.key === ' ') { event.preventDefault(); onSelect(id); }
    else if (event.key === 'ArrowLeft' || event.key === 'ArrowRight') {
      event.preventDefault();
      if (!locked && entry.kind === 'item' && canMove(items, id)) {
        onSelect(id); onChange(moveBy(items, id, event.key === 'ArrowLeft' ? -1 : 1, loopRules));
      }
    }
  }

  function over(event: DragEvent) {
    if (locked || count >= maxRigItems || !event.dataTransfer.types.includes(gearDragType)) return;
    event.preventDefault();
    event.dataTransfer.dropEffect = 'copy';
    setHover(toStage(event.clientX, event.clientY));
  }
  function drop(event: DragEvent) {
    event.preventDefault();
    setHover(null);
    if (locked || count >= maxRigItems) return;
    const id = event.dataTransfer.getData(gearDragType);
    if (!gearCatalog.some((gear) => gear.id === id) && !plainCatalog.some((plain) => plain.id === id)) return;
    onInsert(id, slotAt(toStage(event.clientX, event.clientY), id));
  }

  // O tipo do equipamento da biblioteca só é lido no drop: até lá, o ponto
  // mostrado é o da cadeia principal.
  const insertion = drag?.active ? marker(drag, drag.gearId) : hover ? marker(hover, '') : undefined;
  const dragged = drag?.active ? placedById.get(drag.id) : undefined;

  return <div className="chain-view" ref={viewRef} data-rows={layout.rows} data-drag-over={Boolean(hover) || externalDragging}
    data-dragging={Boolean(dragged)} onDragOver={over} onDrop={drop}
    onDragLeave={(event) => { if (!event.currentTarget.contains(event.relatedTarget as globalThis.Node | null)) setHover(null); }}>
    <div className="chain-stage" ref={stage} style={{ width: stageWidth * scale, height: stageHeight * scale }}>
      <div className="chain-stage-inner" style={{ width: stageWidth, height: stageHeight, transform: `scale(${scale})` }}>
        <div className="chain-origin" style={{ left: PAD, top: PAD }}>
          {layout.frames.map(({ amp, x, y, width }) => <div key={amp} className="chain-loop-frame" aria-hidden="true"
            style={{ left: x, top: y, width, height: CARD + 20 }}><span>LOOP</span></div>)}
          <svg className="chain-wires" width={stageWidth} height={stageHeight} aria-hidden="true">
            {wires.map((entry) => <path key={entry.key} d={entry.d} stroke={entry.color} />)}
          </svg>
          <div className="chain-end" style={{ left: 0, top: Y }} aria-hidden="true">IN</div>
          <div className="chain-end" style={{ left: layout.outputX, top: Y }} aria-hidden="true">OUT</div>
          {layout.placed.map((entry) => <Block key={entry.id} entry={entry} items={items} selected={entry.id === selectedId}
            dragging={dragged?.id === entry.id} locked={locked} onPress={press} onKey={keys} />)}
          {insertion && <i className="chain-insert" style={{ left: insertion.x + WIDTH / 2 - 2, top: insertion.y - 4, height: CARD + 8 }} />}
          {dragged && drag && <div className="chain-ghost" style={{ left: drag.x - WIDTH / 2, top: drag.y - CARD / 2 }} aria-hidden="true">
            <BlockBody entry={dragged} /></div>}
        </div>
      </div>
    </div>
  </div>;
}

function BlockBody({ entry }: { entry: Placed }) {
  const gear = gearCatalog.find((candidate) => candidate.id === entry.item.gearId);
  const text = `${entry.label}${entry.loopOf ? '' : '.'} ${gear ? itemName(entry.item)
    : plainCatalog.find((candidate) => candidate.id === entry.item.gearId)?.name ?? itemName(entry.item)}`;
  return gear ? <><img src={gearImage(gear, gear.series === 'serie-01' ? 'thumb' : 'preview')} alt="" draggable={false} /><span>{text}</span></>
    : <span>{text}</span>;
}

const Block = memo(function Block({ entry, items, selected, dragging, locked, onPress, onKey }: {
  entry: Placed; items: RigItem[]; selected: boolean; dragging: boolean; locked: boolean;
  onPress: (event: PointerEvent, entry: Placed) => void; onKey: (event: KeyboardEvent, entry: Placed) => void;
}) {
  const { item } = entry;
  const name = itemName(item);
  const common = { onPointerDown: (event: PointerEvent) => onPress(event, entry), onKeyDown: (event: KeyboardEvent) => onKey(event, entry) };
  if (entry.kind === 'tab') return <button type="button" className="chain-loop-tab" style={{ left: entry.x, top: entry.y }}
    title={`Solte um efeito para o loop do ${name}`} {...common}>＋ LOOP</button>;
  if (entry.kind === 'return') return <button type="button" className="chain-loop-return" data-bypassed={item.bypassed}
    style={{ left: entry.x, top: entry.y }} title={`Potência do ${name}, depois do loop`} {...common}>POTÊNCIA</button>;
  const index = items.indexOf(item);
  const box = boxOf(entry);
  const style = { left: box.left, top: box.top };
  const flags = `${item.bypassed && !isRoute(item.gearId) ? ' — bypass' : ''}${needsFile(item) ? ' — falta escolher o arquivo' : ''}${item.solo ? ' — solo' : ''}`;
  if (isRoute(item.gearId)) {
    const text = routeText(items, index);
    const lane = sectionOf(items, index)?.heads.indexOf(index) ?? -1;
    return <button type="button" className="chain-route" data-kind={item.gearId.slice(6)} data-selected={selected}
      data-bypassed={item.bypassed} data-solo={item.solo}
      style={{ ...style, '--lane': item.gearId === routeIds.merge ? mainColor : laneColors[Math.max(0, lane)] } as CSSProperties}
      aria-label={`${entry.label}. ${text}${flags}`} title={text} {...common}>
      {item.solo && <b className="chain-badge is-solo" aria-hidden="true">S</b>}
      {item.gearId === routeIds.branch ? laneName(Math.max(0, lane))
        : <svg viewBox="0 0 24 24" aria-hidden="true">{item.gearId === routeIds.split
          ? <path d="M3 12h5M8 12c4 0 4-6 8-6h5M8 12c4 0 4 6 8 6h5" /> : <path d="M3 6h5c4 0 4 6 8 6h5M3 18h5c4 0 4-6 8-6" />}</svg>}
    </button>;
  }
  const gear = gearCatalog.find((candidate) => candidate.id === item.gearId);
  return <button type="button" className={gear ? 'chain-asset' : 'chain-plain'} data-selected={selected} data-dragging={dragging}
    data-bypassed={item.bypassed} data-missing={needsFile(item)} data-solo={item.solo} data-movable={!locked}
    style={style} aria-label={`${entry.label}${entry.loopOf ? '' : '.'} ${name}${entry.loopOf ? ' · loop' : ''}${flags}`}
    title={name + flags} {...common}>
    {needsFile(item) && <b className="chain-badge" aria-hidden="true">!</b>}
    {item.solo && <b className="chain-badge is-solo" aria-hidden="true">S</b>}
    <BlockBody entry={entry} />
  </button>;
});

// Painel da cadeia: à esquerda as ações de estrutura, como numa pedaleira
// (caminhos paralelos, mover e remover); à direita o quadro.
export function ChainCanvas(props: Props) {
  const { items, selectedId, locked, onChange } = props;
  const selected = selectedId ? findItem(items, selectedId) : undefined;
  const count = countItems(items);
  // Um efeito do loop conta como o amp dele para o Split.
  const selectedTop = selectedId ? (parentOf(items, selectedId)?.instanceId ?? selectedId) : null;
  const selectedIndex = items.findIndex((item) => item.instanceId === selectedTop);
  const section = selectedIndex >= 0 ? sectionOf(items, selectedIndex) : undefined;
  const insertAt = selectedIndex < 0 ? items.length : (section?.merge ?? selectedIndex) + 1;
  const make = (gearId: string) => createRigItem(gearId);
  const withSection = insertSection(items, insertAt, make);
  const withLane = section ? addLane(items, items[section.heads[0]].instanceId, make) : items;
  const before = selectedId ? moveBy(items, selectedId, -1, loopRules) : items;
  const after = selectedId ? moveBy(items, selectedId, 1, loopRules) : items;
  const removed = selectedId ? removeItem(items, selectedId) : items;
  return <section className="chain-panel" aria-label="Cadeia de sinal">
    <div className="chain-rail" role="toolbar" aria-label="Estrutura da cadeia" aria-orientation="vertical">
      <span className="chain-count" title="Equipamentos na cadeia">{count}/{maxRigItems}</span>
      <button type="button" disabled={locked || withSection === items} title="Dividir em dois caminhos depois do selecionado"
        aria-label="Dividir em dois caminhos" onClick={() => onChange(withSection, withSection[insertAt].instanceId)}>
        <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 12h6M8 12c4 0 4-6 8-6h6M8 12c4 0 4 6 8 6h6" /></svg></button>
      <button type="button" disabled={locked || withLane === items}
        title={section ? `Mais um caminho neste trecho (até ${maxLanes})` : 'Selecione algo num trecho paralelo para somar um caminho'}
        aria-label="Adicionar caminho" onClick={() => onChange(withLane)}>
        <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 12h20M8 12c4 0 4-7 8-7h6M8 12c4 0 4 7 8 7h6" /></svg></button>
      <i />
      <button type="button" aria-label="Mover selecionado para antes" title="Mover para antes (←)" disabled={locked || before === items} onClick={() => onChange(before)}>←</button>
      <button type="button" aria-label="Mover selecionado para depois" title="Mover para depois (→)" disabled={locked || after === items} onClick={() => onChange(after)}>→</button>
      <button type="button" className="chain-remove" disabled={locked || removed === items}
        aria-label={selected?.gearId === routeIds.split ? 'Remover trecho paralelo' : selected?.gearId === routeIds.branch ? 'Remover caminho' : 'Remover equipamento selecionado'}
        title={selected?.gearId === routeIds.merge ? 'Para tirar os caminhos, remova o Split' : 'Remover o selecionado'} onClick={() => onChange(removed)}>×</button>
    </div>
    <ChainBoard {...props} />
  </section>;
}
