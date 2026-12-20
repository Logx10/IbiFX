import pedals from '../../../../assets/gear/serie-01/catalogo.json';
import amplifiers from '../../../../assets/gear/serie-02/catalogo.json';
import engineCatalog from '../../public/audio/gear-catalog.json';
import type { RigItem } from '../audio/rig';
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

export function createRigItem(gearId: string, instanceId: string = crypto.randomUUID()): RigItem {
  const gear = gearCatalog.find((entry) => entry.id === gearId);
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

export function parameterText(control: GearParameter, value: number) {
  return control.choices?.[Math.round(value - control.min)]
    ?? new Intl.NumberFormat('pt-BR', { maximumFractionDigits: 3 }).format(value);
}
