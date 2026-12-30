import pedals from '../../../../assets/gear/serie-01/catalogo.json';
import amplifiers from '../../../../assets/gear/serie-02/catalogo.json';
import studio from '../../../../assets/gear/serie-03/catalogo.json';
import mixing from '../../../../assets/gear/serie-04/catalogo.json';
import series05 from '../../../../assets/gear/serie-05/catalogo.json';
import series06a from '../../../../assets/gear/serie-06a/catalogo.json';
import engineCatalog from '../../public/audio/gear-catalog.json';
import type { RigItem } from '../audio/rig';
import type { LoopRules } from '../audio/routes';
import type { RigRules } from '../audio/routing';
import aliases from './visual-bindings.json';

export type GearParameter = {
  id: string;
  label: string;
  module: number;
  min: number;
  max: number;
  value: number;
  type: string;
  choices: string[] | null;
  center?: number[];
  width?: number;
  travel?: number;
  asset?: string | string[];
  // Série 05: alavanca (Off/On pintados no painel) ou seletor rotativo.
  switchStyle?: string;
  decorative?: boolean;
  // Chave do controle na arte (PNG e GLB), quando difere da do motor.
  visualKey?: string;
};

export type GearAsset = {
  id: string;
  name: string;
  family: string;
  series: 'serie-01' | 'serie-02' | 'serie-03' | 'serie-04' | 'serie-05' | 'serie-06a';
  stereo?: boolean;
  meter?: number[];
  probe?: { index: number; parameters: string[] };
  legacyOf?: string;
  // Pasta da arte, quando ela é de outro equipamento.
  artOf?: string;
  category: 'Pedais' | 'Amplificadores' | 'Gabinetes' | 'Rack';
  requiresFile?: string;
  decorations?: GearParameter[];
  W: number;
  H: number;
  controls: GearParameter[];
  statusLed?: number[];
  ledDiameter?: number;
  footCenter?: number[];
  footWidth?: number;
  rockerCenter?: number[];
  unlitLeds: number[][];
  // Visores da Série 04, em frações do quadro [x, y, largura, altura]:
  // screen (gráfico do EQ), meterRect (redução de ganho) e display (LUFS).
  screen?: number[];
  meterRect?: number[];
  display?: number[];
  meterRangeDb?: number[];
  // Ponteiro do VU: pivô em frações do quadro e ângulos CSS em graus.
  needle?: { pivot: number[]; radius: number; minDeg: number; restDeg: number };
  // A arte imprime o nome embaixo do knob: o valor vai em cima.
  chipAbove?: boolean;
};

const visualCatalog: GearAsset[] = [
  ...pedals.map((gear): GearAsset => ({ ...gear, series: 'serie-01', category: 'Pedais' })),
  ...amplifiers.map((gear): GearAsset => ({
    ...gear, series: 'serie-02',
    category: gear.kind === 'cab' ? 'Gabinetes' : gear.kind === 'rack' ? 'Rack' : 'Amplificadores',
    statusLed: gear.ledCenter, ledDiameter: gear.ledWidth,
    rockerCenter: gear.rockerCenter ?? undefined, unlitLeds: [],
  })),
  ...studio.map((gear): GearAsset => ({
    ...gear, series: 'serie-03', category: gear.kind === 'pedal' ? 'Pedais' : 'Rack',
    probe: gear.meter ? { index: gear.index, parameters: gear.controls.map(parameterKey) } : undefined,
  })),
  // Série 04: os visores são do motor ao vivo, não do medidor offline da
  // Série 03 (sem probe: os índices locais 0 a 2 não são os de lá).
  ...mixing.map((gear): GearAsset => ({ ...gear, series: 'serie-04', category: 'Rack' })),
  ...series05.map((gear): GearAsset => ({
    ...gear, series: 'serie-05',
    chipAbove: !['stomp.saturator', 'stomp.bit-crusher'].includes(gear.id),
    category: gear.category === 'Amp' ? 'Amplificadores' : gear.category === 'Stomp' ? 'Pedais' : 'Rack',
  })),
];

