import type { RigItem } from '../audio/rig.ts';
import { laneBegin, laneEnd, sections, type Target } from '../audio/routes.ts';

export const STEP = 126;
export const FIRST = 80;
export const ROW = 124;
export const Y = 12;
export const CARD = 80;
export const TAB = 22;

// kind: item da cadeia, retorno do loop (a potência do amp) ou a aba que
// recebe o primeiro efeito de um loop vazio.
export type Placed = {
  id: string; item: RigItem; label: string; x: number; y: number;
  kind: 'item' | 'return' | 'tab'; lane?: number; loopOf?: string;
};
export type Slot = Target & { x: number; y: number };
export type Frame = { amp: string; x: number; y: number; width: number };
export type ChainLayout = {
  placed: Placed[]; slots: Slot[]; edges: [string, string][]; frames: Frame[]; outputX: number; rows: number;
};

// Como no desktop: uma coluna com o marcador de cada caminho, os caminhos
// empilhados e o Merge de volta na linha principal. Um amp com efeitos no
// loop os mostra na mesma linha, entre ele e a potência, dentro de uma
// moldura. Cada ponto de inserção tem uma posição na tela.
export function chainLayout(items: readonly RigItem[], hasLoop: (gearId: string) => boolean = () => false): ChainLayout {
  const placed: Placed[] = [];
  const slots: Slot[] = [];
  const edges: [string, string][] = [];
  const frames: Frame[] = [];
  const bySplit = new Map(sections(items).map((section) => [section.heads[0], section]));

  // Desenha um item de topo e devolve as pontas e a largura em colunas.
  function place(item: RigItem, index: number, x: number, y: number, lane?: number) {
    const id = item.instanceId;
    placed.push({ id, item, label: `${index + 1}`, x, y, kind: 'item', lane });
    const loop = item.loop ?? [];
    if (!hasLoop(item.gearId)) return { first: id, last: id, columns: 1 };
    if (!loop.length) {
      placed.push({ id: `${id}#loop`, item, label: 'LOOP', x, y: y + CARD + 4, kind: 'tab', lane, loopOf: id });
      // Soltar sobre a aba: o centro do card fica na altura da aba.
      slots.push({ index: 0, loop: id, x, y: y + CARD + 4 + TAB / 2 - CARD / 2 });
      return { first: id, last: id, columns: 1 };
    }
    let last = id;
    let loopX = x + STEP;
    loop.forEach((effect, k) => {
      slots.push({ index: k, loop: id, x: loopX - STEP / 2, y });
      placed.push({ id: effect.instanceId, item: effect, label: `${index + 1}.${k + 1}`, x: loopX, y, kind: 'item', lane, loopOf: id });
      edges.push([last, effect.instanceId]);
      last = effect.instanceId;
      loopX += STEP;
    });
    slots.push({ index: loop.length, loop: id, x: loopX - STEP / 2, y });
    const back = `${id}#retorno`;
    placed.push({ id: back, item, label: 'POTÊNCIA', x: loopX, y, kind: 'return', lane, loopOf: id });
    edges.push([last, back]);
    frames.push({ amp: id, x: x - 10, y: y - 10, width: loopX - x + CARD + 34 });
    return { first: id, last: back, columns: loop.length + 2 };
  }

  let previous = ['input'];
  let x = FIRST;
  let rows = 1;
  for (let i = 0; i < items.length;) {
    const section = bySplit.get(i);
    slots.push({ index: i, x: x - STEP / 2, y: Y });
    if (!section) {
      const { first, last, columns } = place(items[i], i, x, Y);
      for (const from of previous) edges.push([from, first]);
      previous = [last];
      x += columns * STEP;
      ++i;
      continue;
    }
    const split = items[section.heads[0]].instanceId;
    const ends: string[] = [];
    let longest = 0;
    section.heads.forEach((head, lane) => {
      const y = Y + lane * ROW;
      const id = items[head].instanceId;
      placed.push({ id, item: items[head], label: `${head + 1}`, x, y, kind: 'item', lane });
      if (lane === 0) for (const from of previous) edges.push([from, id]);
      else edges.push([split, id]);
      let last = id;
      let laneX = x + STEP;
      let columns = 0;
      for (let j = laneBegin(section, lane); j < laneEnd(section, lane); ++j) {
        slots.push({ index: j, x: laneX - STEP / 2, y });
        const drawn = place(items[j], j, laneX, y, lane);
        edges.push([last, drawn.first]);
        last = drawn.last;
        laneX += drawn.columns * STEP;
        columns += drawn.columns;
      }
      slots.push({ index: laneEnd(section, lane), x: laneX - STEP / 2, y });
      ends.push(last);
      longest = Math.max(longest, columns);
    });
    rows = Math.max(rows, section.heads.length);
    const merge = items[section.merge].instanceId;
    const mergeX = x + (longest + 1) * STEP;
    placed.push({ id: merge, item: items[section.merge], label: `${section.merge + 1}`, x: mergeX, y: Y, kind: 'item' });
    for (const from of ends) edges.push([from, merge]);
    previous = [merge];
    x = mergeX + STEP;
    i = section.merge + 1;
  }
  slots.push({ index: items.length, x: x - STEP / 2, y: Y });
  for (const from of previous) edges.push([from, 'output']);
  return { placed, slots, edges, frames, outputX: x, rows };
}

// Canto superior esquerdo do card para o ponto de inserção mais próximo.
// Quem não entra em loop só considera os pontos da cadeia principal.
export function nearestSlot(layout: ChainLayout, point: { x: number; y: number }, intoLoop = true): Target {
  let best: Slot = layout.slots.filter((slot) => !slot.loop).at(-1)!;
  let distance = Infinity;
  for (const slot of layout.slots) {
    if (slot.loop && !intoLoop) continue;
    const d = Math.hypot(slot.x - point.x, (slot.y - point.y) * 1.5);
    if (d < distance) { distance = d; best = slot; }
  }
  return best.loop ? { index: best.index, loop: best.loop } : { index: best.index };
}
