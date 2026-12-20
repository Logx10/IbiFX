import assert from 'node:assert/strict';
import { test } from 'node:test';
import { readFile } from 'node:fs/promises';
import createModule from '../apps/web/public/audio/ibifx-core.mjs';

// Usa o binário que vai para o navegador: nenhum DSP é simulado neste arquivo.
const core = await createModule();
const catalog = JSON.parse(core.UTF8ToString(core._ibifx_catalog_json()));
const visuals = (await Promise.all(['01', '02'].map(async (series) =>
  JSON.parse(await readFile(new URL(`../assets/gear/serie-${series}/catalogo.json`, import.meta.url), 'utf8'))))).flat();
const aliases = JSON.parse(await readFile(new URL('../apps/web/src/gear/visual-bindings.json', import.meta.url), 'utf8'));
core.FS.writeFile('/brit.wav', await readFile(new URL('../irs/Factory/Brit 4x12.wav', import.meta.url)));
core.FS.writeFile('/open.wav', await readFile(new URL('../irs/Factory/Open 1x12.wav', import.meta.url)));
core.FS.writeFile('/cabinet.wav', await readFile(new URL('../irs/Factory/Brit 4x12.wav', import.meta.url)));
// Captura linear pequena, criada apenas para o teste; não é modelo comercial.
core.FS.writeFile('/model.nam', JSON.stringify({ version: '0.7.0', architecture: 'Linear',
  config: { receptive_field: 1, bias: false }, weights: [0.5], sample_rate: 48000 }));

const item = (gearId, instanceId = gearId, values = {}) => ({ gearId, instanceId, values, bypassed: false });
function create(items) {
  core.FS.writeFile('/rig.json', JSON.stringify({ items }));
  return core._ibifx_create(48000, 128);
}
function requireEngine(items) {
  const engine = create(items);
  assert.ok(engine, core.UTF8ToString(core._ibifx_last_error()));
  core._ibifx_set_gain_db(engine, 0);
  core._ibifx_set_output_db(engine, 0);
  core._ibifx_set_low_cut_hz(engine, 20);
  return engine;
}
function render(engine, blocks = 40) {
  const pointer = core._ibifx_buffer(engine);
  const samples = new Float32Array(core.HEAPF32.buffer, pointer, 128);
  let energy = 0;
  for (let block = 0; block < blocks; block++) {
    for (let i = 0; i < 128; i++) samples[i] = 0.02 * Math.sin(2 * Math.PI * 1000 * (block * 128 + i) / 48000);
    assert.equal(core._ibifx_process(engine, 128), 1);
    for (const sample of samples) {
      assert.ok(Number.isFinite(sample));
      assert.ok(Math.abs(sample) <= 1.00001);
      if (block >= blocks / 2) energy += sample * sample;
    }
  }
  return energy;
}
const snapshot = (engine) => JSON.parse(core.UTF8ToString(core._ibifx_snapshot_json(engine)));

test('os 36 equipamentos visuais têm receita e processam áudio finito no WASM', () => {
  assert.equal(visuals.length, 36);
  for (const visual of visuals) {
    const model = catalog.find((entry) => entry.id === visual.id);
    assert.ok(model, visual.id);
    // Valores idênticos aos que a UI recebe do catálogo exportado.
    const values = Object.fromEntries(model.controls.map((control) => [control.key, control.value]));
    const engine = requireEngine([item(visual.id, 'test', values)]);
    try { render(engine, 4); } finally { core._ibifx_destroy(engine); }
  }
});

test('vínculos das artes apontam para controles compatíveis com o motor', () => {
  for (const visual of visuals) {
    const model = catalog.find((entry) => entry.id === visual.id);
    for (const control of model.controls) {
      const mapped = aliases[visual.id]?.[control.key] ?? control.key;
      const piece = visual.controls.find((entry) => `${entry.module}:${entry.id}` === mapped);
      if (visual.id === 'stomp.chrome-wah' && control.id === 'resonance') continue;
      assert.ok(piece, `${visual.id}/${control.key} sem peça visual`);
      assert.equal(piece.label.toLowerCase(), control.label.toLowerCase(), `${visual.id}/${control.key} mudou de função`);
      assert.ok(control.value >= control.min && control.value <= control.max);
    }
  }
});

test('parâmetros e bypass afetam áudio real de uma instância sem atingir a outra', () => {
  const first = requireEngine([item('stomp.clean-boost', 'boost-a'), item('stomp.clean-boost', 'boost-b')]);
  const reference = requireEngine([item('stomp.clean-boost', 'boost-a'), item('stomp.clean-boost', 'boost-b')]);
  try {
    assert.equal(core._ibifx_set_parameter(first, 0, 0, 1), 1);
    assert.equal(core._ibifx_set_parameter(reference, 1, 0, 1), 1);
    const a = render(first);
    const b = render(reference);
    // Dois boosts não lineares em ordens diferentes produzem respostas diferentes.
    assert.ok(Math.abs(a - b) > 1e-4);
    assert.equal(core._ibifx_set_bypassed(first, 0, 1), 1);
    assert.ok(Math.abs(render(first) - a) > 1e-3);
    assert.equal(core._ibifx_set_parameter(first, -1, 0, 1), 0);
    assert.equal(core._ibifx_set_parameter(first, 0, 999, 1), 0);
    assert.equal(core._ibifx_set_parameter(first, 0, 0, NaN), 0);
  } finally { core._ibifx_destroy(first); core._ibifx_destroy(reference); }
});