// O motor ainda aceita este ID em presets antigos. Mantemos seu endereço
// de áudio e reutilizamos a geometria e o mapa de controles do pedal atual.
const oldScreamer = 'stomp.green-screamer-808-circuit';
const screamer = visualCatalog.find((gear) => gear.id === 'stomp.green-screamer');
if (screamer && engineCatalog.some((model) => model.id === oldScreamer)) {
  visualCatalog.push({ ...screamer, id: oldScreamer, legacyOf: screamer.id });
}

// Caixas de fábrica com som próprio. As duas antigas ficam só para os presets
// que já as usam: fora da biblioteca, com o som e a arte de sempre. Os lugares
// "visual." são para a IR do usuário. A arte é da Série 06A; a V30 e a Studio
// ficam com a da Série 02, que já traz o nome delas na placa.
const oldCabinets: Record<string, string> = {
  'cab.factory.brit-4x12': 'cab.factory.brit-4x12-closed', 'cab.factory.open-1x12': 'cab.factory.open-1x12-american',
};
const factoryCabinets: { id: string; artOf?: string }[] = [
  { id: 'cab.factory.brit-4x12-closed' }, { id: 'cab.factory.v30-4x12', artOf: 'visual.v30-4x12' },
  { id: 'cab.factory.studio-2x12', artOf: 'visual.studio-2x12' }, { id: 'cab.factory.open-1x12-american' },
  { id: 'cab.factory.chime-2x12' }, { id: 'cab.factory.tweed-4x10' },
];
const cabinetArt = new Map(visualCatalog.filter((gear) => gear.category === 'Gabinetes').map((gear) => [gear.id, { ...gear }]));
const newArt = new Map(series06a.map((gear): [string, GearAsset] => [gear.id,
  { ...gear, series: 'serie-06a', category: 'Gabinetes', unlitLeds: [] }]));
const firstCabinet = visualCatalog.findIndex((gear) => gear.category === 'Gabinetes');
visualCatalog.splice(firstCabinet, 0, ...factoryCabinets.map(({ id, artOf }): GearAsset =>
  ({ ...(artOf ? cabinetArt.get(artOf)! : newArt.get(id)!), id, family: 'Caixa de fábrica', ...(artOf ? { artOf } : {}) })));
for (const gear of visualCatalog) {
  if (oldCabinets[gear.id]) Object.assign(gear, { name: `${gear.name} (antiga)`, legacyOf: oldCabinets[gear.id], artOf: gear.id });
  if (gear.id.startsWith('visual.')) Object.assign(gear, newArt.get(gear.id), { family: 'Sua IR' });
}

// A arte fornece geometria. Receita, faixas e valores vêm do mesmo WASM usado
// no áudio, exportados por prepare:audio; não confiamos nos padrões do ZIP.
export const gearCatalog: GearAsset[] = visualCatalog.map((gear) => {
  const model = engineCatalog.find((entry) => entry.id === gear.id);
  if (!model) throw new Error(`Equipamento ausente no motor: ${gear.id}`);
  const names: Record<string, Record<string, string>> = aliases;
  const used = new Set<GearParameter>();
  const controls = model.controls.map((control) => {
    const key = `${control.module}:${control.id}`;
    const visualKey = names[gear.legacyOf ?? gear.id]?.[key] ?? key;
    const visual = gear.controls.find((entry) => parameterKey(entry) === visualKey);
    if (visual) used.add(visual);
    return { ...visual, ...control, visualKey, type: control.choices.length ? 'switch' : visual?.type ?? 'knob',
      choices: control.choices.length ? control.choices : null };
  });
  return { ...gear, requiresFile: model.requires, stereo: (model as EngineModel).stereo === true, controls,
    decorations: gear.controls.filter((control) => !used.has(control)).map((control) => ({ ...control, decorative: true })) };
});

