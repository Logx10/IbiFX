import { countItems, findItem, maxRigItems, parentOf, type RigItem } from './rig.ts';
import { addLane, canMove, isRoute, laneBegin, laneEnd, maxLanes, removeItem, routeError, routeIds, sectionOf, sections,
  type LoopRules, type Section } from './routes.ts';

// Estrutura de amp, como num rig de estúdio: o amp e a caixa são lugares
// fixos da cadeia. Não se arrastam nem saem de um caminho paralelo; trocam
// de modelo no lugar. Os pedais andam livres em volta deles.
export type Kind = 'amp' | 'cab' | 'other';
export type RigRules = LoopRules & {
  kindOf: (gearId: string) => Kind;
  // A caixa que acompanha o amp. Trocar o amp troca a caixa junto enquanto
  // ela for a do par.
  cabFor: (ampId: string) => string | undefined;
};
// Os quatro roteamentos prontos e o que vier de presets antigos.
export type Routing = 'single' | 'amps' | 'cabs' | 'full' | 'custom';
type Make = (gearId: string) => RigItem;

const kindOf = (rules: RigRules, item: RigItem) => rules.kindOf(item.gearId);
const laneOf = (items: readonly RigItem[], section: Section, lane: number) =>
  items.slice(laneBegin(section, lane), laneEnd(section, lane));
const amount = (list: readonly RigItem[], rules: RigRules, kind: Kind) =>
  list.filter((item) => kindOf(rules, item) === kind).length;

export const isFixed = (rules: RigRules, gearId: string) => rules.kindOf(gearId) !== 'other';
export const canDrag = (items: readonly RigItem[], instanceId: string, rules: RigRules) => {
  const item = findItem(items, instanceId);
  return Boolean(item && canMove(items, instanceId) && !isFixed(rules, item.gearId));
};

export function routingOf(items: readonly RigItem[], rules: RigRules): Routing {
  const all = sections(items);
  if (!all.length) return 'single';
  if (all.length > 1) return 'custom';
  const [section] = all;
  const lanes = section.heads.map((_, lane) => laneOf(items, section, lane));
  if (lanes.length < 2) return 'custom';
  if (lanes.every((list) => amount(list, rules, 'amp') === 1 && amount(list, rules, 'cab') <= 1)) {
    const preAmp = lanes[0].findIndex((item) => kindOf(rules, item) === 'amp') > 0;
    return section.heads[0] === 0 && preAmp ? 'full' : 'amps';
  }
  if (lanes.every((list) => amount(list, rules, 'amp') === 0 && amount(list, rules, 'cab') === 1)
    && items.slice(0, section.heads[0]).some((item) => kindOf(rules, item) === 'amp')) return 'cabs';
  return 'custom';
}
const anchored = (routing: Routing) => routing === 'amps' || routing === 'full' || routing === 'cabs';

// Outro do mesmo modelo, com os mesmos ajustes e arquivos. O loop fica.
function clone(item: RigItem, make: Make): RigItem {
  const { loop: _loop, solo: _solo, ...rest } = item;
  return { ...rest, instanceId: make(item.gearId).instanceId, values: { ...item.values }, bypassed: false };
}

// Desfaz cada trecho paralelo e fica só com o caminho A.
function collapse(items: RigItem[]): RigItem[] {
  let next = items;
  for (let section = sections(next)[0]; section; section = sections(next)[0])
    next = [...next.slice(0, section.heads[0]), ...laneOf(next, section, 0), ...next.slice(section.merge + 1)];
  return next;
}

// Entre "dois amps" e "duas cadeias" só muda onde o Split fica: os pedais
// antes dele entram no caminho A ou saem dele. O caminho B fica como está.
// Sem pedais para mover, os dois são o mesmo circuito e nada muda.
function shiftSplit(items: RigItem[], to: 'amps' | 'full', rules: RigRules): RigItem[] {
  const [section] = sections(items);
  const split = section.heads[0];
  if (to === 'full') return split === 0 ? items : [items[split], ...items.slice(0, split), ...items.slice(split + 1)];
  const begin = laneBegin(section, 0);
  const amp = items.findIndex((item, index) => index >= begin && kindOf(rules, item) === 'amp');
  if (amp === begin) return items;
  return [...items.slice(0, split), ...items.slice(begin, amp), items[split], ...items.slice(amp)];
}

