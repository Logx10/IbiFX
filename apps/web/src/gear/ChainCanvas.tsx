import { memo, useEffect, useMemo, useRef, useState, type CSSProperties, type KeyboardEvent, type PointerEvent, type ReactNode } from 'react';
import { createRigItem, gearCatalog, gearThumbnail, itemName, loopRules, plainCatalog, rigRules } from './catalog';
import { countItems, findItem, maxRigItems, needsFile, parentOf, rigKey, type RigItem } from '../audio/rig';
import { insertGear, isRoute, laneName, maxLanes, moveBy, removeItem, routeError, routeIds, sectionOf, type Target } from '../audio/routes';
import { addRoutedLane, canDrag, removeFromRig, replaceTargets, routingOf, setRouting, type Routing } from '../audio/routing';
import { CARD, chainLayout, nearestSlot, ROW, STEP, TAB, Y, type ChainLayout, type Placed } from './chainLayout';
import { createPortal } from 'react-dom';
import { useElementSize } from '../useElementSize';

export type LibraryDrag = { gearId: string; x: number; y: number };
type Props = {
  items: RigItem[];
  selectedId: string | null;
  locked: boolean;
  onSelect: (instanceId: string) => void;
  onChange: (items: RigItem[], select?: string) => void;
  onInsert: (gearId: string, target: Target) => void;
  // Amp ou caixa da biblioteca solto em cima de outro: troca o modelo.
  onReplace: (instanceId: string, gearId: string) => void;
  dropRequest?: { token: number; gearId: string; x: number; y: number };
  libraryDrag?: LibraryDrag | null;
};

// Um quadro fixo, como uma pedaleira montada: cada caminho é uma faixa de
// cor e a cadeia cabe no painel. Arrastar um pedal abre espaço onde ele vai
// entrar; soltar fora da cadeia tira o pedal. Amp e caixa são fixos.
const WIDTH = 94;
const ROUTE = 40;
const END = 38;
const PAD = 14;
const POINT = 18;
// Identidade visual: o fio principal em cinza quente, as vias em dourado,
// cobre e azul aço (tons envelhecidos, que convivem com o marfim).
const laneColors = ['#c7b08a', '#c4835e', '#7e9bb5'];
const mainColor = '#9d978a';
const PHANTOM = 'library-drop';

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

const stageSize = (layout: ChainLayout) => ({
  width: layout.outputX + END + PAD * 2,
  height: Y + (layout.rows - 1) * ROW + CARD + (layout.placed.some((entry) => entry.kind === 'tab') ? TAB + 6 : 0) + PAD * 2,
});

// O ponto é o centro do card que está sendo arrastado, em coordenadas da cadeia.
type Pointer = { x: number; y: number; inside: boolean };
type Plan = {
  items: RigItem[]; target?: Target; placeholder?: string; removing?: boolean;
  targets?: string[]; replace?: string;
};

// O que a cadeia mostra durante um arraste e o que acontece ao soltar.
// Um pedal da cadeia sai do lugar e reaparece onde cairia; fora da cadeia,
// some. Da biblioteca, entra um bloco provisório. Um amp ou uma caixa da
// biblioteca só cai em cima de outro do mesmo tipo.
function planDrag(items: RigItem[], base: ChainLayout, gearId: string, pointer: Pointer, moving?: string): Plan {
  const corner = { x: pointer.x - WIDTH / 2, y: pointer.y - CARD / 2 };
  if (moving) {
    const item = findItem(items, moving);
    if (!item) return { items };
    const rest = removeItem(items, moving);
    if (!pointer.inside) return { items: rest, removing: true };
    const target = nearestSlot(chainLayout(rest, loopRules.hasLoop), corner, loopRules.loopable(gearId));
    const next = insertGear(rest, item, target, loopRules);
    return next === rest || routeError(next) ? { items, placeholder: moving } : { items: next, target, placeholder: moving };
  }
  const targets = replaceTargets(items, gearId, rigRules).map((item) => item.instanceId);
  if (targets.length) {
    if (!pointer.inside) return { items, targets };
    let replace: string | undefined;
    let best = 110;
    for (const entry of base.placed) {
      if (entry.kind !== 'item' || !targets.includes(entry.id)) continue;
      const box = boxOf(entry);
      const distance = Math.hypot(box.cx - pointer.x, box.cy - pointer.y);
      if (distance < best) { best = distance; replace = entry.id; }
    }
    return { items, targets, replace };
  }
  if (!pointer.inside || countItems(items) >= maxRigItems) return { items };
  const target = nearestSlot(base, corner, loopRules.loopable(gearId));
  const next = insertGear(items, { ...createRigItem(gearId), instanceId: PHANTOM }, target, loopRules);
  return next === items ? { items } : { items: next, target, placeholder: PHANTOM };
}

