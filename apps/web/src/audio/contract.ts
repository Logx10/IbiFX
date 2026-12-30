import { countItems, flatItems, maxRigItems, type RigItem } from './rig.ts';
import { routeError } from './routes.ts';

export const defaultControls = { gain: -12, lowCut: 100, output: -6 };
export type ControlId = keyof typeof defaultControls;
export type Controls = typeof defaultControls;
// Loudness da saída (BS.1770): LUFS e true peak em dBTP. Abaixo de -70 é silêncio.
export type Loudness = { momentary: number; shortTerm: number; integrated: number; truePeak: number };
// reduction: redução de ganho (dB) de cada compressor ou limitador de estúdio, por instanceId.
export type Levels = { input: number; output: number; loudness?: Loudness; reduction?: Record<string, number> };

export type DspStats = {
  blocks: number;
  frames: number;
  failedBlocks: number | null;
  overBudget?: number;
  averageMs?: number;
  p95Ms?: number;
  p99Ms?: number;
  budgetMs: number | null;
  latencySamples: number;
  inputMs: number | null;
  baseMs: number | null;
  outputMs: number | null;
  // Custo de cada item em ms por bloco, com a medição ligada (só no app).
  modules?: { instanceId: string; ms: number }[] | null;
};

// Recursos do app (IbiFX Studio). No navegador, AudioSession.tools é nulo.
export type TunerReading = { enabled: boolean; muted: boolean; valid: boolean; note: string; hz: number; cents: number };
export type DiLoopState = { state: 'empty' | 'recording' | 'ready' | 'playing'; take: number; recorded: number; playhead: number; loop: boolean };
// Uma tomada da guitarra. Tudo em segundos da música, na velocidade em que foi
// gravada: start e end são o que entra na pista; from e to, até onde dá para
// abrir as bordas.
export type GuitarTake = { id: number; speed: number; from: number; to: number; start: number; end: number };
// O que toca: pedaços de tomadas, em ordem e sem se sobrepor.
export type GuitarPiece = { id: number; take: number; start: number; end: number };
export type GuitarState = {
  recording: boolean;
  recorded: number;
  // Onde a gravação em curso começou.
  from: number;
  // Tocar os pedaços no lugar da guitarra ao vivo.
  listen: boolean;
  // Positivo adianta a guitarra gravada.
  offsetMs: number;
  takes: GuitarTake[];
  pieces: GuitarPiece[];
  // Velocidade em que os pedaços foram gravados: só tocam nela.
  speed: number;
  canUndo: boolean;
  canRedo: boolean;
  export: { running: boolean; progress: number; file: string; error: string } | null;
};
export type PracticeState = {
  // tempo: andamento achado na faixa, na velocidade normal; null se não há.
  // id muda a cada faixa aberta.
  track: { id?: number; name: string; seconds: number; tempo?: { bpm: number; steady: boolean; confidence: number } | null } | null;
  // Verdadeiro também durante a contagem.
  playing: boolean;
  // Um compasso de cliques antes de a música entrar; left: batidas que faltam.
  countIn?: { enabled: boolean; left: number };
  position: number;
  volume: number;
  // Velocidade de estudo da faixa, sem mudar o tom (0,5 a 1,25).
  speed: number;
  loop: { start: number; end: number; enabled: boolean };
  bpm: number;
  // Onde cai a batida 1, em segundos da faixa como ela está tocando.
  firstBeat?: number;
  metronome: boolean;
  metronomeVolume: number;
  // Bateria de estudo no mesmo tempo do metrônomo.
  drums?: { enabled: boolean; style: number; volume: number; styles: string[] };
  recording: { take: boolean; session: boolean; seconds: number; folder: string; files: string[] };
  guitar?: GuitarState;
  diLoop: DiLoopState;
  // Conversão de captador e o ajuste dela, em dB (−6 a 6).
  pickup: number;
  pickupTone?: number;
  pickupLevel?: number;
  profiling: boolean;
};
// Desenho da faixa aberta: pico e nível médio, de 0 a 255, a cada 10 ms da
// música original.
export type Wave = { peaks: number[]; levels: number[] };
export type ToolCommand =
  | { action: 'tuner'; enabled: boolean; muted: boolean }
  | { action: 'pickup'; mode: number; tone?: number; level?: number }
  | { action: 'profile'; enabled: boolean }
  | { action: 'load'; path: string; name: string }
  | { action: 'play' } | { action: 'pause' }
  | { action: 'countIn'; enabled: boolean }
  | { action: 'waveform' }
  | { action: 'seek'; seconds: number }
  | { action: 'loop'; start: number; end: number; enabled: boolean }
  | { action: 'bpm'; bpm: number }
  // O tempo 1 do compasso é agora.
  | { action: 'downbeat' }
  | { action: 'metronome'; enabled: boolean; volume: number }
  | { action: 'volume'; volume: number }
  | { action: 'speed'; speed: number }
  | { action: 'drums'; enabled: boolean; style: number; volume: number }
  | { action: 'record'; kind: 'take' | 'session'; on: boolean }
  | { action: 'guitar'; command: 'record' | 'stop' | 'cancelExport' | 'undo' | 'redo' }
  | { action: 'guitar'; command: 'wave'; id: number }
  // Sem piece, a tomada entra no lugar dela; com piece, só troca esse pedaço.
  | { action: 'guitar'; command: 'place'; take: number; piece?: number }
  | { action: 'guitar'; command: 'remove'; take: number }
  // Os dois agem no cursor do motor.
  | { action: 'guitar'; command: 'split' }
  | { action: 'guitar'; command: 'trimHere'; edge: 'start' | 'end' }
  | { action: 'guitar'; command: 'trim'; piece: number; start: number; end: number }
  | { action: 'guitar'; command: 'erase'; piece: number }
  | { action: 'guitar'; command: 'listen'; enabled: boolean }
  | { action: 'guitar'; command: 'offset'; ms: number }
  | { action: 'guitar'; command: 'export'; kind: 'mix' | 'guitar' }
  | { action: 'diLoop'; command: 'record' | 'stopRecord' | 'play' | 'stop' | 'clear' }
  | { action: 'diLoop'; command: 'loop'; loop: boolean };

