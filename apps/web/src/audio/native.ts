import { sessionCommands, validateRig, type AudioEngine, type AudioSession, type DspStats,
  type Edit, type Levels, type PracticeState, type PresetScene, type Query, type SessionOptions,
  type AttachedRig, type StudioTools, type ToolCommand, type TunerReading, type Wave } from './contract.ts';
import type { RigItem } from './rig';
import { buildMismatch, type BuildInfo } from './build.ts';

type NativeItem = Omit<RigItem, 'file' | 'micB' | 'micColor'> & { filePath?: string; micBPath?: string; micColorPath?: string };
type NativeCommand = Edit | Query
  | { type: 'start' | 'rebuild'; items: NativeItem[]; controls: SessionOptions['controls']; outputDb: number; scenes: PresetScene[]; name?: string }
  | { type: 'name'; name: string }
  | { type: 'meters' | 'stats' | 'stop' | 'info' | 'tuner' | 'practice' | 'spectrum' | 'resetLoudness' | 'rig' }
  | ({ type: 'tool' } & ToolCommand);

// O que o arquivo escolhido vai ser: limita tamanho e extensão no host.
export type FileKind = 'nam' | 'ir' | 'track';
export type ResolveFile = (file: File, kind: FileKind) => Promise<string>;
// O caminho inverso: o arquivo que um projeto do DAW usa, de volta como File.
export type RestoreFile = (path: string) => Promise<File>;

// Implementado pelo host local. Cada conexão tem um único dono e processa
// os pedidos na ordem de emissão. A UI não recebe acesso a processos ou disco.
export interface NativeBridge {
  request(command: NativeCommand): Promise<unknown>;
  close(): Promise<void>;
}

export class NativeAudioEngine implements AudioEngine {
  private readonly open: () => Promise<NativeBridge>;
  private readonly resolveFile?: ResolveFile;
  private readonly build: BuildInfo | null;
  private readonly reveal?: (path: string) => Promise<boolean>;

  // build: a identidade esperada do executável; nulo não confere.
  // reveal: mostra uma gravação no sistema, quando o host oferece.
  constructor(open: () => Promise<NativeBridge>, resolveFile: ResolveFile | undefined, build: BuildInfo | null,
    reveal?: (path: string) => Promise<boolean>) {
    this.open = open;
    this.resolveFile = resolveFile;
    this.build = build;
    this.reveal = reveal;
  }

  // A tela do plugin se liga ao rig que o DAW já está tocando. Nada reinicia.
  async attachTo(restore: RestoreFile, onError: (message: string) => void): Promise<{ session: AudioSession; rig: AttachedRig }> {
    const bridge = await this.open();
    if (this.build) {
      const mismatch = buildMismatch(await bridge.request({ type: 'info' }) as Partial<BuildInfo>, this.build);
      if (mismatch) throw new Error(mismatch);
    }
    const { sampleRate, items, ...rig } = await bridge.request({ type: 'rig' }) as
      Omit<AttachedRig, 'items'> & { sampleRate: number; items: NativeItem[] };
    const restored = await Promise.all(items.map(async ({ filePath, micBPath, micColorPath, ...item }): Promise<RigItem> => ({ ...item,
      ...(filePath ? { file: await restore(filePath) } : {}),
      ...(micBPath ? { micB: await restore(micBPath) } : {}),
      ...(micColorPath ? { micColor: await restore(micColorPath) } : {}) })));
    return { session: this.session(bridge, sampleRate, onError), rig: { ...rig, items: restored } };
  }

  // Os arquivos viram caminhos no disco; o resto do item vai como está.
  private async nativeItems(options: Omit<SessionOptions, 'onError'>) {
    validateRig({ ...options, onError() {} });
    const items: NativeItem[] = [];
    for (const { file, fileName: _name, micB, micBName: _micBName, micColor, micColorName: _micColorName, ...whole } of options.items) {
      const item: NativeItem = whole.loop ? { ...whole, loop: whole.loop.map(({ file: _file, fileName: _inner, micB: _b, micBName: _bName, micColor: _c, micColorName: _cName, ...entry }) => entry) } : whole;
      if ((file || micB || micColor) && !this.resolveFile) throw new Error('O host não oferece seleção de arquivos locais.');
      if (micB) item.micBPath = await this.resolveFile!(micB, 'ir');
      if (micColor) item.micColorPath = await this.resolveFile!(micColor, 'ir');
      if (file) item.filePath = await this.resolveFile!(file, whole.gearId === 'amp.nam' ? 'nam' : 'ir');
      items.push(item);
    }
    return items;
  }

