import { countItems, findItem, insertRigItem, maxRigItems, parentOf, type RigItem } from './rig.ts';

// Split, Caminho e Merge são itens comuns da lista plana, como no motor.
// As regras de edição seguem o desktop: o Split entra com um caminho mudo e
// o Merge, marcadores não se movem sozinhos e remover um marcador leva o
// que ele estrutura. O núcleo C++ valida a estrutura de novo na partida.
export const routeIds = { split: 'route.split', branch: 'route.branch', merge: 'route.merge' } as const;
export const maxLanes = 3;
export const isRoute = (gearId: string) => gearId.startsWith('route.');

export type Section = { heads: number[]; merge: number };
export const laneBegin = (section: Section, lane: number) => section.heads[lane] + 1;
export const laneEnd = (section: Section, lane: number) =>
  lane + 1 < section.heads.length ? section.heads[lane + 1] : section.merge;

// Mesma regra de RigBindings::validateRoutes. Devolve a mensagem do núcleo.
export function routeError(items: readonly Pick<RigItem, 'gearId'>[]): string | null {
  let open = false;
  for (const { gearId } of items) {
    if (gearId === routeIds.split) {
      if (open) return 'Split dentro de outro trecho paralelo';
      open = true;
    } else if (gearId === routeIds.branch && !open) return 'Caminho sem Split aberto';
    else if (gearId === routeIds.merge) {
      if (!open) return 'Merge sem Split aberto';
      open = false;
    }
  }
  return open ? 'Trecho paralelo sem Merge' : null;
}

export function sections(items: readonly Pick<RigItem, 'gearId'>[]): Section[] {
  const result: Section[] = [];
  let open: number[] | null = null;
  items.forEach(({ gearId }, index) => {
    if (gearId === routeIds.split) open = [index];
    else if (gearId === routeIds.branch && open) open.push(index);
    else if (gearId === routeIds.merge && open) {
      result.push({ heads: open, merge: index });
      open = null;
    }
  });
  return result;
}

export const sectionOf = (items: readonly RigItem[], index: number) =>
  sections(items).find((section) => index >= section.heads[0] && index <= section.merge);

// Um ponto de inserção cai num trecho quando fica depois do Split e até o
// Merge, inclusive: inserir no índice do Merge é entrar no último caminho.
const sectionAtSlot = (items: readonly RigItem[], index: number) =>
  sections(items).find((section) => index > section.heads[0] && index <= section.merge);

// O desktop liga um caminho vazio e mudo quando ele recebe o primeiro
// equipamento: um caminho seco somado ao amp quase nunca é o desejado.
function wakeEmptyLane(items: RigItem[], index: number): RigItem[] {
  const section = sectionAtSlot(items, index);
  if (!section) return items;
  const lane = section.heads.findIndex((_, k) => index >= laneBegin(section, k) && index <= laneEnd(section, k)
    && laneBegin(section, k) === laneEnd(section, k));
  if (lane < 0 || !items[section.heads[lane]].bypassed) return items;
  return items.map((item, i) => i === section.heads[lane] ? { ...item, bypassed: false } : item);
}

// Destino de inserção: um índice da lista de topo ou uma posição no loop
// de um amp. O catálogo do motor diz quem tem loop e quem pode entrar nele.
export type Target = { index: number; loop?: string };
export type LoopRules = { hasLoop: (gearId: string) => boolean; loopable: (gearId: string) => boolean };
export const noLoops: LoopRules = { hasLoop: () => false, loopable: () => false };
const target = (value: number | Target): Target => typeof value === 'number' ? { index: value } : value;

function insertAt(items: RigItem[], item: RigItem, place: Target, rules: LoopRules): RigItem[] {
  if (isRoute(item.gearId) || countItems(items) + countItems([item]) > maxRigItems
    || findItem(items, item.instanceId)) return items;
  if (!place.loop) {
    const at = Math.max(0, Math.min(items.length, place.index));
    const next = insertRigItem(wakeEmptyLane(items, at), item, at);
    return next.length === items.length ? items : next;
  }
  const amp = items.find((entry) => entry.instanceId === place.loop);
  if (!amp || !rules.hasLoop(amp.gearId) || !rules.loopable(item.gearId) || item.loop !== undefined) return items;
  const loop = [...(amp.loop ?? [])];
  loop.splice(Math.max(0, Math.min(loop.length, place.index)), 0, item);
  return items.map((entry) => entry === amp ? { ...amp, loop } : entry);
}

