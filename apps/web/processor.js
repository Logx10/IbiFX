import createIbifxModule from './ibifx-core.mjs';

const MAX_FRAMES = 2048;

class IbifxProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super(options);
    this.module = null;
    this.engine = 0;
    this.samples = null;
    this.bindings = new Map();
    this.controls = { gain: -12, lowCut: 100, output: -6 };
    this.active = true;

    this.port.onmessage = ({ data }) => {
      if (!this.active) return;
      if (data?.type === 'control' && Object.hasOwn(this.controls, data.id) && Number.isFinite(data.value)) {
        this.controls[data.id] = data.value;
        if (this.engine) this.applyControl(data.id, data.value);
      } else if (data?.type === 'parameter' || data?.type === 'bypass') {
        const binding = this.bindings.get(data.instanceId);
        if (!this.engine || !binding) return;
        if (data.type === 'parameter' && Number.isFinite(data.value)) {
          const index = binding.controls.get(data.key);
          if (index !== undefined) this.module._ibifx_set_parameter(this.engine, binding.index, index, data.value);
        } else if (data.type === 'bypass') {
          this.module._ibifx_set_bypassed(this.engine, binding.index, data.bypassed ? 1 : 0);
        }
      } else if (data?.type === 'dispose') {
        this.active = false;
        if (this.engine) this.module._ibifx_destroy(this.engine);
        this.engine = 0;
      }
    };

    createIbifxModule().then((module) => {
      if (!this.active) return;
      for (const [path, bytes] of Object.entries(options.processorOptions?.files ?? {})) {
        module.FS.writeFile(path, new Uint8Array(bytes));
      }
      module.FS.writeFile('/rig.json', JSON.stringify({ items: options.processorOptions?.items ?? [] }));
      const engine = module._ibifx_create(sampleRate, MAX_FRAMES);
      if (!engine) {
        const detail = module.UTF8ToString(module._ibifx_last_error());
        throw new Error(detail || 'Não foi possível preparar o motor');
      }
      const pointer = module._ibifx_buffer(engine);
      if (!pointer) throw new Error('O motor WASM não forneceu um buffer');
      this.module = module;
      this.engine = engine;
      this.samples = new Float32Array(module.HEAPF32.buffer, pointer, MAX_FRAMES);
      const snapshot = JSON.parse(module.UTF8ToString(module._ibifx_snapshot_json(engine)));
      snapshot.forEach((item, index) => this.bindings.set(item.instanceId, {
        index, controls: new Map(item.controls.map((control, at) => [control.key, at])),
      }));
      for (const [id, value] of Object.entries(this.controls)) this.applyControl(id, value);
      this.port.postMessage({ type: 'ready' });
    }).catch((error) => {
      this.port.postMessage({ type: 'error', message: String(error?.message ?? error) });
    });
  }

  applyControl(id, value) {
    if (id === 'gain') this.module._ibifx_set_gain_db(this.engine, value);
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
