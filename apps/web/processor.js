import createIbifxModule from './ibifx-core.mjs';

const MAX_FRAMES = 2048;

class IbifxProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super(options);
    this.module = null;
    this.engine = 0;
    this.samples = null;
    this.cabinetBytes = options.processorOptions?.cabinetBytes;
    this.modelBytes = options.processorOptions?.modelBytes;
    this.controls = { gain: -12, drive: 4, lowCut: 100, output: -6 };
    this.active = true;

    this.port.onmessage = ({ data }) => {
      if (data?.type === 'control' && Object.hasOwn(this.controls, data.id)) {
        this.controls[data.id] = data.value;
        if (this.engine) this.applyControl(data.id, data.value);
      } else if (data?.type === 'dispose') {
        this.active = false;
        if (this.engine) this.module._ibifx_destroy(this.engine);
        this.engine = 0;
      }
    };

    createIbifxModule().then((module) => {
      if (!this.active) return;
      if (!this.cabinetBytes) throw new Error('Nenhuma IR de gabinete foi fornecida');
      module.FS.writeFile('/cabinet.wav', new Uint8Array(this.cabinetBytes));
      if (this.modelBytes) module.FS.writeFile('/model.nam', new Uint8Array(this.modelBytes));
      const engine = module._ibifx_create(sampleRate, MAX_FRAMES, this.modelBytes ? 1 : 0);
      if (!engine) {
        const detail = module.UTF8ToString(module._ibifx_last_error());
        throw new Error(detail || 'Não foi possível preparar o motor');
      }
      const pointer = module._ibifx_buffer(engine);
      if (!pointer) throw new Error('O motor WASM não forneceu um buffer');
      this.module = module;
      this.engine = engine;
      this.samples = new Float32Array(module.HEAPF32.buffer, pointer, MAX_FRAMES);
      for (const [id, value] of Object.entries(this.controls)) this.applyControl(id, value);
      this.port.postMessage({ type: 'ready' });
    }).catch((error) => {
      this.port.postMessage({ type: 'error', message: String(error?.message ?? error) });
    });
  }

  applyControl(id, value) {
    if (id === 'gain') this.module._ibifx_set_gain_db(this.engine, value);
    else if (id === 'drive') this.module._ibifx_set_drive(this.engine, value);
    else if (id === 'lowCut') this.module._ibifx_set_low_cut_hz(this.engine, value);
    else if (id === 'output') this.module._ibifx_set_output_db(this.engine, value);
  }

  process(inputs, outputs) {
    if (!this.active) return false;
    const channels = outputs[0];
    if (!channels || !channels.length) return true;
    const frames = channels[0].length;
    if (!this.engine || frames > MAX_FRAMES) {
      for (let channel = 0; channel < channels.length; channel++) channels[channel].fill(0);
      return true;
    }

    const source = inputs[0]?.[0];
    for (let i = 0; i < frames; i++) this.samples[i] = source ? source[i] : 0;
    let processed = false;
    try {
      processed = !!this.module._ibifx_process(this.engine, frames);
    } catch (error) {
      this.port.postMessage({ type: 'error', message: String(error?.message ?? error) });
      this.active = false;
      return false;
    }
    if (!processed) {
      for (let channel = 0; channel < channels.length; channel++) channels[channel].fill(0);
      return true;
    }
    for (let channel = 0; channel < channels.length; channel++) {
      for (let i = 0; i < frames; i++) channels[channel][i] = this.samples[i];
    }
    return true;
  }
}

registerProcessor('ibifx-core', IbifxProcessor);
