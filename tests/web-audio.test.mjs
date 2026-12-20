import assert from 'node:assert/strict';
import { afterEach, beforeEach, test } from 'node:test';
import { createAudioSession, defaultControls } from '../apps/web/src/audio/engine.ts';

// Testa o ciclo de vida da integração sem abrir o microfone de verdade.
const originals = Object.getOwnPropertyDescriptors(globalThis);
let contexts, processors, track, mode;
class MockContext {
  constructor(options) {
    this.sampleRate = options.sampleRate ?? 44100;
    this.state = 'suspended';
    this.audioWorklet = { addModule: async () => {
      if (mode === 'module-error') throw new Error('Worklet indisponível');
    } };
    contexts.push(this);
  }
  async resume() { this.state = 'running'; }
  async close() { this.state = 'closed'; this.closeCount = (this.closeCount ?? 0) + 1; }
  createMediaStreamSource() { return { connect: (target) => target }; }
  createAnalyser() { return { connect: (target) => target, getFloatTimeDomainData: (samples) => samples.fill(0.25) }; }
}
class MockProcessor {
  constructor(context, name, options) {
    this.options = options;
    this.messages = [];
    this.port = { postMessage: (message) => this.messages.push(message) };
    processors.push(this);
    queueMicrotask(() => this.port.onmessage({ data: mode === 'invalid-model'
      ? { type: 'error', message: 'NAM inválido' } : { type: 'ready' } }));
  }
  connect(target) { return target; }
  disconnect() { this.disconnected = true; }
}
beforeEach(() => {
  contexts = []; processors = []; mode = 'ready';
  track = { stopped: false, stop() { this.stopped = true; } };
  Object.defineProperty(globalThis, 'window', { configurable: true, value: { AudioContext: MockContext, setTimeout, clearTimeout } });
  Object.defineProperty(globalThis, 'navigator', { configurable: true, value: { mediaDevices: { getUserMedia: async () => {
    if (mode === 'denied') throw new Error('Permissão negada');
    return { getTracks: () => [track] };
  } } } });
  globalThis.AudioContext = MockContext;
  globalThis.AudioWorkletNode = MockProcessor;
  globalThis.fetch = async () => ({ ok: mode !== 'missing-ir', arrayBuffer: async () => new ArrayBuffer(8) });
});
afterEach(() => {
  for (const key of ['window', 'navigator', 'AudioContext', 'AudioWorkletNode', 'fetch']) {
    if (originals[key]) Object.defineProperty(globalThis, key, originals[key]);
    else delete globalThis[key];
  }
});
const rigItem = (gearId, instanceId = gearId) => ({ gearId, instanceId, values: {}, bypassed: false });
const options = () => ({ controls: { ...defaultControls },
  items: [rigItem('cab.factory.brit-4x12')], onError: () => {} });

test('envia controles, lê níveis e encerra a sessão uma única vez', async () => {
  const session = await createAudioSession(options());
  assert.equal(processors[0].messages.length, 3);
  session.setControl('gain', -8);
  assert.deepEqual(processors[0].messages.at(-1), { type: 'control', id: 'gain', value: -8 });
  session.setParameter('pedal-a', '0:gain', 0.75);
  assert.deepEqual(processors[0].messages.at(-1), { type: 'parameter', instanceId: 'pedal-a', key: '0:gain', value: 0.75 });
  session.setBypassed('pedal-a', true);
  assert.deepEqual(processors[0].messages.at(-1), { type: 'bypass', instanceId: 'pedal-a', bypassed: true });
  assert.deepEqual(session.readLevels(), { input: 25, output: 25 });
  await session.stop();
  await session.stop();
  assert.equal(track.stopped, true);
  assert.equal(contexts[0].closeCount, 1);
  assert.equal(processors[0].disconnected, true);
  const count = processors[0].messages.length;
  session.setControl('gain', 0);
  assert.equal(processors[0].messages.length, count);
});

for (const failure of ['module-error', 'invalid-model', 'denied', 'missing-ir']) {
  test(`libera os recursos após falha: ${failure}`, async () => {
    mode = failure;
    await assert.rejects(createAudioSession(options()));
    assert.equal(contexts[0].state, 'closed');
    if (failure === 'module-error' || failure === 'invalid-model') assert.equal(track.stopped, true);
  });
}

test('recusa arquivos grandes antes de adquirir recursos', async () => {
  for (const [gearId, size] of [['amp.nam', 33 * 1024 * 1024], ['visual.v30-4x12', 5 * 1024 * 1024]]) {
    await assert.rejects(createAudioSession({ ...options(), items: [{ ...rigItem(gearId), file: { size } }] }), /deve ter até/);
  }
  assert.equal(contexts.length, 0);
});

test('usa NAM a 48 kHz e encaminha falhas durante a sessão', async () => {
  let error;
  const session = await createAudioSession({ ...options(),
    items: [{ ...rigItem('amp.nam'), file: new File(['model'], 'test.nam') },
      { ...rigItem('visual.v30-4x12'), file: new File(['cabinet'], 'test.wav') }],
    onError: (message) => { error = message; },
  });
  assert.equal(session.sampleRate, 48000);
  assert.equal(processors[0].options.processorOptions.files['/item-0.nam'].byteLength, 5);
  assert.equal(processors[0].options.processorOptions.files['/item-1.wav'].byteLength, 7);
  assert.equal(processors[0].options.processorOptions.items[0].file, undefined);
  processors[0].port.onmessage({ data: { type: 'error', message: 'Falha no DSP' } });
  assert.equal(error, 'Falha no DSP');
  await session.stop();
});

test('valida arquivos requeridos antes de abrir o dispositivo', async () => {
  await assert.rejects(createAudioSession({ ...options(), items: [rigItem('amp.nam')] }), /Escolha um arquivo .nam/);
  await assert.rejects(createAudioSession({ ...options(), items: [rigItem('visual.studio-2x12')] }), /Escolha uma IR/);
  assert.equal(contexts.length, 0);
});

test('carrega IRs de fábrica distintas', async () => {
  const urls = [];
  globalThis.fetch = async (url) => { urls.push(url); return { ok: true, arrayBuffer: async () => new ArrayBuffer(8) }; };
  const session = await createAudioSession({ ...options(),
    items: [rigItem('cab.factory.brit-4x12'), rigItem('cab.factory.open-1x12')],
  });
  assert.deepEqual(urls, ['./audio/default-cabinet.wav', './audio/open-cabinet.wav']);
  assert.equal(session.sampleRate, 44100);
  assert.deepEqual(Object.keys(processors[0].options.processorOptions.files), ['/brit.wav', '/open.wav']);
  await session.stop();
});

test('arquivos pertencem às instâncias e IR importada substitui a caixa de fábrica', async () => {
  globalThis.fetch = async () => { throw new Error('Não deveria buscar IR de fábrica'); };
  const session = await createAudioSession({ ...options(), items: [
    { ...rigItem('cab.factory.brit-4x12', 'cab-a'), file: new File(['first'], 'first.wav') },
    { ...rigItem('cab.factory.brit-4x12', 'cab-b'), file: new File(['second'], 'second.wav') },
  ] });
  const { files, items } = processors[0].options.processorOptions;
  assert.deepEqual(items.map((entry) => entry.filePath), ['/item-0.wav', '/item-1.wav']);
  assert.equal(new TextDecoder().decode(files['/item-0.wav']), 'first');
  assert.equal(new TextDecoder().decode(files['/item-1.wav']), 'second');
  await session.stop();
});
