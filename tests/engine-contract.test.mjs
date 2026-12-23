import assert from 'node:assert/strict';
import { test } from 'node:test';
import { setTimeout as delay } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';

import { defaultControls } from '../apps/web/src/audio/contract.ts';
import { WebAssemblyAudioEngine } from '../apps/web/src/audio/engine.ts';
import { NativeAudioEngine } from '../apps/web/src/audio/native.ts';
import { openNativeBridge } from '../apps/engine/stdio.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
// A identidade empacotada só existe depois de prepare:audio. No CTest
// nativo, sem WASM, os motores não conferem o build.
const packaged = await import('../apps/web/public/audio/build-manifest.json', { with: { type: 'json' } })
  .then((module) => module.default, () => null);
const build = packaged && { engine: packaged.engine, presetFormat: packaged.presetFormat, catalogHash: packaged.catalogHash };
const otherBuild = { engine: '0.0.0', presetFormat: 1, catalogHash: '0000000000000000' };
const native = process.env.IBIFX_NATIVE_ENGINE;
const connect = () => openNativeBridge(native, '--null', root);
const pedal = (instanceId) => ({ gearId: 'stomp.clean-boost', instanceId, values: { '0:gain': 0.5 }, bypassed: false });
const options = () => ({ controls: { ...defaultControls, gain: -9 }, items: [pedal('a'), pedal('b')], onError: assert.fail });

// Só as bordas de dispositivo e agendamento são simuladas. O adaptador,
// o AudioWorklet e o binário que o Vite entrega são os de produção.
async function webDevice(t) {
  const globals = Object.getOwnPropertyDescriptors(globalThis);
  const names = ['navigator', 'window', 'AudioWorkletProcessor', 'AudioWorkletNode',
    'AudioContext', 'sampleRate', 'registerProcessor'];
  t.after(() => {
    for (const key of names) {
      if (globals[key]) Object.defineProperty(globalThis, key, globals[key]);
      else delete globalThis[key];
    }
  });
  let processor, Processor;
  const input = new Float32Array(128);
  const output = [new Float32Array(128), new Float32Array(128)];
  globalThis.sampleRate = 48000;
  globalThis.registerProcessor = (_, implementation) => { Processor = implementation; };
  globalThis.AudioWorkletProcessor = class { port = {}; };
  globalThis.AudioWorkletNode = class {
    constructor(context, name, options) {
      processor = new Processor(options);
      this.port = { postMessage: (data) => processor.port.onmessage({ data }) };
      processor.port.postMessage = (data) => this.port.onmessage({ data });
    }
    connect(target) { return target; }
    disconnect() {}
  };
  globalThis.AudioContext = class {
    sampleRate = 48000;
    audioWorklet = { addModule: () => import('../apps/web/public/audio/processor.js') };
    async resume() {}
    async close() {}
    createMediaStreamSource() { return { connect: (target) => target }; }
  };
  globalThis.window = { AudioContext, setTimeout, clearTimeout };
  Object.defineProperty(globalThis, 'navigator', { configurable: true, value: {
    mediaDevices: { getUserMedia: async () => ({ getTracks: () => [] }) },
  } });
  return () => processor.process([[input]], [output]);
}

function drainer(session, tick) {
  return async () => {
    for (let i = 0; i < 100; ++i) {
      await tick();
      const state = await session.getState();
      if (!state.pending) return state;
    }
    assert.fail('O DSP não consumiu o lote.');
  };
}

const route = (gearId, instanceId, values = {}) => ({ gearId, instanceId, values, bypassed: false });
const routed = () => ({ ...options(), items: [route('route.split', 's', { '0:pan': -1 }), pedal('a'),
  route('route.branch', 'b', { '0:pan': 1 }), pedal('c'), route('route.merge', 'm')] });