// Split, Caminho e Merge não têm arte. Faixas e padrões vêm do motor.
export type RouteAsset = { id: string; name: string; controls: GearParameter[] };
const routeNames: Record<string, string> = { 'route.split': 'Split', 'route.branch': 'Caminho', 'route.merge': 'Merge' };
export const routeCatalog: RouteAsset[] = Object.entries(routeNames).map(([id, name]) => {
  const model = engineCatalog.find((entry) => entry.id === id);
  if (!model) throw new Error(`Rota ausente no motor: ${id}`);
  return { id, name, controls: model.controls.map((control) => ({ ...control, type: 'knob', choices: null })) };
});

// Quem tem loop de efeitos e quem pode entrar nele vem da receita do motor.
const loopFlags = new Map(engineCatalog.map((entry) => [entry.id, entry as { loop?: boolean; loopable?: boolean }]));
export const loopRules: LoopRules = {
  hasLoop: (gearId) => loopFlags.get(gearId)?.loop === true,
  loopable: (gearId) => loopFlags.get(gearId)?.loopable === true,
};

// Amp e caixa são lugares fixos da cadeia (audio/routing.ts). Cada amp pede a
// caixa do seu tipo; os que não estão aqui usam a 4×12 fechada.
const engineCategory = new Map(engineCatalog.map((entry) => [entry.id, (entry as EngineModel).category]));
const ampCabinets: Record<string, string> = {
  'amp.american-clean': 'cab.factory.open-1x12-american', 'amp.tweed-59': 'cab.factory.tweed-4x10', 'amp.chime-30': 'cab.factory.chime-2x12',
  'amp.modern-hi-gain': 'cab.factory.v30-4x12', 'amp.ironheart-120': 'cab.factory.v30-4x12', 'amp.ironheart-preamp': 'cab.factory.v30-4x12',
};
export const rigRules: RigRules = {
  ...loopRules,
  kindOf: (gearId) => engineCategory.get(gearId) === 'Amp' ? 'amp' : engineCategory.get(gearId) === 'Cabinet' ? 'cab' : 'other',
  cabFor: (ampId) => engineCategory.get(ampId) !== 'Amp' || ampId === 'amp.nam' ? undefined
    : ampCabinets[ampId] ?? 'cab.factory.brit-4x12-closed',
};

// Equipamentos com curva sobreamostrada aceitam o modo 1×, 2×, 4× ou 8×.
const oversampled = new Set(engineCatalog.filter((entry) => (entry as { oversampling?: boolean }).oversampling)
  .map((entry) => entry.id));
export const acceptsOversampling = (gearId: string) => oversampled.has(gearId);
export const oversamplingFactors = [1, 2, 4, 8] as const;
export const defaultOversampling = 4;

// Uma receita futura sem geometria ainda pode usar o editor simples.
export type PlainAsset = { id: string; name: string; category: string; family: string; description: string; stereo: boolean; controls: GearParameter[] };
const libraryCategory: Record<string, string> = { Stomp: 'Pedais', Rack: 'Rack', EQ: 'Rack', Amp: 'Amplificadores', Cabinet: 'Gabinetes' };
const familyNames: Record<string, string> = { Mixing: 'Mixagem', Pitch: 'Transposição', Modulation: 'Modulação', Dynamics: 'Dinâmica',
  Distortion: 'Distorção', Utility: 'Utilitário', Ambience: 'Ambiência', Saturation: 'Saturação' };
type EngineModel = { id: string; name?: string; category?: string; family?: string; description?: string; stereo?: boolean };
export const plainCatalog: PlainAsset[] = engineCatalog
  .filter((model) => !model.id.startsWith('route.') && !visualCatalog.some((gear) => gear.id === model.id))
  .map((model) => ({ id: model.id, name: (model as EngineModel).name || model.id,
    category: libraryCategory[(model as EngineModel).category ?? ''] ?? 'Rack',
    family: familyNames[(model as EngineModel).family ?? ''] ?? ((model as EngineModel).family || 'Efeito'),
    description: (model as EngineModel).description ?? '',
    stereo: (model as EngineModel).stereo === true,
    controls: model.controls.map((control) => ({ ...control, type: control.choices.length ? 'switch' : 'knob',
      choices: control.choices.length ? control.choices : null })) }));

