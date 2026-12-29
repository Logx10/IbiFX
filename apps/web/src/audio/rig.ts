// A identidade é da ocorrência na cadeia: dois pedais iguais têm IDs distintos.
export type RigItem = {
  instanceId: string;
  gearId: string;
  values: Record<string, number>;
  bypassed: boolean;
  // Oversampling dos módulos que distorcem: 1, 2, 4 ou 8. Ausente, 4×.
  oversampling?: number;
  file?: File | null;
  // Nome do arquivo que um preset aberto pede. Some quando a pessoa escolhe.
  fileName?: string;
  // Segundo microfone de um gabinete: outra IR .wav, misturada pelos
  // controles Mic B, Atraso B e Fase B.
  micB?: File | null;
  micBName?: string;
  // Timbre do microfone de um gabinete: IR .wav só do microfone (sem
  // alto-falante), em série com as IRs da caixa.
  micColor?: File | null;
  micColorName?: string;
  // Efeitos no loop do amp, entre o pré e a potência. Só itens de topo têm loop.
  loop?: RigItem[];
  // Solo de um caminho paralelo (Split ou Branch). Vale só na sessão; o
  // preset não guarda.
  solo?: boolean;
};

export type RigUpdate = { values?: Record<string, number>; bypassed?: boolean; oversampling?: number; file?: File | null;
  micB?: File | null; micBName?: string; micColor?: File | null; micColorName?: string; solo?: boolean };

// O NAM Model e os gabinetes sem IR de fábrica só tocam com um arquivo.
export const needsFile = (item: RigItem) => (item.gearId === 'amp.nam' || item.gearId.startsWith('visual.')) && !item.file;

// O que exige remontar o rig: ordem, equipamentos, loops, oversampling e
// arquivos. Valores, bypass e solo passam como comandos, sem remontar.
const fileIds = new WeakMap<File, number>();
let nextFileId = 1;
function fileId(file: File | null | undefined) {
  if (!file) return 0;
  if (!fileIds.has(file)) fileIds.set(file, nextFileId++);
  return fileIds.get(file)!;
}
export const rigKey = (items: readonly RigItem[]): string => items.map((item) =>
  [item.instanceId, item.gearId, item.oversampling ?? '', fileId(item.file), fileId(item.micB), fileId(item.micColor),
    item.loop ? `[${rigKey(item.loop)}]` : ''].join(':')).join('|');
export const maxRigItems = 16;

// Na ordem do motor: cada amp seguido dos efeitos do seu loop.
export const flatItems = (items: readonly RigItem[]): RigItem[] => items.flatMap((item) => [item, ...(item.loop ?? [])]);
export const countItems = (items: readonly RigItem[]) => flatItems(items).length;
export const findItem = (items: readonly RigItem[], instanceId: string) =>
  flatItems(items).find((item) => item.instanceId === instanceId);
export const parentOf = (items: readonly RigItem[], instanceId: string) =>
  items.find((item) => item.loop?.some((entry) => entry.instanceId === instanceId));

// Aplica change ao item com esse ID, esteja no topo ou num loop.
export function updateDeep(items: RigItem[], instanceId: string, change: (item: RigItem) => RigItem): RigItem[] {
  return items.map((item) => item.instanceId === instanceId ? change(item)
    : item.loop?.some((entry) => entry.instanceId === instanceId)
      ? { ...item, loop: item.loop.map((entry) => entry.instanceId === instanceId ? change(entry) : entry) } : item);
}

export function insertRigItem(items: RigItem[], item: RigItem, index: number): RigItem[] {
  if (countItems(items) + countItems([item]) > maxRigItems || flatItems(items).some((entry) => entry.instanceId === item.instanceId)) return items;
  const next = [...items];
  next.splice(Math.max(0, Math.min(items.length, index)), 0, item);
  return next;
}

export function moveRigItem(items: RigItem[], instanceId: string, index: number): RigItem[] {
  const from = items.findIndex((item) => item.instanceId === instanceId);
  if (from < 0) return items;
  const next = [...items];
  const [item] = next.splice(from, 1);
  next.splice(Math.max(0, Math.min(next.length, index)), 0, item);
  return next;
}

// O motor guarda float de 32 bits: 0,3 volta 0,30000001. Não é mudança.
export const differs = (shown: number | undefined, engine: number) =>
  shown === undefined || Math.abs(shown - engine) > 1e-6 * Math.max(1, Math.abs(engine));

// Depois de uma cena (clique, tecla ou MIDI), a tela copia do motor os
// valores e o bypass de cada equipamento. A estrutura e os arquivos não mudam.
export function withEngineState(items: RigItem[], state: readonly Pick<RigItem, 'instanceId' | 'values' | 'bypassed'>[]): RigItem[] {
  const byId = new Map(state.map((entry) => [entry.instanceId, entry]));
  let changed = false;
  const sync = (item: RigItem): RigItem => {
    const entry = byId.get(item.instanceId);
    const loop = item.loop?.map(sync);
    const loopChanged = loop?.some((next, i) => next !== item.loop![i]) ?? false;
    const values = entry && Object.entries(entry.values).some(([key, value]) => differs(item.values[key], value))
      ? { ...item.values, ...entry.values } : item.values;
    const bypassed = entry?.bypassed ?? item.bypassed;
    if (values === item.values && bypassed === item.bypassed && !loopChanged) return item;
    changed = true;
    return { ...item, values, bypassed, ...(loop ? { loop } : {}) };
  };
  const next = items.map(sync);
  return changed ? next : items;
}