export interface StudioTools {
  tuner(): Promise<TunerReading>;
  practice(): Promise<PracticeState>;
  run(command: ToolCommand): Promise<unknown>;
  waveform(): Promise<Wave>;
  // Picos da tomada, de 0 a 255, a cada 10 ms, de from até to.
  takeWave(id: number): Promise<number[]>;
  // Faixa de prática (.wav, .mp3 ou .flac) escolhida na tela.
  loadTrack(file: File): Promise<void>;
  // Mostra uma gravação no Finder ou no Explorer.
  reveal(path: string): Promise<boolean>;
}

// Cena de um preset: um slot por módulo dos itens, na ordem do motor. A
// interface não lê os slots; só os guarda enquanto a estrutura não muda.
export type PresetScene = {
  index: number; name: string; color: number; transitionMs: number; midiProgram: number; outputDb: number;
  slots: { type: string; bypassed: boolean; parameters: Record<string, number> }[];
};

export type SessionOptions = {
  // Nome do preset; o plugin o guarda no projeto.
  name?: string;
  controls: Controls;
  items: RigItem[];
  onError: (message: string) => void;
  // Ganho da cadeia salvo no preset, separado da saída global da sessão.
  outputDb?: number;
  scenes?: PresetScene[];
};

export type EngineState = {
  pending: number;
  sceneMask: number;
  items: (Omit<RigItem, 'file'> & { solo?: boolean })[];
  controls: Controls;
};

export type Edit =
  | { type: 'control'; id: ControlId; value: number }
  | { type: 'parameter'; instanceId: string; key: string; value: number }
  | { type: 'bypass'; instanceId: string; bypassed: boolean }
  | { type: 'solo'; instanceId: string; solo: boolean }
  | { type: 'bypassPolicy'; mode: number; seconds: number };

export type Query =
  | { type: 'state' }
  | { type: 'scenes' }
  | { type: 'saveScene'; index: number; transitionMs: number }
  | { type: 'setScene'; index: number };

export interface AudioSession {
  readonly backend: 'wasm' | 'native';
  readonly sampleRate: number;
  setControl(id: ControlId, value: number): void;
  setParameter(instanceId: string, key: string, value: number): void;
  setBypassed(instanceId: string, bypassed: boolean): void;
  // Solo de um caminho: só no Split e no Branch.
  setSolo(instanceId: string, solo: boolean): void;
  setBypassPolicy(mode: number, seconds: number): void;
  getState(): Promise<EngineState>;
  // Cenas salvas no motor, para gravar o preset.
  getScenes(): Promise<PresetScene[]>;
  saveScene(index: number, transitionMs?: number): Promise<boolean>;
  setScene(index: number): Promise<boolean>;
  requestStats(receive: (stats: DspStats) => void): void;
  readLevels(): Levels;
  // Espectro da saída em bandas de 1/6 de oitava a partir de 20 Hz (dB).
  readSpectrum(): Promise<number[] | null>;
  // Zera o loudness integrado e o true peak.
  resetLoudness(): void;
  stop(): Promise<void>;
  readonly tools: StudioTools | null;
  // Troca a cadeia sem fechar a sessão (só no app). Sem isto, a interface
  // para e reinicia o áudio para mudar a estrutura.
  rebuild?(options: Omit<SessionOptions, 'onError'>): Promise<void>;
  // Só no plugin: o nome do preset vai no projeto do DAW.
  setName?(name: string): void;
}