test('ordem, IDs de instância e valores iniciais chegam ao snapshot sem confundir módulos', () => {
  const engine = requireEngine([item('amp.ironheart-120', 'iron'), item('cab.factory.open-1x12', 'cab')]);
  try {
    const state = snapshot(engine);
    assert.deepEqual(state.map((entry) => entry.instanceId), ['iron', 'cab']);
    assert.equal(state[0].controls.length, 28);
    assert.ok(state[0].controls.some((control) => control.module === 0));
    assert.ok(state[0].controls.some((control) => control.module === 1));
    assert.equal(state[1].controls[0].key, '0:mix');
    assert.equal(core._ibifx_process(engine, 129), 0);
  } finally { core._ibifx_destroy(engine); }
});

test('as duas IRs de fábrica produzem respostas distintas', () => {
  const brit = requireEngine([item('cab.factory.brit-4x12')]);
  const open = requireEngine([item('cab.factory.open-1x12')]);
  try { assert.ok(Math.abs(render(brit) - render(open)) > 1e-4); }
  finally { core._ibifx_destroy(brit); core._ibifx_destroy(open); }
});

test('rejeita configurações inválidas e aceita cadeia vazia', () => {
  for (const items of [
    [item('unknown')], [item('stomp.gate', 'same'), item('stomp.gate', 'same')],
    [item('stomp.gate', 'bad', { '99:invalid': 1 })],
    [item('stomp.gate', 'bad', { '0:threshold': 999 })],
    Array.from({ length: 17 }, (_, index) => item('stomp.gate', `${index}`)),
  ]) {
    assert.equal(create(items), 0);
    assert.ok(core.UTF8ToString(core._ibifx_last_error()).length > 0);
  }
  const engine = requireEngine([]);
  try { assert.ok(render(engine) > 0); } finally { core._ibifx_destroy(engine); }
});

test('cada ocorrência NAM carrega seu próprio arquivo', () => {
  function nam(weight) { return JSON.stringify({ version: '0.7.0', architecture: 'Linear', config: { receptive_field: 1, bias: false }, weights: [weight], sample_rate: 48000 }); }
  core.FS.writeFile('/first.nam', nam(0.25));
  core.FS.writeFile('/second.nam', nam(0.75));
  const first = requireEngine([{ ...item('amp.nam', 'first'), filePath: '/first.nam' }]);
  const second = requireEngine([{ ...item('amp.nam', 'second'), filePath: '/second.nam' }]);
  try { assert.ok(render(second) > render(first) * 8); }
  finally { core._ibifx_destroy(first); core._ibifx_destroy(second); }
});

test('IR importada pode substituir o arquivo de uma caixa de fábrica', () => {
  core.FS.writeFile('/override.wav', core.FS.readFile('/open.wav'));
  const overridden = requireEngine([{ ...item('cab.factory.brit-4x12'), filePath: '/override.wav' }]);
  const reference = requireEngine([item('cab.factory.open-1x12')]);
  try { assert.ok(Math.abs(render(overridden) - render(reference)) < 1e-6); }
  finally { core._ibifx_destroy(overridden); core._ibifx_destroy(reference); }
});

test('NAM inválido falha na preparação e a sessão seguinte continua funcionando', () => {
  core.FS.writeFile('/model.nam', '{}');
  assert.equal(create([item('amp.nam')]), 0);
  const engine = requireEngine([item('amp.brit-800'), item('cab.factory.brit-4x12')]);
  try { assert.ok(render(engine) > 0); } finally { core._ibifx_destroy(engine); }
});

test('AudioWorklet conecta mensagens de parâmetros e bypass ao WASM real', async () => {
  let Processor;
  let readyResolve, readyReject;
  const ready = new Promise((resolve, reject) => { readyResolve = resolve; readyReject = reject; });
  globalThis.sampleRate = 48000;
  globalThis.AudioWorkletProcessor = class {
    constructor() {
      this.port = { postMessage: (message) => {
        if (message.type === 'ready') readyResolve();
        if (message.type === 'error') readyReject(new Error(message.message));
      } };
    }
  };
  globalThis.registerProcessor = (name, implementation) => { Processor = implementation; };
  await import('../apps/web/public/audio/processor.js');
  const processor = new Processor({ processorOptions: { items: [item('stomp.clean-boost', 'boost')], files: {} } });
  await ready;
  function processEnergy() {
    let energy = 0;
    for (let block = 0; block < 40; block++) {
      const input = new Float32Array(128).map((_, i) => 0.03 * Math.sin(2 * Math.PI * 1000 * (block * 128 + i) / 48000));
      const output = [new Float32Array(128), new Float32Array(128)];
      assert.equal(processor.process([[input]], [output]), true);
      assert.deepEqual(output[0], output[1]);
      if (block > 20) energy += output[0].reduce((sum, value) => sum + value * value, 0);
    }
    return energy;
  }
  try {
    const initial = processEnergy();
    processor.port.onmessage({ data: { type: 'parameter', instanceId: 'boost', key: '0:gain', value: 1 } });
    const boosted = processEnergy();
    assert.ok(boosted > initial * 2);
    processor.port.onmessage({ data: { type: 'bypass', instanceId: 'boost', bypassed: true } });
    assert.ok(processEnergy() < boosted / 2);
  } finally {
    processor.port.onmessage({ data: { type: 'dispose' } });
    assert.equal(processor.engine, 0);
    delete globalThis.sampleRate;
    delete globalThis.AudioWorkletProcessor;
    delete globalThis.registerProcessor;
  }
});