// Os controles do segundo microfone só fazem algo com uma IR de mic B.
const secondMic = new Set(['0:blend', '0:offset', '0:invert']);
export const hasSecondMic = (item: Pick<RigItem, 'micB' | 'micBName'>) => Boolean(item.micB || item.micBName);
export function visibleControls<T extends GearParameter>(gear: { category?: string; controls: T[] }, item: RigItem): T[] {
  if (gear.category !== 'Gabinetes' || hasSecondMic(item)) return gear.controls;
  return gear.controls.filter((control) => !secondMic.has(parameterKey(control)));
}

export function itemName(item: Pick<RigItem, 'gearId'>) {
  return (gearCatalog.find((entry) => entry.id === item.gearId) ?? routeCatalog.find((entry) => entry.id === item.gearId)
    ?? plainCatalog.find((entry) => entry.id === item.gearId))?.name ?? item.gearId;
}

export function createRigItem(gearId: string, instanceId: string = crypto.randomUUID()): RigItem {
  const gear = gearCatalog.find((entry) => entry.id === gearId) ?? routeCatalog.find((entry) => entry.id === gearId)
    ?? plainCatalog.find((entry) => entry.id === gearId);
  if (!gear) throw new Error(`Equipamento desconhecido: ${gearId}`);
  return { instanceId, gearId, bypassed: false,
    values: Object.fromEntries(gear.controls.map((control) => [parameterKey(control), control.value])) };
}
export const gearCategories = ['Todos', 'Amplificadores', 'Gabinetes', 'Pedais', 'Rack'] as const;

// PNGs entram no bundle. Os GLBs vão comprimidos para models/ (vite.config.ts) e a cena Blender fica fora.
// A tela usa thumb, body e open. O preview e a vista de trás (rear) são só do
// pacote de arte e ficam fora do site.
const images = import.meta.glob<string>(['../../../../assets/gear/serie-*/*.*/**/*.png',
  '!../../../../assets/gear/serie-*/*.*/{preview,rear}.png'], {
  eager: true, query: '?url', import: 'default',
});
const sharedImages = import.meta.glob<string>('../../../../assets/gear/serie-*/_shared/*.png', {
  eager: true, query: '?url', import: 'default',
});

export function gearImage(gear: GearAsset, name: string, shared = false) {
  const path = `../../../../assets/gear/${gear.series}/${shared ? '_shared' : gear.artOf ?? gear.legacyOf ?? gear.id}/${name.replace(/\.png$/, '')}.png`;
  return (shared ? sharedImages : images)[path];
}

// Modelo 3D comprimido, servido ao lado da página (veja vite.config.ts). A
// série entra no caminho: as caixas "visual." têm um modelo em duas delas.
export function gearModelUrl(gear: GearAsset) {
  return `models/${gear.series}/${gear.artOf ?? gear.legacyOf ?? gear.id}.glb.gz`;
}

export function gearThumbnail(gear: GearAsset) {
  return gearImage(gear, 'thumb');
}

export function parameterKey(control: GearParameter) {
  return `${control.module}:${control.id}`;
}

// Semitons andam de um em um (o motor arredonda) e mostram o sinal.
export const parameterStep = (control: GearParameter) => control.choices || control.id === 'semitones' ? 1 : 'any';
export function parameterText(control: GearParameter, value: number) {
  if (control.id === 'semitones') {
    const steps = Math.round(value);
    return steps === 0 ? 'Original' : `${steps > 0 ? '+' : '−'}${Math.abs(steps)} ${Math.abs(steps) === 1 ? 'semitom' : 'semitons'}`;
  }
  // No Noise Gate os dois valores são posições do botão: mostra de 0 a 10.
  if ((control.id === 'threshold' && control.min === 0 && control.max < 0.06) || (control.id === 'release' && control.max === 1))
    return (10 * (value - control.min) / (control.max - control.min)).toLocaleString('pt-BR', { maximumFractionDigits: 1 });
  return control.choices?.[Math.round(value - control.min)]
    ?? new Intl.NumberFormat('pt-BR', { maximumFractionDigits: 3 }).format(value);
}
