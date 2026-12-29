// Paridade de áudio: o mesmo rig e a mesma entrada no WASM que a web serve
// e no LiveEngine nativo (modo --offline, pelo mesmo processBlock do
// callback). Os dois compilam o mesmo C++ com compiladores e bibliotecas
// matemáticas diferentes; a diferença tem de ficar no ruído de arredondamento.
//
// Roda só com IBIFX_NATIVE_ENGINE apontando para ibifx_native_engine.

import assert from 'node:assert/strict';
import { test } from 'node:test';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

import createCore from '../apps/web/public/audio/ibifx-core.mjs';
import { defaultControls } from '../apps/web/src/audio/contract.ts';
import manifest from '../apps/web/public/audio/build-manifest.json' with { type: 'json' };
import { openNativeBridge } from '../apps/engine/stdio.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const native = process.env.IBIFX_NATIVE_ENGINE;
const rate = 48000;
const block = 128;

// Erro máximo aceito, relativo ao RMS da saída. −80 dB fica muito abaixo do
// que se ouve e muito acima do arredondamento de float que esperamos.
const limitDb = -80;

// Uma nota pinçada: harmônicos de 110 Hz com decaimento e um ataque de ruído.
function pluck(seconds = 1.5) {
  const samples = new Float32Array(Math.round(seconds * rate));
  let seed = 1;
  for (let i = 0; i < samples.length; i++) {
    const t = i / rate;
    let value = 0;
    for (let h = 1; h <= 8; h++) value += Math.sin(2 * Math.PI * 110 * h * t) * Math.exp(-t * (2 + h)) / h;
    seed = (seed * 1664525 + 1013904223) >>> 0;
    if (i < 480) value += ((seed / 2 ** 32) * 2 - 1) * (1 - i / 480) * 0.5;
    samples[i] = 0.3 * value;
  }
  return samples;
}

const item = (gearId, instanceId, extra = {}) => ({ gearId, instanceId, values: {}, bypassed: false, ...extra });
// Cada rig com os caminhos de arquivo do WASM (FS virtual) e do nativo (disco).
const rigs = (namPath) => [
  ['drive, amp, gabinete e delay', [item('stomp.green-screamer', 'drive'), item('amp.brit-800', 'amp'),
    item('cab.factory.brit-4x12', 'cab'), item('rack.digital-delay', 'delay')]],
  ['Ironheart 120 em 8×', [item('amp.ironheart-120', 'amp', { oversampling: 8 }), item('cab.factory.open-1x12', 'cab')]],
  ['Chime 30 na caixa dele', [item('amp.chime-30', 'amp'), item('cab.factory.chime-2x12', 'cab')]],
  ['vias estéreo com Merge e efeitos depois', [item('route.split', 's', { values: { '0:pan': -0.8 } }),
    item('amp.american-clean', 'clean'), item('route.branch', 'b', { values: { '0:pan': 0.8 } }),
    item('amp.brit-800', 'dirt'), item('route.merge', 'm'), item('stomp.analog-echo', 'echo'), item('rack.hall', 'hall')]],
  ['loop de efeitos e dois microfones', [item('amp.brit-800', 'amp', { loop: [item('rack.digital-delay', 'dly')] }),
    item('cab.factory.brit-4x12', 'cab', { micBPath: { web: '/open.wav', native: 'irs/Factory/Open 1x12.wav' },
      values: { '0:blend': 0.4, '0:offset': 0.3 } })]],
  ['transposição e oitava abaixo antes do amp', [item('stomp.transpose', 'drop', { values: { '0:semitones': -2 } }),
    item('stomp.octave-down', 'oct'), item('amp.american-clean', 'amp'), item('cab.factory.open-1x12', 'cab')]],
  ['efeitos estéreo depois do gabinete', [item('amp.american-clean', 'amp'), item('cab.factory.open-1x12', 'cab'),
    item('rack.stereo-chorus', 'cho'), item('rack.ping-pong', 'pp', { values: { '0:time': 0.05 } }),
    item('rack.stereo-hall', 'hall'), item('rack.slapback', 'slap')]],
  ['captura NAM', [item('amp.nam', 'nam', { filePath: { web: '/model.nam', native: namPath } }), item('cab.factory.brit-4x12', 'cab')]],
];
// Escolhe o caminho de cada motor nos campos de arquivo.
const pathsFor = (items, side) => items.map((entry) => {
  const result = { ...entry };
  for (const key of ['filePath', 'micBPath']) if (entry[key]) result[key] = entry[key][side];
  if (entry.loop) result.loop = pathsFor(entry.loop, side);
  return result;
});