// Os marcadores usam os mesmos bindings dos demais equipamentos.
async function routes(engine, tick) {
  const session = await engine.start(routed());
  const drain = drainer(session, tick);
  try {
    const initial = await drain();
    assert.deepEqual(initial.items.map((item) => item.gearId),
      ['route.split', 'stomp.clean-boost', 'route.branch', 'stomp.clean-boost', 'route.merge']);
    assert.deepEqual(initial.items[2].values, { '0:level': 1, '0:invert': 0, '0:pan': 1 });
    assert.deepEqual(initial.items[4].values, {});
    session.setParameter('b', '0:pan', 0.25);
    session.setParameter('s', '0:level', 3);
    session.setBypassed('s', true);
    // Solo só existe no Split e no Branch; num pedal o motor recusa.
    session.setSolo('b', true);
    const changed = await drain();
    assert.equal(changed.items[0].bypassed, true);
    assert.deepEqual(changed.items.map((item) => item.solo), [false, false, true, false, false]);
    assert.equal(changed.items[0].values['0:level'], 2);
    assert.equal(changed.items[2].values['0:pan'], 0.25);
    return [initial, changed];
  } finally { await session.stop(); }
}

// Loop de efeitos: o estado lista o amp e depois os efeitos do seu loop.
// O bypass do amp desliga pré e potência; o efeito do loop segue ligado.
const withLoop = () => ({ ...options(), items: [pedal('a'),
  { ...route('amp.brit-800', 'amp'), loop: [pedal('l1'), route('rack.digital-delay', 'l2')] }] });
async function loops(engine, tick) {
  const session = await engine.start(withLoop());
  const drain = drainer(session, tick);
  try {
    const initial = await drain();
    assert.deepEqual(initial.items.map((item) => item.instanceId), ['a', 'amp', 'l1', 'l2']);
    session.setParameter('l1', '0:gain', 0.25);
    session.setBypassed('amp', true);
    session.setBypassed('l2', true);
    const changed = await drain();
    assert.deepEqual(changed.items.map((item) => item.bypassed), [false, true, false, true]);
    assert.equal(changed.items[2].values['0:gain'], 0.25);
    session.setBypassed('amp', false);
    const back = await drain();
    assert.deepEqual(back.items.map((item) => item.bypassed), [false, false, false, true]);
    return [initial, changed, back];
  } finally { await session.stop(); }
}

async function exercise(engine, tick) {
  const session = await engine.start(options());
  const drain = drainer(session, tick);
  try {
    const initial = await drain();
    assert.equal(session.sampleRate, 48000);
    assert.equal(initial.items.length, 2);
    assert.equal(initial.sceneMask, 0);
    assert.ok(Math.abs(initial.controls.gain + 9) < 0.0001);
    assert.equal(await session.setScene(1), false);
    assert.equal(await session.saveScene(0, 10), true);
    session.setControl('gain', -6);
    session.setControl('lowCut', 130);
    session.setControl('output', -4);
    session.setParameter('b', '0:gain', 0.75);
    session.setBypassed('a', true);
    session.setBypassPolicy(2, 5);
    const changed = await drain();
    assert.equal(changed.sceneMask, 1);
    assert.equal(changed.items[0].bypassed, true);
    assert.equal(changed.items[1].bypassed, false);
    assert.equal(changed.items[0].values['0:gain'], 0.5);
    assert.equal(changed.items[1].values['0:gain'], 0.75);
    assert.equal(changed.controls.lowCut, 130);
    assert.ok(Math.abs(changed.controls.gain + 6) < 0.0001);
    assert.ok(Math.abs(changed.controls.output + 4) < 0.0001);
    const stats = await new Promise((resolve) => session.requestStats(resolve));
    // Dois Clean Boost de 31 amostras. O bypass mantém o atraso do pedal.
    assert.equal(stats.latencySamples, 62);
    assert.ok(stats.blocks > 0 && stats.frames > 0);
    assert.ok(Math.abs(stats.budgetMs - stats.frames / 48) < 0.001);
    if (session.backend === 'native') {
      assert.ok(stats.overBudget >= 0 && stats.p95Ms >= 0);
      assert.equal(stats.failedBlocks, null);
    } else assert.equal(stats.failedBlocks, 0);
    const levels = session.readLevels();
    assert.deepEqual([levels.input, levels.output], [0, 0]);
    // Loudness da saída: em silêncio, tudo no piso (abaixo de -70 LUFS).
    if (levels.loudness) assert.ok(Object.values(levels.loudness).every((value) => Number.isFinite(value) && value < -70));
    const bands = await session.readSpectrum();
    assert.ok(Array.isArray(bands) && bands.length === 60 && bands.every(Number.isFinite));
    session.resetLoudness();
    assert.equal(await session.saveScene(3), true);
    const scenes = await session.getScenes();
    assert.deepEqual(scenes.map((scene) => scene.index), [0, 3]);
    assert.deepEqual(scenes[0].slots.map((slot) => slot.type), ['CleanBoost', 'CleanBoost']);
    assert.equal(scenes[1].slots[1].parameters.gain, 0.75);
    assert.equal(await session.setScene(0), true);
    const restored = await drain();
    assert.deepEqual(restored, { ...initial, sceneMask: 9 });
    assert.equal(await session.setScene(3), true);
    assert.deepEqual(await drain(), { ...changed, sceneMask: 9 });
    // As cenas gravadas voltam numa sessão nova, como num preset aberto.
    await session.stop();
    const reopened = await engine.start({ ...options(), scenes, outputDb: -2 });
    try {
      const drainAgain = drainer(reopened, tick);
      assert.equal((await drainAgain()).sceneMask, 9);
      assert.deepEqual(await reopened.getScenes(), scenes);
      assert.equal(await reopened.setScene(3), true);
      assert.equal((await drainAgain()).items[1].values['0:gain'], 0.75);
    } finally { await reopened.stop(); }
    return [initial, changed, restored, scenes];
  } finally {
    await session.stop();
    await session.stop();
    await assert.rejects(session.getState(), /parada/);
  }
}