export function setRouting(items: RigItem[], mode: Exclude<Routing, 'custom'>, rules: RigRules, make: Make): RigItem[] {
  const current = routingOf(items, rules);
  if (mode === current) return items;
  if ((current === 'amps' && mode === 'full') || (current === 'full' && mode === 'amps')) return shiftSplit(items, mode, rules);
  const flat = collapse(items);
  if (mode === 'single') return flat;
  const amp = flat.findIndex((item) => kindOf(rules, item) === 'amp');
  if (amp < 0) return items;
  const cab = flat.findIndex((item, index) => index > amp && kindOf(rules, item) === 'cab');
  let start: number, end: number, copies: RigItem[];
  if (mode === 'cabs') {
    if (cab < 0) return items;
    [start, end, copies] = [cab, cab + 1, [clone(flat[cab], make)]];
  } else {
    [start, end] = [mode === 'full' ? 0 : amp, (cab < 0 ? amp : cab) + 1];
    copies = [clone(flat[amp], make), ...(cab < 0 ? [] : [clone(flat[cab], make)])];
  }
  const next = [...flat.slice(0, start), make(routeIds.split), ...flat.slice(start, end),
    { ...make(routeIds.branch), bypassed: false }, ...copies, make(routeIds.merge), ...flat.slice(end)];
  return countItems(next) > maxRigItems || routeError(next) ? items : next;
}

// Um caminho a mais repete o amp e a caixa do caminho A.
export function addRoutedLane(items: RigItem[], instanceId: string, rules: RigRules, make: Make): RigItem[] {
  const routing = routingOf(items, rules);
  if (!anchored(routing)) return addLane(items, instanceId, make);
  const [section] = sections(items);
  if (section.heads.length >= maxLanes) return items;
  const fixed = laneOf(items, section, 0).filter((item) => isFixed(rules, item.gearId)).map((item) => clone(item, make));
  const next = [...items.slice(0, section.merge), { ...make(routeIds.branch), bypassed: false }, ...fixed, ...items.slice(section.merge)];
  return countItems(next) > maxRigItems ? items : next;
}

// Tirar o Split, ou o penúltimo caminho, volta à linha única com o caminho
// A. Amp e caixa de um caminho não saem: trocam de modelo.
export function removeFromRig(items: RigItem[], instanceId: string, rules: RigRules): RigItem[] {
  const item = findItem(items, instanceId);
  if (!item) return items;
  if (parentOf(items, instanceId)) return removeItem(items, instanceId);
  const index = items.indexOf(item);
  const section = sectionOf(items, index);
  const routing = routingOf(items, rules);
  if (item.gearId === routeIds.split) return collapse(items);
  if (item.gearId === routeIds.branch && section && anchored(routing) && section.heads.length <= 2) return collapse(items);
  if (anchored(routing) && isFixed(rules, item.gearId)) {
    const inLane = section && index > section.heads[0] && index < section.merge;
    if (inLane || (routing === 'cabs' && kindOf(rules, item) === 'amp')) return items;
  }
  return removeItem(items, instanceId);
}

// Troca o modelo no mesmo lugar, com os ajustes de fábrica do novo. O loop
// segue o amp; se o novo não tem loop, os efeitos ficam logo depois dele.
export function replaceGear(items: RigItem[], instanceId: string, gearId: string, rules: RigRules, make: Make):
  { items: RigItem[]; id?: string } {
  const old = findItem(items, instanceId);
  if (!old || old.gearId === gearId || isRoute(old.gearId) || isRoute(gearId)) return { items };
  const parent = parentOf(items, instanceId);
  if (parent && !rules.loopable(gearId)) return { items };
  const loop = old.loop?.length ? old.loop : undefined;
  const keepsLoop = Boolean(loop && rules.hasLoop(gearId));
  const item = keepsLoop ? { ...make(gearId), loop } : make(gearId);
  if (parent) return { id: item.instanceId, items: items.map((entry) => entry === parent
    ? { ...parent, loop: parent.loop!.map((effect) => effect === old ? item : effect) } : entry) };
  const at = items.indexOf(old);
  let next = [...items.slice(0, at), item, ...(loop && !keepsLoop ? loop : []), ...items.slice(at + 1)];
  if (rules.kindOf(old.gearId) === 'amp' && rules.kindOf(gearId) === 'amp') {
    const [pair, nextPair] = [rules.cabFor(old.gearId), rules.cabFor(gearId)];
    for (let k = next.indexOf(item) + 1; k < next.length && !isRoute(next[k].gearId); ++k) {
      if (kindOf(rules, next[k]) !== 'cab') continue;
      if (pair && nextPair && pair !== nextPair && next[k].gearId === pair) next = next.map((entry, j) => j === k ? make(nextPair) : entry);
      break;
    }
  }
  return { items: next, id: item.instanceId };
}

// Amp ou caixa vindo da biblioteca: se a cadeia já tem um do mesmo tipo,
// ele só pode cair em cima de um deles, trocando o modelo.
export const replaceTargets = (items: readonly RigItem[], gearId: string, rules: RigRules) =>
  isFixed(rules, gearId) ? items.filter((item) => rules.kindOf(item.gearId) === rules.kindOf(gearId)) : [];
