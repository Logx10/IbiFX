import type { RigItem } from './rig';

export const defaultControls = { gain: -12, lowCut: 100, output: -6 };
export type ControlId = keyof typeof defaultControls;
export type Controls = typeof defaultControls;
export type Levels = { input: number; output: number };

type SessionOptions = {
  controls: Controls;
  items: RigItem[];
  onError: (message: string) => void;
};

const audioUrl = (name: string) => `${import.meta.env?.BASE_URL ?? './'}audio/${name}`;

function peak(analyser: AnalyserNode, samples: Float32Array<ArrayBuffer>) {
  analyser.getFloatTimeDomainData(samples);
  let value = 0;
  for (const sample of samples) value = Math.max(value, Math.abs(sample));
  return Math.min(100, value * 100);
}

// A sessão é dona do microfone e do AudioContext. React apenas envia controles
// e consulta os medidores; todo processamento continua dentro do AudioWorklet.
export async function createAudioSession(options: SessionOptions) {
  if (!navigator.mediaDevices?.getUserMedia || !window.AudioContext) {
    throw new Error('Áudio indisponível. Use um navegador compatível em localhost ou HTTPS.');
  }
  const needsNam = options.items.some((item) => item.gearId === 'amp.nam');
  for (const item of options.items) {
    const nam = item.gearId === 'amp.nam';
    if (item.file && item.file.size > (nam ? 32 : 4) * 1024 * 1024) throw new Error(nam ? 'O modelo NAM deve ter até 32 MB.' : 'A IR deve ter até 4 MB.');
    if (nam && !item.file) throw new Error('Escolha um arquivo .nam no NAM Model antes de iniciar.');
    if (item.gearId.startsWith('visual.') && !item.file) throw new Error('Escolha uma IR .wav no gabinete V30 ou Studio antes de iniciar.');
  }

  const context = new AudioContext({ latencyHint: 'interactive', ...(needsNam ? { sampleRate: 48000 } : {}) });
  let stream: MediaStream | null = null;
  let node: AudioWorkletNode | null = null;
  let stopped = false;
  const stop = async () => {
    if (stopped) return;
    stopped = true;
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
    };
    const items = [];
    for (let index = 0; index < options.items.length; index++) {
      const { file, ...item } = options.items[index];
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
    stream = await navigator.mediaDevices.getUserMedia({
      audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false },
      video: false,
    });
    await context.audioWorklet.addModule(audioUrl('processor.js'));
    node = new AudioWorkletNode(context, 'ibifx-core', {
      numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2],
      processorOptions: { files, items },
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
        } else if (data?.type === 'error') fail(data.message);
      };
      processor.onprocessorerror = () => fail('O motor de áudio parou de processar.');
    });

    const source = context.createMediaStreamSource(stream);
    const inputAnalyser = context.createAnalyser();
    const outputAnalyser = context.createAnalyser();
    inputAnalyser.fftSize = outputAnalyser.fftSize = 256;
    const inputSamples = new Float32Array(256);
    const outputSamples = new Float32Array(256);
    const setControl = (id: ControlId, value: number) => {
      if (!stopped) processor.port.postMessage({ type: 'control', id, value });
    };
    for (const id of Object.keys(options.controls) as ControlId[]) setControl(id, options.controls[id]);
    source.connect(inputAnalyser).connect(processor).connect(outputAnalyser).connect(context.destination);

    return {
      sampleRate: context.sampleRate,
      setControl,
      setParameter: (instanceId: string, key: string, value: number) => {
        if (!stopped) processor.port.postMessage({ type: 'parameter', instanceId, key, value });
      },
      setBypassed: (instanceId: string, bypassed: boolean) => {
        if (!stopped) processor.port.postMessage({ type: 'bypass', instanceId, bypassed });
      },
      readLevels: (): Levels => ({ input: peak(inputAnalyser, inputSamples), output: peak(outputAnalyser, outputSamples) }),
      stop,
    };
  } catch (error) {
    await stop();
    throw error;
  }
}

export type AudioSession = Awaited<ReturnType<typeof createAudioSession>>;
