import createIbifxModule from './ibifx-core.mjs';

const MAX_FRAMES = 2048;

class IbifxProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super(options);
    this.module = null;
    this.engine = 0;
    this.samples = null;
    this.right = null;
    this.bindings = new Map();
    this.controls = { gain: -12, lowCut: 100, output: -6, ...options.processorOptions?.controls };
    this.blocks = 0;
    this.frames = 0;
    this.failedBlocks = 0;
    this.active = true;

    this.port.onmessage = ({ data }) => {
      if (!this.active) return;
      if (data?.type === 'control' || data?.type === 'parameter' || data?.type === 'bypass' || data?.type === 'solo' || data?.type === 'bypassPolicy') {
        if (!this.edit(data)) this.port.postMessage({ type: 'error', message: 'Comando inválido ou fila cheia.' });
      } else if (this.engine && (data?.type === 'state' || data?.type === 'scenes' || data?.type === 'saveScene' || data?.type === 'setScene')) {
        const valid = Number.isInteger(data.index) && data.index >= 0 && data.index < 4;
        let result = false;
        if (data.type === 'state') result = this.readState();
        else if (data.type === 'scenes') {
          const pointer = this.module._ibifx_scenes_json(this.engine);
          result = pointer ? JSON.parse(this.module.UTF8ToString(pointer)) : [];
        }
        else if (valid && data.type === 'setScene') result = !!this.module._ibifx_set_scene(this.engine, data.index);
        else if (valid && Number.isInteger(data.transitionMs) && data.transitionMs >= 0 && data.transitionMs <= 2000)
          result = !!this.module._ibifx_save_scene(this.engine, data.index, data.transitionMs);
        this.port.postMessage({ type: 'result', requestId: data.requestId, result });
      } else if (data?.type === 'meters' && this.engine) {
        const loud = (which) => this.module._ibifx_loudness(this.engine, which);
        this.port.postMessage({ type: 'meters', input: this.module._ibifx_take_peak(this.engine, 0),
          output: this.module._ibifx_take_peak(this.engine, 1),
          loudness: { momentary: loud(0), shortTerm: loud(1), integrated: loud(2), truePeak: loud(3) },
          reduction: this.readReduction() });
      } else if (data?.type === 'spectrum' && this.engine) {
        // A FFT roda aqui, entre dois blocos de áudio, só quando a tela pede.
        const pointer = this.module._ibifx_spectrum(this.engine);
        const bands = pointer ? Array.from(new Float32Array(this.module.HEAPF32.buffer, pointer,
          this.module._ibifx_spectrum_bands())) : null;
        this.port.postMessage({ type: 'result', requestId: data.requestId, result: bands });
      } else if (data?.type === 'resetLoudness' && this.engine) {
        this.module._ibifx_reset_loudness(this.engine);
      } else if (data?.type === 'stats' && this.engine) {
        // Resposta sob demanda. Nenhuma mensagem periódica em process().
        this.port.postMessage({
          type: 'stats', blocks: this.blocks, frames: this.frames, failedBlocks: this.failedBlocks,
          latencySamples: this.module._ibifx_latency_samples(this.engine),
        });
      } else if (data?.type === 'dispose') {
        this.active = false;
        if (this.engine) this.module._ibifx_destroy(this.engine);
        this.engine = 0;
      }
    };

    createIbifxModule().then((module) => {
      if (!this.active) return;
      // Antes de montar: um WASM de outro build pode nem reconhecer o rig.
      const expected = options.processorOptions?.build;
      const build = module._ibifx_build_info ? JSON.parse(module.UTF8ToString(module._ibifx_build_info())) : null;
      if (expected && (build?.engine !== expected.engine || build?.presetFormat !== expected.presetFormat
        || build?.catalogHash !== expected.catalogHash)) {
        this.port.postMessage({ type: 'build', build });
        return;
      }
      for (const [path, bytes] of Object.entries(options.processorOptions?.files ?? {})) {
        module.FS.writeFile(path, new Uint8Array(bytes));
      }
      module.FS.writeFile('/rig.json', JSON.stringify({ items: options.processorOptions?.items ?? [], controls: this.controls,
        outputDb: options.processorOptions?.outputDb ?? 0, scenes: options.processorOptions?.scenes ?? [] }));
      const engine = module._ibifx_create(sampleRate, MAX_FRAMES);
      if (!engine) {
        const detail = module.UTF8ToString(module._ibifx_last_error());
        throw new Error(detail || 'Não foi possível preparar o motor');
      }
      const pointer = module._ibifx_buffer(engine);
      const rightPointer = module._ibifx_right_buffer(engine);
      if (!pointer || !rightPointer) throw new Error('O motor WASM não forneceu um buffer');
      this.module = module;
      this.engine = engine;
      this.samples = new Float32Array(module.HEAPF32.buffer, pointer, MAX_FRAMES);
      this.right = new Float32Array(module.HEAPF32.buffer, rightPointer, MAX_FRAMES);
      const snapshot = JSON.parse(module.UTF8ToString(module._ibifx_snapshot_json(engine)));
      snapshot.forEach((item, index) => this.bindings.set(item.instanceId, {
        index, gearId: item.gearId, controls: new Map(item.controls.map((control, at) => [control.key, at])),
      }));
      this.port.postMessage({ type: 'ready' });
    }).catch((error) => {
      this.port.postMessage({ type: 'error', message: String(error?.message ?? error) });
    });
  }

  edit(data) {
    const { module, engine } = this;
    if (!engine) return false;
    if (data.type === 'control' && Number.isFinite(data.value)) {
      if (data.id === 'gain') return module._ibifx_set_gain_db(engine, data.value);
      if (data.id === 'lowCut') return module._ibifx_set_low_cut_hz(engine, data.value);
      if (data.id === 'output') return module._ibifx_set_output_db(engine, data.value);
    }
    if (data.type === 'bypassPolicy')
      return Number.isInteger(data.mode) && data.mode >= 0 && data.mode <= 2 &&
        Number.isInteger(data.seconds) && data.seconds >= 1 && data.seconds <= 30 &&
        module._ibifx_set_bypass_policy(engine, data.mode, data.seconds);
    const binding = this.bindings.get(data.instanceId);
    if (!binding) return false;
    if (data.type === 'bypass' && typeof data.bypassed === 'boolean')
      return module._ibifx_set_bypassed(engine, binding.index, data.bypassed ? 1 : 0);
    if (data.type === 'solo' && typeof data.solo === 'boolean')
      return module._ibifx_set_solo(engine, binding.index, data.solo ? 1 : 0);
    if (data.type === 'parameter' && Number.isFinite(data.value)) {
      const index = binding.controls.get(data.key);
      return index !== undefined && module._ibifx_set_parameter(engine, binding.index, index, data.value);
    }
    return false;
  }

  // Redução de ganho dos compressores e limitadores de estúdio, por item.
  readReduction() {
    const reduction = {};
    for (const [instanceId, binding] of this.bindings) {
      const value = this.module._ibifx_take_reduction(this.engine, binding.index);
      if (value >= 0) reduction[instanceId] = value;
    }
    return reduction;
  }

  // Consulta explícita. O layout inicial identifica os controles e o motor
  // fornece os valores efetivos depois de consumir a fila.
  readState() {
    const { module, engine } = this;
    const items = [];
    for (const [instanceId, binding] of this.bindings) {
      const values = {};
      for (const [key, index] of binding.controls)
        values[key] = module._ibifx_parameter_value(engine, binding.index, index);
      items.push({ instanceId, gearId: binding.gearId, values,
        bypassed: !!module._ibifx_is_bypassed(engine, binding.index), solo: !!module._ibifx_is_solo(engine, binding.index) });
    }
    return { items, pending: module._ibifx_pending(engine), sceneMask: module._ibifx_scene_mask(engine),
      controls: { gain: module._ibifx_master_value(engine, 0), lowCut: module._ibifx_master_value(engine, 1),
        output: module._ibifx_master_value(engine, 2) } };
  }

  process(inputs, outputs) {
    if (!this.active) return false;
    const channels = outputs[0];
    if (!channels || !channels.length) return true;
    const frames = channels[0].length;
    if (this.engine) {
      this.blocks++;
      this.frames = frames;
      if (frames > MAX_FRAMES) this.failedBlocks++;
    }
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
      this.failedBlocks++;
      for (let channel = 0; channel < channels.length; channel++) channels[channel].fill(0);
      return true;
    }
    // L e R saem separados. Um destino mono recebe a soma (L + R) / 2;
    // canais além do segundo ficam em silêncio.
    const [left, right] = [this.samples, this.right];
    if (channels.length === 1) {
      for (let i = 0; i < frames; i++) channels[0][i] = 0.5 * (left[i] + right[i]);
      return true;
    }
    channels[0].set(left.subarray(0, frames));
    channels[1].set(right.subarray(0, frames));
    for (let channel = 2; channel < channels.length; channel++) channels[channel].fill(0);
    return true;
  }
}

registerProcessor('ibifx-core', IbifxProcessor);