  async start(options: SessionOptions): Promise<AudioSession> {
    const items = await this.nativeItems(options);
    const bridge = await this.open();
    let sampleRate: number;
    try {
      // O executável nativo é instalado à parte da interface: confere antes.
      if (this.build) {
        const mismatch = buildMismatch(await bridge.request({ type: 'info' }) as Partial<BuildInfo>, this.build);
        if (mismatch) throw new Error(mismatch);
      }
      // A página é a única dona do motor: uma sessão que sobrou de antes de
      // recarregar a tela é encerrada (parar sem sessão não faz nada).
      await bridge.request({ type: 'stop' });
      const ready = await bridge.request({ type: 'start', items, controls: options.controls,
        outputDb: options.outputDb ?? 0, scenes: options.scenes ?? [], name: options.name }) as { sampleRate: number };
      if (!Number.isFinite(ready?.sampleRate) || ready.sampleRate <= 0) throw new Error('Taxa de áudio inválida.');
      sampleRate = ready.sampleRate;
    } catch (error) {
      await bridge.close();
      throw error;
    }
    return this.session(bridge, sampleRate, options.onError);
  }

  private session(bridge: NativeBridge, sampleRate: number, onError: (message: string) => void): AudioSession {
    let stopped = false;
    let reading = false;
    let measuring = false;
    let levels: Levels = { input: 0, output: 0 };
    const fail = (error: unknown) => {
      if (!stopped) onError(error instanceof Error ? error.message : 'Erro no motor nativo.');
    };

    const ask = async <T>(command: NativeCommand) => {
      if (stopped) throw new Error('Sessão parada.');
      return await bridge.request(command) as T;
    };
    const { resolveFile, reveal } = this;
    const tools: StudioTools = {
      tuner: () => ask<TunerReading>({ type: 'tuner' }),
      practice: () => ask<PracticeState>({ type: 'practice' }),
      run: (command) => ask({ type: 'tool', ...command }),
      waveform: () => ask<Wave>({ type: 'tool', action: 'waveform' }),
      takeWave: (id) => ask<number[]>({ type: 'tool', action: 'guitar', command: 'wave', id }),
      async loadTrack(file) {
        if (!resolveFile) throw new Error('O host não oferece seleção de arquivos locais.');
        await ask({ type: 'tool', action: 'load', path: await resolveFile(file, 'track'), name: file.name });
      },
      reveal: async (path) => reveal ? reveal(path) : false,
    };
    const prepare = (next: Omit<SessionOptions, 'onError'>) => this.nativeItems(next);
    return {
      backend: 'native',
      sampleRate,
      tools,
      async rebuild(next) {
        const items = await prepare(next);
        await ask({ type: 'rebuild', items, controls: next.controls, outputDb: next.outputDb ?? 0, scenes: next.scenes ?? [], name: next.name });
      },
      setName(name) {
        if (!stopped) void bridge.request({ type: 'name', name }).catch(fail);
      },
      ...sessionCommands((edit) => {
        if (!stopped) void bridge.request(edit).catch(fail);
      }, async (query) => {
        if (stopped) throw new Error('Sessão parada.');
        const response = await bridge.request(query);
        if (stopped) throw new Error('Sessão parada.');
        return response;
      }),
      readLevels() {
        if (!stopped && !reading) {
          reading = true;
          void bridge.request({ type: 'meters' }).then((result) => {
            if (!stopped) levels = result as Levels;
          }, fail).finally(() => { reading = false; });
        }
        return levels;
      },
      async readSpectrum() {
        if (stopped) return null;
        const bands = await bridge.request({ type: 'spectrum' });
        return !stopped && Array.isArray(bands) ? bands as number[] : null;
      },
      resetLoudness() {
        if (!stopped) void bridge.request({ type: 'resetLoudness' }).catch(fail);
      },
      requestStats(receive) {
        if (stopped || measuring) return;
        measuring = true;
        void bridge.request({ type: 'stats' }).then((stats) => {
          if (!stopped) receive(stats as DspStats);
        }, fail).finally(() => { measuring = false; });
      },
      async stop() {
        if (stopped) return;
        stopped = true;
        try { await bridge.request({ type: 'stop' }); }
        finally { await bridge.close(); }
      },
    };
  }
}
