// O que o navegador de presets mostra de cada arquivo, lido direto do texto
// .ibifxpreset, sem montar o rig: nome, amp, quantos equipamentos e cenas.
export type PresetSource = 'factory' | 'recent';
export type PresetEntry = { id: string; source: PresetSource; name: string; text: string };
export type Character = 'Limpo' | 'Crunch' | 'High gain' | 'Solo';
export const characters: Character[] = ['Limpo', 'Crunch', 'High gain', 'Solo'];
export type PresetInfo = { amp: string | null; items: number; scenes: string[]; characters: Character[] };

const familyCharacter: Record<string, Character> = { Clean: 'Limpo', Crunch: 'Crunch', 'High gain': 'High gain' };

// lookup acha o equipamento pelo id (na tela, o catálogo; nos testes, uma tabela).
export type GearLookup = (id: string) => { name: string; family: string; category: string } | undefined;

export function describePreset(name: string, text: string, lookup: GearLookup): PresetInfo {
  const items: string[] = [];
  const scenes: string[] = [];
  for (const line of text.split(/\r?\n/)) {
    const item = /^item\s+(\S+)/.exec(line);
    if (item) items.push(item[1]);
    const scene = /^scene\s.*"(.*)"\s*$/.exec(line);
    if (scene) scenes.push(scene[1]);
  }
  const amp = items.map(lookup).find((gear) => gear?.category === 'Amplificadores');
  const found = new Set<Character>();
  const family = amp && familyCharacter[amp.family];
  if (family) found.add(family);
  // O nome diz mais que o amp: "Clean" num amp de high gain ainda é limpo.
  if (/\bclean\b|limpo/i.test(name)) found.add('Limpo');
  if (/\bcrunch\b/i.test(name)) found.add('Crunch');
  if (/\blead\b|\bsolo\b/i.test(name)) found.add('Solo');
  return { amp: amp?.name ?? null, items: items.length, scenes, characters: characters.filter((c) => found.has(c)) };
}

export function matchesPreset(entry: PresetEntry, info: PresetInfo, query: string, character: Character | null) {
  if (character && !info.characters.includes(character)) return false;
  const words = query.trim().toLowerCase().split(/\s+/).filter(Boolean);
  const haystack = [entry.name, info.amp ?? '', ...info.scenes, ...info.characters].join(' ').toLowerCase();
  return words.every((word) => haystack.includes(word));
}

// Favoritos e recentes ficam no armazenamento local da página (no Studio,
// o do WebView), por id: "f:<arquivo>" para fábrica e "r:<nome>" para os seus.
type Store = Pick<Storage, 'getItem' | 'setItem'>;
const favoritesKey = 'ibifx.presetFavorites';
const recentKey = 'ibifx.recentPresets';
export const maxRecent = 12;

function read<T>(store: Store | null, key: string, fallback: T): T {
  try {
    const value = JSON.parse(store?.getItem(key) ?? 'null');
    return value ?? fallback;
  } catch { return fallback; }
}
function write(store: Store | null, key: string, value: unknown) {
  try { store?.setItem(key, JSON.stringify(value)); } catch { /* sem espaço: segue só na memória */ }
}
export const browserStore = (): Store | null => {
  try { return globalThis.localStorage ?? null; } catch { return null; }
};

export function loadFavorites(store = browserStore()): string[] {
  const list = read<unknown>(store, favoritesKey, []);
  return Array.isArray(list) ? list.filter((id): id is string => typeof id === 'string') : [];
}
export function toggleFavorite(id: string, store = browserStore()): string[] {
  const list = loadFavorites(store);
  const next = list.includes(id) ? list.filter((entry) => entry !== id) : [...list, id];
  write(store, favoritesKey, next);
  return next;
}

export function loadRecent(store = browserStore()): PresetEntry[] {
  const list = read<unknown>(store, recentKey, []);
  if (!Array.isArray(list)) return [];
  return list.filter((entry): entry is { name: string; text: string } =>
    typeof entry?.name === 'string' && typeof entry?.text === 'string')
    .map((entry) => ({ id: `r:${entry.name}`, source: 'recent', name: entry.name, text: entry.text }));
}
// O mais novo primeiro; o mesmo nome substitui a versão antiga.
export function rememberPreset(name: string, text: string, store = browserStore()): PresetEntry[] {
  const kept = loadRecent(store).filter((entry) => entry.name !== name);
  const next = [{ name, text }, ...kept.map(({ name, text }) => ({ name, text }))].slice(0, maxRecent);
  write(store, recentKey, next);
  return loadRecent(store);
}