export function insertGear(items: RigItem[], item: RigItem, place: number | Target, rules: LoopRules = noLoops): RigItem[] {
  return insertAt(items, item, target(place), rules);
}

// Tira um item de onde estiver, sem levar o que ele estrutura.
function detach(items: RigItem[], instanceId: string): RigItem[] {
  const parent = parentOf(items, instanceId);
  if (!parent) return items.filter((item) => item.instanceId !== instanceId);
  return items.map((item) => item === parent ? { ...parent, loop: parent.loop!.filter((entry) => entry.instanceId !== instanceId) } : item);
}

export function insertSection(items: RigItem[], index: number, make: (gearId: string) => RigItem): RigItem[] {
  const at = Math.max(0, Math.min(items.length, index));
  if (countItems(items) + 3 > maxRigItems || sectionAtSlot(items, at)) return items;
  const branch = { ...make(routeIds.branch), bypassed: true };
  return [...items.slice(0, at), make(routeIds.split), branch, make(routeIds.merge), ...items.slice(at)];
}

// Novo caminho no fim do trecho, mudo até receber um equipamento.
export function addLane(items: RigItem[], instanceId: string, make: (gearId: string) => RigItem): RigItem[] {
  const section = sectionOf(items, items.findIndex((item) => item.instanceId === instanceId));
  if (!section || section.heads.length >= maxLanes || countItems(items) >= maxRigItems) return items;
  const branch = { ...make(routeIds.branch), bypassed: true };
  return [...items.slice(0, section.merge), branch, ...items.slice(section.merge)];
}

export function removeItem(items: RigItem[], instanceId: string): RigItem[] {
  if (parentOf(items, instanceId)) return detach(items, instanceId);
  const index = items.findIndex((item) => item.instanceId === instanceId);
  if (index < 0) return items;
  const section = sectionOf(items, index);
  let [first, last] = [index, index + 1];
  if (section) {
    if (index === section.merge) return items;
    if (index === section.heads[0]) last = section.merge + 1;
    const lane = section.heads.indexOf(index);
    if (lane > 0) last = laneEnd(section, lane);
  }
  return [...items.slice(0, first), ...items.slice(last)];
}

export const canMove = (items: readonly RigItem[], instanceId: string) => {
  const item = findItem(items, instanceId);
  return Boolean(item && !isRoute(item.gearId));
};

// Move para um ponto de inserção da lista atual, no topo ou num loop. O
// amp leva o loop junto. Marcadores ficam onde estão e um resultado com
// estrutura inválida é descartado.
export function moveToSlot(items: RigItem[], instanceId: string, slot: number | Target, rules: LoopRules = noLoops): RigItem[] {
  const place = target(slot);
  const item = findItem(items, instanceId);
  if (!item || !canMove(items, instanceId) || place.index < 0) return items;
  const parent = parentOf(items, instanceId);
  const from = parent ? parent.loop!.indexOf(item) : items.indexOf(item);
  const sameList = parent ? place.loop === parent.instanceId : !place.loop;
  const size = parent ? parent.loop!.length : items.length;
  if (sameList && (place.index === from || place.index === from + 1 || place.index > size)) return items;
  const index = sameList && place.index > from ? place.index - 1 : place.index;
  const rest = detach(items, instanceId);
  const next = insertAt(rest, item, { ...place, index }, rules);
  return next === rest || routeError(next) ? items : next;
}

// Um passo para a esquerda ou a direita. No topo atravessa caminhos; dentro
// de um loop, anda só entre os efeitos dele.
export const moveBy = (items: RigItem[], instanceId: string, step: -1 | 1, rules: LoopRules = noLoops) => {
  const parent = parentOf(items, instanceId);
  const list = parent ? parent.loop! : items;
  const from = list.findIndex((item) => item.instanceId === instanceId);
  if (from < 0) return items;
  return moveToSlot(items, instanceId, { index: step < 0 ? from - 1 : from + 2, loop: parent?.instanceId }, rules);
};

export const laneName = (lane: number) => String.fromCharCode(65 + lane);