async function renderWeb(core, items, input) {
  core.FS.writeFile('/rig.json', JSON.stringify({ items, controls: defaultControls }));
  const engine = core._ibifx_create(rate, block);
  assert.ok(engine, core.UTF8ToString(core._ibifx_last_error()));
  try {
    const left = new Float32Array(input.length), right = new Float32Array(input.length);
    const samples = new Float32Array(core.HEAPF32.buffer, core._ibifx_buffer(engine), block);
    const other = new Float32Array(core.HEAPF32.buffer, core._ibifx_right_buffer(engine), block);
    for (let at = 0; at < input.length; at += block) {
      const frames = Math.min(block, input.length - at);
      samples.set(input.subarray(at, at + frames));
      assert.equal(core._ibifx_process(engine, frames), 1);
      left.set(samples.subarray(0, frames), at);
      right.set(other.subarray(0, frames), at);
    }
    return { left, right };
  } finally { core._ibifx_destroy(engine); }
}

async function renderNative(items, input) {
  const bridge = await openNativeBridge(native, '--offline', root);
  try {
    await bridge.request({ type: 'start', items, controls: defaultControls, outputDb: 0, scenes: [] });
    const { left, right } = await bridge.request({ type: 'render', input: Array.from(input) });
    return { left: Float32Array.from(left), right: Float32Array.from(right) };
  } finally { await bridge.close(); }
}

// Erro máximo em dB relativo ao RMS da referência.
function errorDb(actual, expected) {
  let worst = 0, energy = 0;
  for (let i = 0; i < expected.length; i++) {
    worst = Math.max(worst, Math.abs(actual[i] - expected[i]));
    energy += expected[i] * expected[i];
  }
  const rms = Math.sqrt(energy / expected.length);
  return { rms, db: worst === 0 ? -Infinity : 20 * Math.log10(worst / rms) };
}

if (native) {
  test('o motor nativo tem a mesma identidade de build da interface', async () => {
    const bridge = await openNativeBridge(native, '--offline', root);
    try {
      const info = await bridge.request({ type: 'info' });
      assert.deepEqual(info, { engine: manifest.engine, presetFormat: manifest.presetFormat, catalogHash: manifest.catalogHash });
    } finally { await bridge.close(); }
  });

  test('o mesmo rig soa igual no WASM e no LiveEngine nativo', { timeout: 120000 }, async (t) => {
    const core = await createCore();
    const folder = await mkdtemp(join(tmpdir(), 'ibifx-parity-'));
    t.after(() => rm(folder, { recursive: true, force: true }));
    // Um NAM linear mínimo, o mesmo arquivo nos dois motores.
    const nam = JSON.stringify({ version: '0.7.0', architecture: 'Linear', config: { receptive_field: 4, bias: false },
      weights: [0.5, 0.25, -0.1, 0.05], sample_rate: 48000 });
    const namPath = join(folder, 'linear.nam');
    await writeFile(namPath, nam);
    core.FS.writeFile('/model.nam', nam);
    for (const [path, file] of [['/brit.wav', 'Brit 4x12.wav'], ['/open.wav', 'Open 1x12.wav'], ['/chime.wav', 'Chime 2x12.wav']])
      core.FS.writeFile(path, await readFile(join(root, 'irs/Factory', file)));

    const input = pluck();
    for (const [name, items] of rigs(namPath)) {
      const web = await renderWeb(core, pathsFor(items, 'web'), input);
      const host = await renderNative(pathsFor(items, 'native'), input);
      for (const side of ['left', 'right']) {
        assert.equal(host[side].length, web[side].length, `${name}: tamanho`);
        assert.ok(host[side].every(Number.isFinite), `${name}: amostras finitas`);
        const { rms, db } = errorDb(host[side], web[side]);
        assert.ok(rms > 1e-4, `${name}/${side}: há som (${rms})`);
        t.diagnostic(`${name} · ${side}: erro máximo ${db.toFixed(1)} dB do RMS`);
        assert.ok(db < limitDb, `${name}/${side}: erro de ${db.toFixed(1)} dB passa de ${limitDb} dB`);
      }
      // Os efeitos estéreo têm de chegar à saída com L e R diferentes.
      const apart = errorDb(host.left, host.right).db;
      if (name.includes('estéreo')) {
        t.diagnostic(`${name}: L−R a ${apart.toFixed(1)} dB do RMS`);
        assert.ok(apart > -30, `${name}: L e R deviam ser diferentes`);
      }
    }
  });
}
