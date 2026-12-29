import { buildMismatch, type BuildInfo } from './build.ts';
import { sessionCommands, validateRig, type AudioEngine, type AudioSession, type DspStats,
  type Levels, type SessionOptions } from './contract.ts';
export { defaultControls } from './contract.ts';

function milliseconds(seconds?: number) {
  return seconds !== undefined && Number.isFinite(seconds) && seconds >= 0 ? seconds * 1000 : null;
}

const audioUrl = (name: string) => `${import.meta.env?.BASE_URL ?? './'}audio/${name}`;

// A sessão é dona do microfone e do AudioContext. React apenas envia controles
// e consulta os medidores; todo processamento continua dentro do AudioWorklet.
// build: a identidade esperada do motor; nulo não confere (só em testes).
export async function createAudioSession(options: SessionOptions, build: BuildInfo | null): Promise<AudioSession> {
  if (!navigator.mediaDevices?.getUserMedia || !window.AudioContext) {
    throw new Error('Áudio indisponível. Use um navegador compatível em localhost ou HTTPS.');
  }
  const needsNam = options.items.some((item) => item.gearId === 'amp.nam');
  validateRig(options);
  const context = new AudioContext({ latencyHint: 'interactive', ...(needsNam ? { sampleRate: 48000 } : {}) });
  let stream: MediaStream | null = null;
  let node: AudioWorkletNode | null = null;
  let pendingStats: ((stats: DspStats) => void) | null = null;
  let levels: Levels = { input: 0, output: 0 };
  let reading = false;
  let stopped = false;
  let nextId = 0;
  const pending = new Map<number, { resolve: (value: unknown) => void; reject: (error: Error) => void }>();
  const stop = async () => {
    if (stopped) return;
    pendingStats = null;
    stopped = true;
    for (const query of pending.values()) query.reject(new Error('Sessão parada.'));
    pending.clear();
    stream?.getTracks().forEach((track) => track.stop());
    node?.port.postMessage({ type: 'dispose' });
    node?.disconnect();
    if (context.state !== 'closed') await context.close();
  };

  try {
    // Retoma o contexto durante o gesto do usuário, antes de carregar arquivos.
    await context.resume();
    const files: Record<string, ArrayBuffer> = {};
    const factoryIrs: Record<string, [string, string]> = {
      'cab.factory.brit-4x12': ['/brit.wav', 'default-cabinet.wav'],
      'cab.factory.open-1x12': ['/open.wav', 'open-cabinet.wav'],
      'cab.factory.brit-4x12-closed': ['/brit-closed.wav', 'brit-closed-cabinet.wav'],
      'cab.factory.v30-4x12': ['/v30.wav', 'v30-cabinet.wav'],
      'cab.factory.studio-2x12': ['/studio.wav', 'studio-cabinet.wav'],
      'cab.factory.open-1x12-american': ['/open-american.wav', 'open-american-cabinet.wav'],
      'cab.factory.chime-2x12': ['/chime.wav', 'chime-cabinet.wav'],
      'cab.factory.tweed-4x10': ['/tweed.wav', 'tweed-cabinet.wav'],
    };
    const items = [];
    for (let index = 0; index < options.items.length; index++) {
      const { file, micB, micBName: _micBName, micColor, micColorName: _micColorName, ...rest } = options.items[index];
      const item: typeof rest & { micBPath?: string; micColorPath?: string } = rest;
      if (micB) {
        item.micBPath = `/item-${index}-b.wav`;
        files[item.micBPath] = await micB.arrayBuffer();
      }
      if (micColor) {
        item.micColorPath = `/item-${index}-mic.wav`;
        files[item.micColorPath] = await micColor.arrayBuffer();
      }
      if (file) {
        const filePath = `/item-${index}.${item.gearId === 'amp.nam' ? 'nam' : 'wav'}`;
        files[filePath] = await file.arrayBuffer();
        items.push({ ...item, filePath });
      } else {
        if (factoryIrs[item.gearId]) {
          const [path, asset] = factoryIrs[item.gearId];
          if (!files[path]) {
            const response = await fetch(audioUrl(asset));
            if (!response.ok) throw new Error('A IR de fábrica não foi encontrada.');
            files[path] = await response.arrayBuffer();
          }
        }
        items.push(item);
      }
    }
    // O loop não leva arquivos; a validação já recusou um que tivesse.
    for (const item of items) {
      delete item.fileName;
      if (item.loop) item.loop = item.loop.map(({ file: _file, fileName: _name, micB: _b, micBName: _bName, micColor: _c, micColorName: _cName, ...entry }) => entry);
    }
    stream = await navigator.mediaDevices.getUserMedia({
      audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false },
      video: false,
    });
    await context.audioWorklet.addModule(audioUrl('processor.js'));
    node = new AudioWorkletNode(context, 'ibifx-core', {
      numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2],
      processorOptions: { files, items, controls: options.controls, outputDb: options.outputDb ?? 0, scenes: options.scenes ?? [],
        build },
    });
    const processor = node;
    await new Promise<void>((resolve, reject) => {
      let ready = false;
      const timeout = window.setTimeout(() => reject(new Error('O motor de áudio demorou demais para iniciar.')), 30000);
      const fail = (message: string) => {
        window.clearTimeout(timeout);
        if (stopped) return;
        if (ready) options.onError(message);
        else reject(new Error(message));
      };
      processor.port.onmessage = ({ data }) => {
        if (data?.type === 'ready') {
          ready = true;
          window.clearTimeout(timeout);
          resolve();
        } else if (data?.type === 'result') {
          const query = pending.get(data.requestId);
          pending.delete(data.requestId);
          query?.resolve(data.result);
        } else if (!stopped && data?.type === 'meters') {
          levels = { input: data.input, output: data.output };
          if (data.loudness) levels.loudness = data.loudness;
          if (data.reduction) levels.reduction = data.reduction;
          reading = false;
        } else if (data?.type === 'stats' && pendingStats) {
          const receive = pendingStats;
          pendingStats = null;
          const settings = stream?.getAudioTracks?.()[0]?.getSettings?.() as { latency?: number } | undefined;
          receive({
            blocks: data.blocks, frames: data.frames, failedBlocks: data.failedBlocks,
            budgetMs: data.frames ? data.frames * 1000 / context.sampleRate : null,
            latencySamples: data.latencySamples, inputMs: milliseconds(settings?.latency),
            baseMs: milliseconds(context.baseLatency), outputMs: milliseconds(context.outputLatency),
          });
        } else if (data?.type === 'error') fail(data.message);
        else if (data?.type === 'build') fail((build && buildMismatch(data.build, build)) ?? 'Build do motor inválido.');
      };
      processor.onprocessorerror = () => fail('O motor de áudio parou de processar.');
    });

    const source = context.createMediaStreamSource(stream);
    source.connect(processor).connect(context.destination);

    return {
      backend: 'wasm',
      sampleRate: context.sampleRate,
      // Afinador, prática e gravação só existem no app.
      tools: null,
      ...sessionCommands((edit) => {
        if (!stopped) processor.port.postMessage(edit);
      }, (query) => new Promise((resolve, reject) => {
        if (stopped) return reject(new Error('Sessão parada.'));
        const requestId = ++nextId;
        pending.set(requestId, { resolve, reject });
        processor.port.postMessage({ ...query, requestId });
      })),
      requestStats: (receive: (stats: DspStats) => void) => {
        if (stopped || pendingStats) return;
        pendingStats = receive;
        processor.port.postMessage({ type: 'stats' });
      },
      readLevels() {
        if (!stopped && !reading) {
          reading = true;
          processor.port.postMessage({ type: 'meters' });
        }
        return levels;
      },
      readSpectrum() {
        if (stopped) return Promise.resolve(null);
        return new Promise<number[] | null>((resolve, reject) => {
          const requestId = ++nextId;
          pending.set(requestId, { resolve: resolve as (value: unknown) => void, reject });
          processor.port.postMessage({ type: 'spectrum', requestId });
        });
      },
      resetLoudness() {
        if (!stopped) processor.port.postMessage({ type: 'resetLoudness' });
      },
      stop,
    };
  } catch (error) {
    await stop();
    throw error;
  }
}

export class WebAssemblyAudioEngine implements AudioEngine {
  // A identidade esperada do motor (manifest.ts). Nulo não confere.
  private readonly build: BuildInfo | null;
  constructor(build: BuildInfo | null) { this.build = build; }
  start(options: SessionOptions) { return createAudioSession(options, this.build); }
}
