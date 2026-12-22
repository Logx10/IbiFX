import pedals from '../../../../assets/gear/serie-01/catalogo.json';
import amplifiers from '../../../../assets/gear/serie-02/catalogo.json';
import engineCatalog from '../../public/audio/gear-catalog.json';
import type { RigItem } from '../audio/rig';
import type { LoopRules } from '../audio/routes';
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
  decorative?: boolean;
};

export type GearAsset = {
  id: string;
  name: string;
  family: string;
  series: 'serie-01' | 'serie-02';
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
};

const visualCatalog: GearAsset[] = [
  ...pedals.map((gear): GearAsset => ({ ...gear, series: 'serie-01', category: 'Pedais' })),
  ...amplifiers.map((gear): GearAsset => ({
    ...gear, series: 'serie-02',
    category: gear.kind === 'cab' ? 'Gabinetes' : gear.kind === 'rack' ? 'Rack' : 'Amplificadores',
    statusLed: gear.ledCenter, ledDiameter: gear.ledWidth,
    rockerCenter: gear.rockerCenter ?? undefined, unlitLeds: [],
  })),
];
// A arte fornece geometria. Receita, faixas e valores vêm do mesmo WASM usado
// no áudio, exportados por prepare:audio; não confiamos nos padrões do ZIP.
export const gearCatalog: GearAsset[] = visualCatalog.map((gear) => {
  const model = engineCatalog.find((entry) => entry.id === gear.id);
  if (!model) throw new Error(`Equipamento ausente no motor: ${gear.id}`);
  const names: Record<string, Record<string, string>> = aliases;
  const used = new Set<GearParameter>();
  const controls = model.controls.map((control) => {
    const key = `${control.module}:${control.id}`;
    const visualKey = names[gear.id]?.[key] ?? key;
    const visual = gear.controls.find((entry) => parameterKey(entry) === visualKey);
    if (visual) used.add(visual);
    return { ...visual, ...control, type: control.choices.length ? 'switch' : visual?.type ?? 'knob',
      choices: control.choices.length ? control.choices : null };
  });
  return { ...gear, requiresFile: model.requires, controls,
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

// Equipamentos com curva sobreamostrada aceitam o modo 1×, 2×, 4× ou 8×.
const oversampled = new Set(engineCatalog.filter((entry) => (entry as { oversampling?: boolean }).oversampling)
  .map((entry) => entry.id));
export const acceptsOversampling = (gearId: string) => oversampled.has(gearId);
export const oversamplingFactors = [1, 2, 4, 8] as const;
export const defaultOversampling = 4;

// Receitas do motor ainda sem arte (delays e reverbs de rack, variações de
// pedal, EQs, transposição). Entram pela biblioteca como cards de texto ou
// por presets, e ganham um editor simples.
export type PlainAsset = { id: string; name: string; category: string; family: string; description: string; stereo: boolean; controls: GearParameter[] };
const libraryCategory: Record<string, string> = { Stomp: 'Pedais', Rack: 'Rack', EQ: 'Rack', Amp: 'Amplificadores', Cabinet: 'Gabinetes' };
const familyNames: Record<string, string> = { Pitch: 'Transposição', Modulation: 'Modulação', Dynamics: 'Dinâmica',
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

// Só as imagens entram no frontend. A cena Blender e os GLBs são fontes de arte.
const images = import.meta.glob<string>('../../../../assets/gear/serie-*/*.*/**/*.png', {
  eager: true, query: '?url', import: 'default',
});
const sharedImages = import.meta.glob<string>('../../../../assets/gear/serie-*/_shared/*.png', {
  eager: true, query: '?url', import: 'default',
});

export function gearImage(gear: GearAsset, name: string, shared = false) {
  const path = `../../../../assets/gear/${gear.series}/${shared ? '_shared' : gear.id}/${name.replace(/\.png$/, '')}.png`;
  return (shared ? sharedImages : images)[path];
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
  return control.choices?.[Math.round(value - control.min)]
    ?? new Intl.NumberFormat('pt-BR', { maximumFractionDigits: 3 }).format(value);
}
