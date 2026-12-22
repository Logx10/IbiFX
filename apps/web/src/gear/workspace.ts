import type { RigItem } from '../audio/rig';
import { laneBegin, laneEnd, laneName, sections } from '../audio/routes.ts';

type Model = { name: string; category: string; family: string; id: string };

const normalize = (text: string) => text.toLocaleLowerCase('pt-BR').normalize('NFD')
  .replace(/\p{M}/gu, '').replaceAll('×', 'x').replace(/[-‐‑]/g, ' ');

export function matchesModel(model: Model, query: string) {
  const terms = normalize(query).trim().split(/\s+/);
  const description = normalize([model.name, model.family, model.category].join(' '));
  return terms.every((term) => description.includes(term));
}

// A seleção da cadeia acompanha o modelo mesmo se mudar o tamanho da janela.
// Paginação manual, busca e filtros pertencem somente à biblioteca.
export function pageFor(models: Model[], selected: string, count: number, manual: number | null) {
  const page = manual ?? Math.floor(models.findIndex((model) => model.id === selected) / count);
  return Math.max(0, Math.min(page, Math.ceil(models.length / count) - 1));
}

// O arquivo é imutável. Alterar knobs e bypass da cópia não edita a origem.
export function copyForRig(source: RigItem): RigItem {
  return { ...source, instanceId: crypto.randomUUID(), values: { ...source.values } };
}

// Um efeito do loop é mostrado pela posição do amp: "03.2 · Loop".
export function locationOf(items: RigItem[], instanceId: string) {
  const index = items.findIndex((item) => item.instanceId === instanceId);
  if (index >= 0) return locationInRig(items, index);
  const parent = items.findIndex((item) => item.loop?.some((entry) => entry.instanceId === instanceId));
  if (parent < 0) return 'Prévia';
  const k = items[parent].loop!.findIndex((entry) => entry.instanceId === instanceId);
  return `${String(parent + 1).padStart(2, '0')}.${k + 1} · Loop`;
}

export function locationInRig(items: RigItem[], index: number) {
  if (index < 0 || index >= items.length) return 'Prévia';
  const position = String(index + 1).padStart(2, '0');
  const ranges = sections(items);
  for (const [number, section] of ranges.entries()) {
    const lane = section.heads.findIndex((_, i) => index >= laneBegin(section, i) && index < laneEnd(section, i));
    if (lane !== -1) {
      const group = ranges.length > 1 ? String(number + 1) : '';
      return position + ' · Caminho ' + group + laneName(lane);
    }
  }
  return position + ' · Em série';
}

// Um gesto relativo não muda o som no primeiro toque. Shift aumenta a
// resolução sem saltar quando a tecla muda no meio do movimento.
export function dragValue(value: number, min: number, max: number, pixels: number, fine: boolean) {
  return Math.max(min, Math.min(max, value + pixels * (max - min) / (fine ? 1600 : 160)));
}