type Drag = { id: string; gearId: string; startX: number; startY: number; x: number; y: number; inside: boolean; active: boolean;
  clientX: number; clientY: number };

function ChainBoard({ items, selectedId, locked, onSelect, onChange, onInsert, onReplace, dropRequest, libraryDrag }: Props) {
  const [viewRef, size] = useElementSize<HTMLDivElement>();
  const stage = useRef<HTMLDivElement>(null);
  const base = useMemo(() => chainLayout(items, loopRules.hasLoop), [items]);
  const [drag, setDrag] = useState<Drag | null>(null);
  const handledDrop = useRef<number | null>(null);

  // A escala segue a cadeia parada: durante o arraste ela não muda, para o
  // ponto sob o cursor não fugir.
  const fixed = stageSize(base);
  const scale = size.width && size.height
    ? Math.max(0.55, Math.min(1.15, (size.width - 8) / fixed.width, (size.height - 8) / fixed.height)) : 1;

  const locate = (clientX: number, clientY: number): Pointer => {
    const rect = stage.current!.getBoundingClientRect();
    const view = viewRef.current!.getBoundingClientRect();
    return { x: (clientX - rect.left) / scale - PAD, y: (clientY - rect.top) / scale - PAD,
      inside: clientX >= view.left - 12 && clientX <= view.right + 12 && clientY >= view.top - 12 && clientY <= view.bottom + 12 };
  };

  const [libraryPoint, setLibraryPoint] = useState<Pointer | null>(null);
  useEffect(() => {
    setLibraryPoint(libraryDrag && stage.current && viewRef.current ? locate(libraryDrag.x, libraryDrag.y) : null);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [libraryDrag, scale]);

  const plan = locked ? undefined
    : drag?.active ? planDrag(items, base, drag.gearId, drag, drag.id)
    : libraryDrag && libraryPoint ? planDrag(items, base, libraryDrag.gearId, libraryPoint) : undefined;
  const layout = plan && plan.items !== items ? chainLayout(plan.items, loopRules.hasLoop) : base;
  const shown = stageSize(layout);
  const placedById = new Map(layout.placed.map((entry) => [entry.id, entry]));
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
    return { key: `${from}:${to}`, d: wire(boxFor(from), boxFor(to)), open: plan?.placeholder !== undefined
      && (from === plan.placeholder || to === plan.placeholder),
      color: lane === undefined ? mainColor : laneColors[lane] ?? mainColor };
  });

  // Pontos de divisão, como no rack de estúdio: antes do amp, dois amps em
  // paralelo; entre o amp e a caixa, um amp em duas caixas.
  const routing = routingOf(items, rigRules);
  const make = (gearId: string) => createRigItem(gearId);
  const splitPoints: { key: string; x: number; mode: 'amps' | 'cabs'; title: string }[] = [];
  if (routing === 'single' && !plan && !locked) {
    const top = base.placed.filter((entry) => entry.kind === 'item' && !entry.loopOf);
    const amp = top.find((entry) => rigRules.kindOf(entry.item.gearId) === 'amp');
    const cab = amp && top.find((entry) => entry.x > amp.x && rigRules.kindOf(entry.item.gearId) === 'cab');
    const gap = (STEP - WIDTH) / 2;
    if (amp && setRouting(items, 'amps', rigRules, make) !== items)
      splitPoints.push({ key: 'amps', x: amp.x - gap, mode: 'amps', title: 'Dividir aqui: dois amps em paralelo' });
    if (cab && setRouting(items, 'cabs', rigRules, make) !== items)
      splitPoints.push({ key: 'cabs', x: cab.x - gap, mode: 'cabs', title: 'Dividir aqui: um amp em duas caixas' });
  }

  useEffect(() => {
    if (!dropRequest || handledDrop.current === dropRequest.token) return;
    handledDrop.current = dropRequest.token;
    if (locked || !stage.current || !viewRef.current) return;
    const point = locate(dropRequest.x, dropRequest.y);
    // A biblioteca pode cobrir parte da cadeia em telas estreitas.
    const under = document.elementFromPoint(dropRequest.x, dropRequest.y);
    if (!point.inside || !under || !viewRef.current.contains(under)) return;
    const result = planDrag(items, base, dropRequest.gearId, point);
    if (result.replace) onReplace(result.replace, dropRequest.gearId);
    else if (result.target) onInsert(dropRequest.gearId, result.target);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [dropRequest, locked, onInsert, onReplace, viewRef, base, scale]);

  // Arrasto próprio: sem seleção de texto e sem mover a tela. Um clique só
  // seleciona; passar de 5 px vira arrasto. Os ouvintes entram já no toque,
  // para um arrasto rápido não terminar antes de a tela redesenhar.
  const latest = useRef({ items, base, scale, locked, onChange });
  latest.current = { items, base, scale, locked, onChange };
  const stopDrag = useRef<(() => void) | null>(null);
  useEffect(() => () => stopDrag.current?.(), []);
  function press(event: PointerEvent, entry: Placed) {
    if (event.button !== 0) return;
    event.preventDefault();
    (event.currentTarget as HTMLElement).focus({ preventScroll: true });
    if (entry.kind !== 'item') { if (entry.loopOf) onSelect(entry.loopOf); return; }
    onSelect(entry.id);
    if (locked || !canDrag(items, entry.id, rigRules)) return;
    stopDrag.current?.();
    const origin = locate(event.clientX, event.clientY);
    let current: Drag = { id: entry.id, gearId: entry.item.gearId, startX: origin.x, startY: origin.y, ...origin, active: false,
      clientX: event.clientX, clientY: event.clientY };
    const move = (moved: globalThis.PointerEvent) => {
      const point = locate(moved.clientX, moved.clientY);
      current = { ...current, ...point, clientX: moved.clientX, clientY: moved.clientY,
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
      const { items: rig, base: drawn, locked: busy, onChange: change } = latest.current;
      if (!current.active || busy) return;
      const result = planDrag(rig, drawn, current.gearId, current, current.id);
      if (result.items !== rig && rigKey(result.items) !== rigKey(rig)) change(result.items, result.removing ? undefined : current.id);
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
      if (!locked && entry.kind === 'item' && canDrag(items, id, rigRules)) {
        onSelect(id); onChange(moveBy(items, id, event.key === 'ArrowLeft' ? -1 : 1, loopRules));
      }
    }
  }

  const dragged = drag?.active ? findItem(items, drag.id) : undefined;
  const draggedEntry = dragged && base.placed.find((entry) => entry.id === dragged.instanceId);
  const targets = new Set(plan?.targets);

  return <div className="chain-view" ref={viewRef} data-rows={base.rows} data-drag-over={Boolean(libraryDrag)}
    data-dragging={Boolean(dragged)} data-open={plan?.placeholder !== undefined}>
    <div className="chain-stage" ref={stage} style={{ width: fixed.width * scale, height: fixed.height * scale }}>
      <div className="chain-stage-inner" style={{ width: Math.max(fixed.width, shown.width), height: Math.max(fixed.height, shown.height),
        transform: `scale(${scale})` }}>
        <div className="chain-origin" style={{ left: PAD, top: PAD }}>
          {layout.frames.map(({ amp, x, y, width }) => <div key={amp} className="chain-loop-frame" aria-hidden="true"
            style={{ left: x, top: y, width, height: CARD + 20 }}><span>LOOP</span></div>)}
          <svg className="chain-wires" width={Math.max(fixed.width, shown.width)} height={Math.max(fixed.height, shown.height)} aria-hidden="true">
            {wires.map((entry) => <path key={entry.key} d={entry.d} stroke={entry.color} data-open={entry.open} />)}
          </svg>
          <div className="chain-end" style={{ left: 0, top: Y }} title="Entrada da guitarra" aria-hidden="true"><JackIcon /></div>
          <div className="chain-end" style={{ left: layout.outputX, top: Y }} title="Saída" aria-hidden="true"><SpeakerIcon /></div>
          {layout.placed.map((entry) => <Block key={entry.id} entry={entry} items={plan?.items ?? items} selected={entry.id === selectedId}
            placeholder={entry.id === plan?.placeholder} target={targets.has(entry.id) ? (entry.id === plan?.replace ? 'hot' : 'open') : undefined}
            locked={locked} movable={!locked && entry.kind === 'item' && canDrag(items, entry.id, rigRules)} onPress={press} onKey={keys} />)}
          {splitPoints.map((point) => <button key={point.key} type="button" className="chain-split-point" title={point.title} aria-label={point.title}
            style={{ left: point.x - POINT / 2, top: Y + CARD / 2 - POINT / 2 }}
            onClick={() => onChange(setRouting(items, point.mode, rigRules, make))}>
            <svg viewBox="0 0 12 12" aria-hidden="true"><path d="M2 6h7M6.5 3.5 9 6 6.5 8.5" /></svg></button>)}
        </div>
      </div>
    </div>
    {/* O bloco solto flutua acima de tudo, mesmo fora da cadeia. */}
    {draggedEntry && drag && createPortal(<div className="chain-ghost" data-removing={plan?.removing} aria-hidden="true"
      style={{ left: drag.clientX - WIDTH * scale / 2, top: drag.clientY - CARD * scale / 2, transform: `scale(${scale})` }}>
      <BlockBody entry={draggedEntry} />{plan?.removing && <b className="chain-ghost-remove">Remover</b>}</div>, document.body)}
  </div>;
}

const JackIcon = () => <svg viewBox="0 0 24 24"><path d="M3 12h7M10 9h6l3 3-3 3h-6z" /></svg>;
const SpeakerIcon = () => <svg viewBox="0 0 24 24"><path d="M4 9h4l5-4v14l-5-4H4zM16.5 8.5a5 5 0 0 1 0 7M19 6a8.5 8.5 0 0 1 0 12" /></svg>;

function BlockBody({ entry }: { entry: Placed }) {
  const gear = gearCatalog.find((candidate) => candidate.id === entry.item.gearId);
  const label = entry.id === PHANTOM ? '' : `${entry.label}${entry.loopOf ? '' : '.'} `;
  const text = `${label}${gear ? itemName(entry.item)
    : plainCatalog.find((candidate) => candidate.id === entry.item.gearId)?.name ?? itemName(entry.item)}`;
  return gear ? <><img src={gearThumbnail(gear)} alt="" draggable={false} /><span>{text}</span></>
    : <span>{text}</span>;
}

const Block = memo(function Block({ entry, items, selected, placeholder, target, locked, movable, onPress, onKey }: {
  entry: Placed; items: RigItem[]; selected: boolean; placeholder: boolean; target?: 'open' | 'hot'; locked: boolean; movable: boolean;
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
  const fixed = rigRules.kindOf(item.gearId) !== 'other';
  const lane = entry.lane;
  return <button type="button" className={gear ? 'chain-asset' : 'chain-plain'} data-selected={selected} data-placeholder={placeholder}
    data-target={target} data-bypassed={item.bypassed} data-missing={needsFile(item)} data-solo={item.solo} data-movable={movable}
    data-fixed={fixed} tabIndex={placeholder ? -1 : undefined}
    style={{ ...style, '--lane': lane === undefined ? '#c4ac84' : laneColors[lane] } as CSSProperties}
    aria-label={`${entry.label}${entry.loopOf ? '' : '.'} ${name}${entry.loopOf ? ' · loop' : ''}${flags}`}
    title={name + flags + (fixed && !locked ? '\nLugar fixo: arraste outro modelo da biblioteca para cima para trocar.' : '')} {...common}>
    {needsFile(item) && <b className="chain-badge" aria-hidden="true">!</b>}
    {item.solo && <b className="chain-badge is-solo" aria-hidden="true">S</b>}
    <BlockBody entry={entry} />
  </button>;
});

function RouteIcon({ mode }: { mode: Exclude<Routing, 'custom'> }): ReactNode {
  const amp = (x: number, y: number) => <rect x={x} y={y} width="5" height="5" rx="1" />;
  if (mode === 'single') return <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 12h20" />{amp(9.5, 9.5)}</svg>;
  if (mode === 'amps') return <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 12h3c3 0 3-6 6-6h11M5 12c3 0 3 6 6 6h11" />{amp(13, 3.5)}{amp(13, 15.5)}</svg>;
  if (mode === 'cabs') return <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 12h10c3 0 3-6 6-6h4M12 12c3 0 3 6 6 6h4" />{amp(4, 9.5)}</svg>;
  return <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 12c2 0 2-6 4-6h16M2 12c2 0 2 6 4 6h16" />{amp(8, 3.5)}{amp(15, 3.5)}{amp(8, 15.5)}{amp(15, 15.5)}</svg>;
}
const routingNames: [Exclude<Routing, 'custom'>, string][] = [
  ['single', 'Uma linha: pedais, amp e caixa'],
  ['amps', 'Dois amps em paralelo'],
  ['cabs', 'Um amp em duas caixas'],
  ['full', 'Duas cadeias inteiras em paralelo'],
];

// Painel da cadeia: à esquerda os roteamentos prontos e as ações do bloco
// selecionado; à direita o quadro.
export function ChainCanvas(props: Props) {
  const { items, selectedId, locked, onChange } = props;
  const selected = selectedId ? findItem(items, selectedId) : undefined;
  const count = countItems(items);
  const routing = routingOf(items, rigRules);
  const make = (gearId: string) => createRigItem(gearId);
  // Um efeito do loop conta como o amp dele para o caminho.
  const selectedTop = selectedId ? (parentOf(items, selectedId)?.instanceId ?? selectedId) : null;
  const selectedIndex = items.findIndex((item) => item.instanceId === selectedTop);
  const section = selectedIndex >= 0 ? sectionOf(items, selectedIndex) : undefined;
  const withLane = section ? addRoutedLane(items, items[section.heads[0]].instanceId, rigRules, make) : items;
  const movable = Boolean(selectedId && canDrag(items, selectedId, rigRules));
  const before = selectedId && movable ? moveBy(items, selectedId, -1, loopRules) : items;
  const after = selectedId && movable ? moveBy(items, selectedId, 1, loopRules) : items;
  const removed = selectedId ? removeFromRig(items, selectedId, rigRules) : items;
  const fixedInLane = selected && removed === items && rigRules.kindOf(selected.gearId) !== 'other';
  return <section className="chain-panel" aria-label="Cadeia de sinal">
    <div className="chain-rail" role="toolbar" aria-label="Estrutura da cadeia" aria-orientation="vertical">
      <span className="chain-count" title="Equipamentos na cadeia">{count}/{maxRigItems}</span>
      {routingNames.map(([mode, title]) => {
        const next = setRouting(items, mode, rigRules, make);
        // Sem pedais antes do amp, dois amps e duas cadeias são o mesmo circuito.
        const pressed = routing === mode || (next === items && (routing === 'amps' || routing === 'full') && (mode === 'amps' || mode === 'full'));
        return <button key={mode} type="button" className="chain-routing" aria-pressed={pressed} title={title} aria-label={title}
          disabled={locked || (!pressed && next === items)} onClick={() => onChange(next)}><RouteIcon mode={mode} /></button>;
      })}
      <i />
      <button type="button" aria-label="Mover selecionado para antes" title="Mover para antes (←)" disabled={locked || before === items} onClick={() => onChange(before)}>←</button>
      <button type="button" aria-label="Mover selecionado para depois" title="Mover para depois (→)" disabled={locked || after === items} onClick={() => onChange(after)}>→</button>
      <button type="button" disabled={locked || withLane === items}
        title={section ? `Mais um caminho neste trecho (até ${maxLanes})` : 'Selecione algo num trecho paralelo para somar um caminho'}
        aria-label="Adicionar caminho" onClick={() => onChange(withLane)}>＋</button>
      <button type="button" className="chain-remove" disabled={locked || removed === items}
        aria-label={selected?.gearId === routeIds.split ? 'Desfazer caminhos paralelos' : selected?.gearId === routeIds.branch ? 'Remover caminho' : 'Remover equipamento selecionado'}
        title={selected?.gearId === routeIds.merge ? 'Para tirar os caminhos, escolha a linha única'
          : fixedInLane ? 'Amp e caixa de um caminho não saem: troque o modelo' : selected?.gearId === routeIds.split
            ? 'Voltar a uma linha, com o caminho A' : 'Remover o selecionado'} onClick={() => onChange(removed)}>×</button>
    </div>
    <ChainBoard {...props} />
  </section>;
}
