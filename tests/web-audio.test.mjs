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
    return { getTracks: () => [track], getAudioTracks: () => [track] };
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
  assert.deepEqual(processors[0].options.processorOptions.controls, defaultControls);
  assert.equal(processors[0].messages.length, 0);
  session.setBypassPolicy(1, 8);
  assert.deepEqual(processors[0].messages.at(-1), { type: 'bypassPolicy', mode: 1, seconds: 8 });
  session.setControl('gain', -8);
  assert.deepEqual(processors[0].messages.at(-1), { type: 'control', id: 'gain', value: -8 });
  session.setParameter('pedal-a', '0:gain', 0.75);
  assert.deepEqual(processors[0].messages.at(-1), { type: 'parameter', instanceId: 'pedal-a', key: '0:gain', value: 0.75 });
  session.setBypassed('pedal-a', true);
  assert.deepEqual(processors[0].messages.at(-1), { type: 'bypass', instanceId: 'pedal-a', bypassed: true });
  assert.deepEqual(session.readLevels(), { input: 0, output: 0 });
  session.readLevels();
  assert.equal(processors[0].messages.filter(({ type }) => type === 'meters').length, 1);
  processors[0].port.onmessage({ data: { type: 'meters', input: 25, output: 50 } });
  assert.deepEqual(session.readLevels(), { input: 25, output: 50 });
  session.readLevels();
  const loudness = { momentary: -14, shortTerm: -15, integrated: -16, truePeak: -1.2 };
  processors[0].port.onmessage({ data: { type: 'meters', input: 25, output: 50, loudness } });
  assert.deepEqual(session.readLevels(), { input: 25, output: 50, loudness });
  session.resetLoudness();
  assert.deepEqual(processors[0].messages.at(-1), { type: 'resetLoudness' });
  await session.stop();
  await session.stop();
  assert.equal(track.stopped, true);
  assert.equal(contexts[0].closeCount, 1);
  assert.equal(processors[0].disconnected, true);
  const count = processors[0].messages.length;
  session.setControl('gain', 0);
  assert.equal(processors[0].messages.length, count);
});

test('diagnóstico distingue estimativas, dados ausentes e respostas após a parada', async () => {
  const session = await createAudioSession(options());
  let stats;
  const request = () => session.requestStats((data) => { stats = data; });
  request();
  request();
  assert.equal(processors[0].messages.filter((item) => item.type === 'stats').length, 1);
  const respond = (frames) => processors[0].port.onmessage({
    data: { type: 'stats', frames, blocks: 12, failedBlocks: 1, latencySamples: 31 },
  });
  respond(0);
  assert.equal(stats.inputMs, null);
  assert.equal(stats.outputMs, null);
  assert.equal(stats.budgetMs, null);
  contexts[0].baseLatency = 0;
  contexts[0].outputLatency = 0.012;
  track.getSettings = () => ({ latency: 0.003 });
  request();
  respond(128);
  assert.deepEqual(stats, { frames: 128, blocks: 12, failedBlocks: 1, budgetMs: 128000 / 44100,
    latencySamples: 31, inputMs: 3, baseMs: 0, outputMs: 12 });
  request();
  await session.stop();
  respond(512);
  assert.equal(stats.frames, 128);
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

  urls.length = 0;
  const other = await createAudioSession({ ...options(),
    items: ['brit-4x12-closed', 'v30-4x12', 'studio-2x12', 'open-1x12-american', 'chime-2x12', 'tweed-4x10']
      .map((name) => rigItem(`cab.factory.${name}`)) });
  assert.deepEqual(urls, ['brit-closed', 'v30', 'studio', 'open-american', 'chime', 'tweed'].map((name) => `./audio/${name}-cabinet.wav`));
  await other.stop();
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

test('loop de efeitos vai ao worklet sem arquivos e conta no limite da cadeia', async () => {
  const amp = (loop) => ({ ...rigItem('amp.brit-800', 'amp'), loop });
  const pedals = (count) => Array.from({ length: count }, (_, i) => rigItem('stomp.clean-boost', `p${i}`));
  await assert.rejects(createAudioSession({ ...options(), items: [amp(pedals(16))] }), /no máximo 16/);
  await assert.rejects(createAudioSession({ ...options(), items: [amp([rigItem('stomp.clean-boost', 'amp')])] }), /repetida/);
  await assert.rejects(createAudioSession({ ...options(), items: [amp({})] }), /Loop de efeitos inválido/);
  await assert.rejects(createAudioSession({ ...options(),
    items: [amp([{ ...rigItem('visual.v30-4x12', 'cab'), file: new File(['x'], 'x.wav') }])] }), /não permitido no loop/);
  await assert.rejects(createAudioSession({ ...options(),
    items: [amp([{ ...rigItem('stomp.clean-boost', 'b'), loop: [rigItem('stomp.gate', 'g')] }])] }), /não permitido no loop/);
  assert.equal(contexts.length, 0);
  const session = await createAudioSession({ ...options(), items: [amp(pedals(15))] });
  const [sent] = processors[0].options.processorOptions.items;
  assert.equal(sent.loop.length, 15);
  assert.ok(sent.loop.every((entry) => !('file' in entry)));
  await session.stop();
});

test('saída e cenas do preset chegam ao worklet; o nome pedido do arquivo não', async () => {
  const scene = { index: 1, name: 'Solo', color: 1, transitionMs: 20, midiProgram: -1, outputDb: 0,
    slots: [{ type: 'CleanBoost', bypassed: false, parameters: { gain: 0.5 } }] };
  const session = await createAudioSession({ ...options(), outputDb: -4, scenes: [scene],
    items: [{ ...rigItem('stomp.clean-boost', 'b'), fileName: 'resto.wav' }] });
  const sent = processors[0].options.processorOptions;
  assert.equal(sent.outputDb, -4);
  assert.deepEqual(sent.scenes, [scene]);
  assert.ok(!('fileName' in sent.items[0]));
  await session.stop();
  await assert.rejects(createAudioSession({ ...options(), outputDb: 20 }), /Saída do preset inválida/);
});