let webState, webRoutes, webLoops;
if (!process.env.IBIFX_NATIVE_ONLY) {
  test('contrato React com o AudioWorklet e WASM real', { timeout: 10000 }, async (t) => {
    const tick = await webDevice(t);
    webState = await exercise(new WebAssemblyAudioEngine(build), tick);
    webRoutes = await routes(new WebAssemblyAudioEngine(build), tick);
    webLoops = await loops(new WebAssemblyAudioEngine(build), tick);
    // Um WASM de outro build é recusado antes de montar o rig.
    await assert.rejects(new WebAssemblyAudioEngine(otherBuild).start(options()), /builds diferentes/);
  });
}

if (native) {
  test('mesmos comandos e estados com o LiveEngine em dispositivo nulo', { timeout: 10000 }, async () => {
    await assert.rejects(new NativeAudioEngine(connect, undefined, otherBuild).start(options()), /builds diferentes/);
    const states = await exercise(new NativeAudioEngine(connect, undefined, build), () => delay(10));
    if (webState) assert.deepEqual(states, webState);
    const routeStates = await routes(new NativeAudioEngine(connect, undefined, build), () => delay(10));
    if (webRoutes) assert.deepEqual(routeStates, webRoutes);
    const loopStates = await loops(new NativeAudioEngine(connect, undefined, build), () => delay(10));
    if (webLoops) assert.deepEqual(loopStates, webLoops);
  });

  test('ponte nativa rejeita comandos inválidos e reabre depois de erro', async () => {
    const bridge = await connect();
    try {
      await assert.rejects(bridge.request({ type: 'state' }), /parada/);
      await assert.rejects(bridge.request({ type: 'start', items: [pedal('x'), pedal('x')] }), /repetida/);
      await assert.rejects(bridge.request({ type: 'start', items: [route('route.split', 'x')] }), /sem Merge/);
      await assert.rejects(bridge.request({ type: 'start', items: [{ ...pedal('x'), loop: [] }] }), /não tem loop/);
      await bridge.request({ type: 'start', items: [pedal('x')] });
      await assert.rejects(bridge.request({ type: 'parameter', instanceId: 'x', key: '0:erro', value: 0 }), /inexistente/);
      await assert.rejects(bridge.request({ type: 'start', items: [] }), /iniciada/);
      assert.equal((await bridge.request({ type: 'state' })).items.length, 1);
      await bridge.request({ type: 'stop' });
      await bridge.request({ type: 'start', items: [] });
    } finally { await bridge.close(); }
  });

  test('IR local do host nativo fica fora das mensagens de estado', async () => {
    const engine = new NativeAudioEngine(connect, async () => 'irs/Factory/Brit 4x12.wav', build);
    const session = await engine.start({ ...options(), items: [
      { instanceId: 'cab', gearId: 'visual.v30-4x12', values: {}, bypassed: false, file: new File([], 'local.wav') },
    ] });
    try {
      const { items } = await session.getState();
      assert.equal(items[0].values['0:mix'], 1);
      assert.ok(!('file' in items[0]) && !('filePath' in items[0]));
    } finally { await session.stop(); }
  });
}