// O rig que já está tocando quando a tela do plugin abre.
export type AttachedRig = { items: RigItem[]; controls: Controls; outputDb: number; scenes: PresetScene[]; name: string; problem: string };

export interface AudioEngine {
  start(options: SessionOptions): Promise<AudioSession>;
  // Só no plugin: o som é do DAW e não começa nem para com a tela.
  attach?(onError: (message: string) => void): Promise<{ session: AudioSession; rig: AttachedRig }>;
}

// Alterações estruturais e arquivos fazem parte do rig preparado na partida.
// Em execução só passam comandos escalares, estado e telemetria.
export function validateRig(options: SessionOptions) {
  const { gain, output, lowCut } = options.controls;
  if (![gain, output, lowCut].every(Number.isFinite) || gain < -24 || gain > 12 ||
      output < -24 || output > 12 || lowCut < 20 || lowCut > 250)
    throw new Error('Controle global inválido.');
  const ids = new Set<string>();
  // O loop fica num só nível e não carrega arquivos. Quem pode ter loop e
  // quem pode entrar nele o motor confere pela receita.
  for (const item of options.items) {
    if (item.loop !== undefined && !Array.isArray(item.loop)) throw new Error('Loop de efeitos inválido.');
    for (const entry of item.loop ?? [])
      if (entry.loop !== undefined || entry.file) throw new Error(`Equipamento não permitido no loop: ${entry.gearId}.`);
  }
  for (const item of flatItems(options.items))
    if (item.oversampling !== undefined && ![1, 2, 4, 8].includes(item.oversampling))
      throw new Error('Oversampling deve ser 1, 2, 4 ou 8.');
  if (countItems(options.items) > maxRigItems) throw new Error('A cadeia deve ter no máximo 16 equipamentos.');
  const route = routeError(options.items);
  if (route) throw new Error(`${route}.`);
  if (options.outputDb !== undefined && (!Number.isFinite(options.outputDb) || options.outputDb < -60 || options.outputDb > 12))
    throw new Error('Saída do preset inválida.');
  if (options.scenes !== undefined && (!Array.isArray(options.scenes) || options.scenes.length > 4))
    throw new Error('Cenas do preset inválidas.');
  for (const item of flatItems(options.items)) {
    if (!item.instanceId || ids.has(item.instanceId)) throw new Error('Identidade de equipamento inválida ou repetida.');
    ids.add(item.instanceId);
    if (!Object.values(item.values).every(Number.isFinite)) throw new Error('Parâmetro inválido.');
    const nam = item.gearId === 'amp.nam';
    if (item.file && item.file.size > (nam ? 32 : 4) * 1024 * 1024) throw new Error(nam ? 'O modelo NAM deve ter até 32 MB.' : 'A IR deve ter até 4 MB.');
    const wanted = item.fileName ? ` (o preset pede ${item.fileName})` : '';
    if (nam && !item.file) throw new Error(`Escolha um arquivo .nam no NAM Model antes de iniciar${wanted}.`);
    if (item.gearId.startsWith('visual.') && !item.file) throw new Error(`Escolha uma IR .wav no gabinete “Sua IR” antes de iniciar${wanted}.`);
    if ((item.micB || item.micBName) && !item.gearId.startsWith('cab.') && !item.gearId.startsWith('visual.'))
      throw new Error(`Mic B só existe em gabinetes: ${item.gearId}.`);
    if (item.micB && item.micB.size > 4 * 1024 * 1024) throw new Error('A IR do mic B deve ter até 4 MB.');
    if ((item.micColor || item.micColorName) && !item.gearId.startsWith('cab.') && !item.gearId.startsWith('visual.'))
      throw new Error(`IR de microfone só existe em gabinetes: ${item.gearId}.`);
    if (item.micColor && item.micColor.size > 4 * 1024 * 1024) throw new Error('A IR de microfone deve ter até 4 MB.');
  }
}

export function sessionCommands(send: (edit: Edit) => void, ask: (query: Query) => Promise<unknown>) {
  return {
    setControl(id: ControlId, value: number) { send({ type: 'control', id, value }); },
    setParameter(instanceId: string, key: string, value: number) {
      send({ type: 'parameter', instanceId, key, value });
    },
    setBypassed(instanceId: string, bypassed: boolean) { send({ type: 'bypass', instanceId, bypassed }); },
    setSolo(instanceId: string, solo: boolean) { send({ type: 'solo', instanceId, solo }); },
    setBypassPolicy(mode: number, seconds: number) { send({ type: 'bypassPolicy', mode, seconds }); },
    getState: () => ask({ type: 'state' }) as Promise<EngineState>,
    getScenes: () => ask({ type: 'scenes' }) as Promise<PresetScene[]>,
    saveScene: (index: number, transitionMs = 20) =>
      ask({ type: 'saveScene', index, transitionMs }) as Promise<boolean>,
    setScene: (index: number) => ask({ type: 'setScene', index }) as Promise<boolean>,
  };
}
