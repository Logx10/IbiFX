import type { PresetScene } from './contract.ts';
import type { RigItem } from './rig.ts';

// O conversor é o mesmo C++ do motor (apps/engine/PresetBridge), num WASM
// próprio da thread da interface, carregado só ao abrir ou salvar um preset
// ou ao escolher um modelo NAM, que ele confere e mede (src/NamDiagnostics).
type PresetModule = {
  _ibifx_preset_to_rig(text: number): number;
  _ibifx_rig_to_preset(json: number): number;
  _ibifx_nam_report(text: number, label: number, rate: number, block: number): number;
  _ibifx_preset_error(): number;
  _free(pointer: number): void;
  UTF8ToString(pointer: number): string;
  stringToNewUTF8(text: string): number;
};

// mic 'b' marca a IR do segundo microfone de um gabinete.
export type PresetFile = { instanceId: string; kind: 'ir' | 'nam'; name: string; path: string; mic?: 'b' | 'color' };
export type OpenedPreset = {
  name: string;
  outputDb: number;
  items: RigItem[];
  scenes: PresetScene[];
  // Arquivos que a pessoa precisa escolher e o que foi aproximado.
  files: PresetFile[];
  notes: string[];
  format: number;
};
export type PresetDocument = { name: string; outputDb: number; items: RigItem[]; scenes: PresetScene[] };

export const presetExtension = '.ibifxpreset';

// Diagnóstico de um modelo NAM, na taxa e no bloco do motor web.
export type NamReport = {
  name: string; modeledBy: string; gear: string; version: string; architecture: string; core: string;
  modelRate: number | null; loudness: number | null; inputLevel: number | null; outputLevel: number | null;
  validationEsr: number | null; weights: number; sizes: number[];
  engineRate: number; blockSize: number; processingRate: number; resampled: boolean; latency: number;
  // Fração de um núcleo, em média e no bloco mais lento.
  load: number; worstBlock: number; corrected: number; notes: string[];
  // O mesmo texto do desktop e da linha de comando.
  lines: string[];
};
// O worklet roda a 48 kHz quando há NAM, em blocos de 128 amostras.
export const namEngineRate = 48000;
export const namBlockSize = 128;

function call(module: PresetModule, convert: (pointer: number) => number, input: string) {
  const pointer = module.stringToNewUTF8(input);
  try {
    const result = convert(pointer);
    if (!result) throw new Error(module.UTF8ToString(module._ibifx_preset_error()) || 'Não foi possível ler o arquivo.');
    return module.UTF8ToString(result);
  } finally {
    module._free(pointer);
  }
}

// Sem arquivos: o preset guarda só o nome da IR ou do NAM escolhido.
const plain = ({ file, fileName, micB, micBName, micColor, micColorName, loop, ...item }: RigItem): object => ({
  ...item,
  ...(file?.name ?? fileName ? { fileName: file?.name ?? fileName } : {}),
  ...(micB?.name ?? micBName ? { micBName: micB?.name ?? micBName } : {}),
  ...(micColor?.name ?? micColorName ? { micColorName: micColor?.name ?? micColorName } : {}),
  ...(loop ? { loop: loop.map(plain) } : {}),
});

export function presetConverter(module: PresetModule) {
  return {
    open(text: string): OpenedPreset {
      const opened = JSON.parse(call(module, (p) => module._ibifx_preset_to_rig(p), text)) as OpenedPreset;
      const wanted = new Map(opened.files.filter((file) => !file.mic).map((file) => [file.instanceId, file.name]));
      const second = new Map(opened.files.filter((file) => file.mic === 'b').map((file) => [file.instanceId, file.name]));
      const color = new Map(opened.files.filter((file) => file.mic === 'color').map((file) => [file.instanceId, file.name]));
      opened.items = opened.items.map((item) => ({ ...item,
        ...(wanted.has(item.instanceId) ? { fileName: wanted.get(item.instanceId) } : {}),
        ...(second.has(item.instanceId) ? { micBName: second.get(item.instanceId) } : {}),
        ...(color.has(item.instanceId) ? { micColorName: color.get(item.instanceId) } : {}) }));
      return opened;
    },
    namReport(text: string, label: string, rate = namEngineRate, block = namBlockSize): NamReport {
      const name = module.stringToNewUTF8(label);
      try {
        return JSON.parse(call(module, (p) => module._ibifx_nam_report(p, name, rate, block), text)) as NamReport;
      } finally {
        module._free(name);
      }
    },
    save(document: PresetDocument): string {
      return call(module, (p) => module._ibifx_rig_to_preset(p),
        JSON.stringify({ ...document, items: document.items.map(plain) }));
    },
  };
}
export type PresetConverter = ReturnType<typeof presetConverter>;

let loading: Promise<PresetConverter> | null = null;
export function loadPresetConverter(): Promise<PresetConverter> {
  loading ??= (async () => {
    const url = `${import.meta.env?.BASE_URL ?? './'}audio/ibifx-presets.mjs`;
    const { default: create } = await import(/* @vite-ignore */ new URL(url, document.baseURI).href);
    return presetConverter(await create() as PresetModule);
  })();
  loading.catch(() => { loading = null; });
  return loading;
}

// Um diagnóstico por arquivo escolhido: reabrir o mesmo File não mede de novo.
const namReports = new WeakMap<File, Promise<NamReport>>();
export function analyzeNamFile(file: File): Promise<NamReport> {
  let report = namReports.get(file);
  if (!report) {
    report = (async () => (await loadPresetConverter()).namReport(await file.text(), file.name))();
    namReports.set(file, report);
  }
  return report;
}

// As cenas têm um slot por módulo. Valem enquanto a sequência de
// equipamentos, com os loops, for a mesma em que foram gravadas.
export const structureKey = (items: readonly RigItem[]) => items.map((item) =>
  item.gearId + (item.loop?.length ? `[${item.loop.map((entry) => entry.gearId).join(',')}]` : '')).join('|');

export function presetFileName(name: string) {
  const base = name.normalize('NFC').replace(/[\\/:*?"<>|\u0000-\u001f]+/g, ' ').replace(/\s+/g, ' ').trim().slice(0, 80) || 'Preset';
  return base + presetExtension;
}
