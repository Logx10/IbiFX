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
// As caixas com som próprio, pelo nome que a página dá a cada arquivo.
const factoryCabinets = { 'brit-4x12-closed': ['/brit-closed.wav', 'Brit 4x12 Closed'], 'v30-4x12': ['/v30.wav', 'V30 4x12'],
  'studio-2x12': ['/studio.wav', 'Studio 2x12'], 'open-1x12-american': ['/open-american.wav', 'Open 1x12 American'],
  'chime-2x12': ['/chime.wav', 'Chime 2x12'], 'tweed-4x10': ['/tweed.wav', 'Tweed 4x10'] };
for (const [path, file] of Object.values(factoryCabinets))
  core.FS.writeFile(path, await readFile(new URL(`../irs/Factory/${file}.wav`, import.meta.url)));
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
      // Bright, canal e Lead Master não existem no desenho dos amps: ficam no inspetor.
      if (visual.id.startsWith('amp.') && visual.id !== 'amp.ironheart-120'
        && ['channel', 'lead', 'bright'].includes(control.id)) continue;
      // O segundo microfone não tem peça na arte: fica no inspetor.
      if (['blend', 'offset', 'invert'].includes(control.id) && /^(cab|visual)\./.test(visual.id)) continue;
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

test('cada caixa de fábrica está no catálogo e soa diferente das outras', () => {
  const levels = Object.keys(factoryCabinets).map((name) => {
    const id = `cab.factory.${name}`;
    const model = catalog.find((entry) => entry.id === id);
    assert.equal(model?.category, 'Cabinet', id);
    assert.equal(model.requires, '', `${id} já vem com a IR`);
    const engine = requireEngine([item(id)]);
    try { return render(engine); } finally { core._ibifx_destroy(engine); }
  });
  assert.equal(new Set(levels.map((level) => level.toFixed(6))).size, levels.length);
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

test('o gabinete mistura um segundo microfone', () => {
  const cab = (extra, values = {}) => {
    const base = item('cab.factory.brit-4x12', 'cab');
    return requireEngine([{ ...base, ...extra, values: { ...base.values, ...values } }]);
  };
  const brit = requireEngine([item('cab.factory.brit-4x12')]);
  const open = requireEngine([item('cab.factory.open-1x12')]);
  const onlyA = cab({ micBPath: '/open.wav' }, { '0:blend': 0 });
  const onlyB = cab({ micBPath: '/open.wav' }, { '0:blend': 1 });
  const half = cab({ micBPath: '/open.wav' });
  const twinInverted = cab({ micBPath: '/brit.wav' }, { '0:invert': 1 });
  try {
    const [a, b] = [render(brit), render(open)];
    assert.ok(Math.abs(render(onlyA) - a) < 1e-6 * a, 'blend 0 é só o mic A');
    assert.ok(Math.abs(render(onlyB) - b) < 1e-6 * b, 'blend 1 é só o mic B');
    const mixed = render(half);
    assert.ok(mixed > Math.min(a, b) * 0.2 && Math.abs(mixed - a) > 1e-3 * a, 'a metade mistura os dois');
    assert.ok(render(twinInverted) < a * 1e-8, 'o mesmo microfone invertido cancela');
  } finally {
    for (const engine of [brit, open, onlyA, onlyB, half, twinInverted]) core._ibifx_destroy(engine);
  }
  assert.equal(create([{ ...item('amp.brit-800', 'amp'), micBPath: '/open.wav' }]), 0);
  assert.equal(core.UTF8ToString(core._ibifx_last_error()), 'Mic B só existe em gabinetes: amp.brit-800');
});

test('a arte da Série 05 cobre cada controle do motor, e o Channel Strip mede a redução', async () => {
  const series = JSON.parse(await readFile(new URL('../assets/gear/serie-05/catalogo.json', import.meta.url), 'utf8'));
  assert.deepEqual(series.map((gear) => gear.id), ['amp.chime-30', 'stomp.saturator', 'stomp.bit-crusher', 'stomp.ring-modulator',
    'rack.plate-reverb', 'rack.auto-pan', 'rack.frequency-shifter', 'rack.channel-strip']);
  for (const visual of series) {
    const model = catalog.find((entry) => entry.id === visual.id);
    assert.ok(model, visual.id);
    // O canal do amp não existe na arte: fica no inspetor.
    const drawn = model.controls.filter((control) => visual.id !== 'amp.chime-30' || control.id !== 'channel');
    assert.equal(visual.controls.length, drawn.length, visual.id);
    for (const control of drawn) {
      const piece = visual.controls.find((entry) => `${entry.module}:${entry.id}` === (aliases[visual.id]?.[control.key] ?? control.key));
      assert.ok(piece, `${visual.id}/${control.key} sem peça visual`);
      assert.equal(piece.label, control.label, `${visual.id}/${control.key}`);
      assert.ok(Math.abs(piece.min - control.min) < 1e-5 && Math.abs(piece.max - control.max) < 1e-5, `${visual.id}/${control.key} faixa`);
      assert.ok(Math.abs(piece.value - control.value) < 1e-5, `${visual.id}/${control.key} padrão`);
      if (control.choices.length) {
        assert.equal(piece.type, 'switch', `${visual.id}/${control.key} é chave`);
        assert.equal(piece.asset.length, control.choices.length, `${visual.id}/${control.key}: uma imagem por posição`);
      }
    }
  }
  // Gate e compressor ligados, threshold baixo: o medidor do canal se move.
  const engine = requireEngine([item('rack.channel-strip', 'strip', { '0:comp_on': 1, '0:comp_threshold': -50, '0:comp_ratio': 8 })]);
  try {
    render(engine, 80);
    const reduction = core._ibifx_take_reduction(engine, 0);
    assert.ok(reduction > 3, `channel strip reduz ${reduction} dB`);
  } finally { core._ibifx_destroy(engine); }
});

test('o gabinete aceita um timbre de microfone em série', () => {
  // IR de microfone sintética: um passa-baixa curto, 16 bits a 44,1 kHz, com
  // meio segundo de silêncio como nos arquivos das bibliotecas.
  const taps = [0.5, 0.3, 0.15, 0.05];
  const frames = 22050;
  const bytes = new DataView(new ArrayBuffer(44 + frames * 2));
  const text = (at, value) => [...value].forEach((char, i) => bytes.setUint8(at + i, char.charCodeAt(0)));
  text(0, 'RIFF'); bytes.setUint32(4, 36 + frames * 2, true); text(8, 'WAVEfmt ');
  bytes.setUint32(16, 16, true); bytes.setUint16(20, 1, true); bytes.setUint16(22, 1, true);
  bytes.setUint32(24, 44100, true); bytes.setUint32(28, 88200, true); bytes.setUint16(32, 2, true); bytes.setUint16(34, 16, true);
  text(36, 'data'); bytes.setUint32(40, frames * 2, true);
  taps.forEach((tap, i) => bytes.setInt16(44 + i * 2, Math.round(tap * 32767), true));
  core.FS.writeFile('/mic.wav', new Uint8Array(bytes.buffer));

  const plain = requireEngine([item('cab.factory.brit-4x12')]);
  const colored = requireEngine([{ ...item('cab.factory.brit-4x12'), micColorPath: '/mic.wav' }]);
  try {
    const [a, b] = [render(plain), render(colored)];
    assert.ok(Math.abs(b - a) > 1e-3 * a, 'o timbre muda o som');
    assert.ok(b > a * 0.25 && b < a * 4, 'o volume fica na mesma faixa');
  } finally { core._ibifx_destroy(plain); core._ibifx_destroy(colored); }
  assert.equal(create([{ ...item('amp.brit-800', 'amp'), micColorPath: '/mic.wav' }]), 0);
  assert.equal(core.UTF8ToString(core._ibifx_last_error()), 'IR de microfone só existe em gabinetes: amp.brit-800');
});

test('NAM inválido falha na preparação e a sessão seguinte continua funcionando', () => {
  core.FS.writeFile('/model.nam', '{}');
  assert.equal(create([item('amp.nam')]), 0);
  const engine = requireEngine([item('amp.brit-800'), item('cab.factory.brit-4x12')]);
  try { assert.ok(render(engine) > 0); } finally { core._ibifx_destroy(engine); }
});

test('Trails preserva a primeira repetição de um eco de 90 ms no WASM e Smooth a remove', () => {
  for (const mode of [0, 1, 2]) {
    const engine = requireEngine([item('rack.digital-delay', 'eco', { '0:time': 0.09 })]);
    try {
      assert.equal(core._ibifx_set_bypass_policy(engine, 3, 8), 0);
      assert.equal(core._ibifx_set_bypass_policy(engine, mode, 31), 0);
      assert.equal(core._ibifx_set_bypass_policy(engine, mode, 8), 1);
      const data = new Float32Array(core.HEAPF32.buffer, core._ibifx_buffer(engine), 128);
      let echo = 0;
      for (let block = 0; block < 40; block++) {
        data.fill(0);
        if (block === 0) data[0] = 0.2;
        if (block === 1) assert.equal(core._ibifx_set_bypassed(engine, 0, 1), 1);
        assert.equal(core._ibifx_process(engine, 128), 1);
        // A primeira repetição de 90 ms está no frame 4.320.
        if (block === 33) echo = data[96];
      }
      if (mode === 2) assert.ok(echo > 0.01);
      else assert.ok(Math.abs(echo) < 0.00001);
    } finally { core._ibifx_destroy(engine); }
  }
});

test('AudioWorklet conecta mensagens de parâmetros e bypass ao WASM real', async () => {
  let Processor;
  let readyResolve, readyReject, stats;
  const ready = new Promise((resolve, reject) => { readyResolve = resolve; readyReject = reject; });
  globalThis.sampleRate = 48000;
  globalThis.AudioWorkletProcessor = class {
    constructor() {
      this.port = { postMessage: (message) => {
        if (message.type === 'stats') stats = message;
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
    processor.port.onmessage({ data: { type: 'bypassPolicy', mode: 2, seconds: 8 } });
    const initial = processEnergy();
    processor.port.onmessage({ data: { type: 'parameter', instanceId: 'boost', key: '0:gain', value: 1 } });
    assert.equal(stats, undefined);
    processor.port.onmessage({ data: { type: 'stats' } });
    assert.deepEqual(stats, { type: 'stats', frames: 128, blocks: 40, failedBlocks: 0, latencySamples: 31 });
    const boosted = processEnergy();
    assert.ok(boosted > initial * 2);
    processor.port.onmessage({ data: { type: 'bypass', instanceId: 'boost', bypassed: true } });
    assert.ok(processEnergy() < boosted / 2);
    const oversized = new Float32Array(2049).fill(1);
    processor.process([[]], [[oversized]]);
    assert.ok(oversized.every((sample) => sample === 0));
    processor.process([[]], [[new Float32Array(256)]]);
    processor.port.onmessage({ data: { type: 'stats' } });
    assert.deepEqual(stats, { type: 'stats', frames: 256, blocks: 122, failedBlocks: 1, latencySamples: 31 });
  } finally {
    processor.port.onmessage({ data: { type: 'dispose' } });
    assert.equal(processor.engine, 0);
    delete globalThis.sampleRate;
    delete globalThis.AudioWorkletProcessor;
    delete globalThis.registerProcessor;
  }
});

test('medidores acumulam picos finitos e cada leitura abre outra janela', () => {
  const engine = requireEngine([]);
  try {
    const data = new Float32Array(core.HEAPF32.buffer, core._ibifx_buffer(engine), 128);
    data.fill(0);
    data.set([NaN, Infinity, -0.75]);
    core._ibifx_process(engine, 128);
    data.fill(0);
    core._ibifx_process(engine, 128);
    assert.equal(core._ibifx_take_peak(engine, 0), 75);
    assert.equal(core._ibifx_take_peak(engine, 0), 0);
    assert.ok(core._ibifx_take_peak(engine, 1) > 0);
    assert.equal(core._ibifx_take_peak(engine, 1), 0);
  } finally { core._ibifx_destroy(engine); }
});

test('blocos variáveis preservam as amostras já escritas pelo worklet', () => {
  core.FS.writeFile('/rig.json', '{"items":[]}');
  const engine = core._ibifx_create(48000, 2048);
  assert.ok(engine);
  try {
    const pointer = core._ibifx_buffer(engine);
    const samples = new Float32Array(core.HEAPF32.buffer, pointer, 2048);
    for (const frames of [128, 256, 32, 512, 64, 2048]) {
      samples.fill(0);
      samples[frames - 1] = 0.25;
      assert.equal(core._ibifx_process(engine, frames), 1);
      assert.equal(core._ibifx_buffer(engine), pointer);
      assert.ok(samples[frames - 1] > 0.02, `impulso perdido em ${frames} frames`);
    }
    assert.equal(core._ibifx_process(engine, 2049), 0);
  } finally {
    core._ibifx_destroy(engine);
  }
});

test('amostras inválidas não contaminam o estado do filtro ou o próximo bloco', () => {
  const engine = requireEngine([]);
  try {
    const samples = new Float32Array(core.HEAPF32.buffer, core._ibifx_buffer(engine), 128);
    samples.fill(0);
    samples.set([NaN, Infinity, -Infinity]);
    assert.equal(core._ibifx_process(engine, 128), 1);
    assert.ok(samples.every(Number.isFinite));
    samples.fill(0);
    samples[0] = 0.25;
    assert.equal(core._ibifx_process(engine, 128), 1);
    assert.ok(samples.every(Number.isFinite) && samples[0] > 0.02);
  } finally {
    core._ibifx_destroy(engine);
  }
});

// Estéreo: entrada mono, L e R separados a partir do Merge.
const tone = (n) => 0.05 * Math.sin(2 * Math.PI * 440 * n / 48000);
const controlIndex = (engine, index, key) => snapshot(engine)[index].controls.findIndex((control) => control.key === key);
function renderStereo(engine, blocks, source = tone) {
  const left = new Float32Array(core.HEAPF32.buffer, core._ibifx_buffer(engine), 128);
  const right = new Float32Array(core.HEAPF32.buffer, core._ibifx_right_buffer(engine), 128);
  const out = { left: new Float32Array(blocks * 128), right: new Float32Array(blocks * 128) };
  for (let block = 0; block < blocks; block++) {
    for (let i = 0; i < 128; i++) left[i] = source(block * 128 + i);
    assert.equal(core._ibifx_process(engine, 128), 1);
    out.left.set(left, block * 128);
    out.right.set(right, block * 128);
  }
  return out;
}
const half = (samples) => samples.subarray(samples.length / 2);
const energyOf = (samples) => samples.reduce((sum, value) => sum + value * value, 0);
function maxError(actual, expected, scale = 1) {
  let error = 0;
  for (let i = 0; i < actual.length; i++) error = Math.max(error, Math.abs(actual[i] - scale * expected[i]));
  return error;
}

test('sem Split, os dois canais saem idênticos', () => {
  const engine = requireEngine([item('amp.brit-800'), item('cab.factory.brit-4x12')]);
  try {
    const { left, right } = renderStereo(engine, 20);
    assert.ok(energyOf(left) > 0);
    assert.deepEqual(left, right);
  } finally { core._ibifx_destroy(engine); }
});

test('pan, nível e mudo de cada caminho não vazam entre canais', () => {
  const engine = requireEngine([item('route.split', 'a', { '0:pan': -1 }),
    item('route.branch', 'b', { '0:pan': 1, '0:level': 0.5 }), item('route.merge', 'm')]);
  try {
    let out = renderStereo(engine, 40);
    assert.ok(energyOf(half(out.left)) > 0);
    // Caminhos vazios e iguais: R carrega só o Branch, com metade do nível.
    assert.ok(maxError(half(out.right), half(out.left), 0.5) < 1e-6);
    const leftEnergy = energyOf(half(out.left));

    assert.equal(core._ibifx_set_bypassed(engine, 1, 1), 1);
    out = renderStereo(engine, 40);
    assert.ok(half(out.right).every((sample) => sample === 0), 'caminho mudo vazou em R');
    assert.ok(Math.abs(energyOf(half(out.left)) / leftEnergy - 1) < 0.01);

    assert.equal(core._ibifx_set_bypassed(engine, 1, 0), 1);
    assert.equal(core._ibifx_set_parameter(engine, 0, controlIndex(engine, 0, '0:pan'), 0), 1);
    out = renderStereo(engine, 40);
    assert.ok(maxError(half(out.right), half(out.left), 1.5) < 1e-5);

    // Saída e limitador ficam depois do Merge e atuam nos dois canais.
    const before = [energyOf(half(out.left)), energyOf(half(out.right))];
    assert.equal(core._ibifx_set_output_db(engine, -6.0206), 1);
    out = renderStereo(engine, 40);
    assert.ok(Math.abs(energyOf(half(out.left)) / before[0] - 0.25) < 0.01);
    assert.ok(Math.abs(energyOf(half(out.right)) / before[1] - 0.25) < 0.01);
  } finally { core._ibifx_destroy(engine); }
});

test('módulos depois do Merge têm estado próprio em cada canal', () => {
  const engine = requireEngine([item('route.split', 'a', { '0:pan': -1 }),
    item('route.branch', 'b', { '0:pan': 1, '0:level': 0 }), item('route.merge', 'm'), item('rack.digital-delay', 'eco', { '0:time': 0.09 })]);
  try {
    const { left, right } = renderStereo(engine, 40, (n) => n === 0 ? 0.2 : 0);
    // A primeira repetição de 90 ms está no frame 4.320, só em L.
    assert.ok(Math.abs(left[4320]) > 0.01);
    assert.ok(right.every((sample) => sample === 0), 'a cauda de L vazou em R');
  } finally { core._ibifx_destroy(engine); }
});

test('um segundo Split recebe a soma mono do trecho anterior', () => {
  const reference = requireEngine([]);
  const engine = requireEngine([item('route.split', 'a', { '0:pan': -1 }), item('route.merge', 'm'),
    item('route.split', 'c'), item('route.merge', 'n')]);
  try {
    const dry = energyOf(half(renderStereo(reference, 40).left));
    const { left, right } = renderStereo(engine, 40);
    assert.deepEqual(left, right);
    // L = x e R = 0 viram (L + R) / 2 antes do segundo trecho.
    assert.ok(Math.abs(energyOf(half(left)) / dry - 0.25) < 0.01);
  } finally {
    core._ibifx_destroy(reference);
    core._ibifx_destroy(engine);
  }
});

test('rejeita rotas malformadas antes de montar a cadeia', () => {
  const [split, branch, merge] = ['route.split', 'route.branch', 'route.merge'];
  const routes = (...ids) => ids.map((id, index) => item(id, `r${index}`));
  for (const [ids, message] of [[[branch], /Caminho sem Split/], [[merge], /Merge sem Split/],
    [[split], /sem Merge/], [[split, split, merge, merge], /Split dentro/], [[split, merge, merge], /Merge sem Split/]]) {
    assert.equal(create(routes(...ids)), 0);
    assert.match(core.UTF8ToString(core._ibifx_last_error()), message);
  }
  for (const ids of [[split, merge], [split, branch, branch, merge, split, merge]]) {
    const engine = requireEngine(routes(...ids));
    try { renderStereo(engine, 2); } finally { core._ibifx_destroy(engine); }
  }
  for (const id of [split, branch, merge]) assert.ok(catalog.some((entry) => entry.id === id));
});

import { addLane as addRouteLane, insertGear as insertRouteGear, insertSection as insertRouteSection,
  moveToSlot as moveRouteToSlot, removeItem as removeRouteItem, routeError } from '../apps/web/src/audio/routes.ts';

// Gerador determinístico para que uma falha se repita.
function random(seed) {
  return () => ((seed = (seed * 1103515245 + 12345) >>> 0) / 2 ** 32);
}

test('a regra de rotas da UI aceita e recusa as mesmas cadeias que o núcleo', () => {
  const next = random(7);
  const pool = ['route.split', 'route.branch', 'route.merge', 'stomp.clean-boost'];
  let accepted = 0;
  for (let round = 0; round < 600; round++) {
    const items = Array.from({ length: Math.floor(next() * 9) }, (_, i) => item(pool[Math.floor(next() * pool.length)], `x${i}`));
    const engine = create(items);
    const expected = routeError(items);
    if (engine) core._ibifx_destroy(engine);
    assert.equal(Boolean(engine), expected === null, JSON.stringify(items.map((entry) => entry.gearId)));
    if (!engine) assert.equal(core.UTF8ToString(core._ibifx_last_error()), expected);
    else ++accepted;
  }
  assert.ok(accepted > 50);
});

test('qualquer sequência de edições da UI gera um rig que o núcleo aceita', () => {
  const next = random(11);
  let serial = 0;
  const make = (gearId) => ({ ...item(gearId, `e${++serial}`), bypassed: false });
  const pick = (list) => list[Math.floor(next() * list.length)];
  for (let round = 0; round < 40; round++) {
    let items = [];
    for (let step = 0; step < 25; step++) {
      const target = items.length ? pick(items).instanceId : '';
      const slot = Math.floor(next() * (items.length + 1));
      const edit = Math.floor(next() * 5);
      if (edit === 0) items = insertRouteSection(items, slot, make);
      else if (edit === 1) items = insertRouteGear(items, make('stomp.clean-boost'), slot);
      else if (edit === 2 && target) items = addRouteLane(items, target, make);
      else if (edit === 3 && target) items = removeRouteItem(items, target);
      else if (target) items = moveRouteToSlot(items, target, slot);
      assert.equal(routeError(items), null);
    }
    const engine = requireEngine(items);
    try { renderStereo(engine, 2); } finally { core._ibifx_destroy(engine); }
  }
});

// Loop de efeitos: os efeitos entram entre o pré e a potência do amp.
const looped = (gearId, instanceId, loop) => ({ ...item(gearId, instanceId), loop });
const burst = (n) => n < 1280 ? 0.3 * Math.sin(2 * Math.PI * 220 * n / 48000) : 0;
function hard(items) {
  const engine = requireEngine(items);
  assert.equal(core._ibifx_set_bypass_policy(engine, 0, 8), 1);
  return engine;
}
function renderOnce(items, prepare = () => {}, blocks = 120, source = burst) {
  const engine = hard(items);
  try { prepare(engine); return renderStereo(engine, blocks, source).left; } finally { core._ibifx_destroy(engine); }
}

test('o catálogo marca os amps com loop e os efeitos que podem entrar nele', () => {
  const flags = new Map(catalog.map((entry) => [entry.id, entry]));
  for (const id of ['amp.brit-800', 'amp.american-clean', 'amp.ironheart-120']) assert.equal(flags.get(id).loop, true, id);
  for (const id of ['amp.nam', 'amp.ironheart-preamp', 'cab.factory.brit-4x12', 'stomp.analog-echo', 'route.split'])
    assert.equal(flags.get(id).loop, false, id);
  for (const id of ['stomp.analog-echo', 'rack.digital-delay', 'eq.tone-stack']) assert.equal(flags.get(id).loopable, true, id);
  for (const id of ['amp.brit-800', 'rack.ironheart-master', 'cab.factory.brit-4x12', 'amp.nam', 'route.merge'])
    assert.equal(flags.get(id).loopable, false, id);
});

test('delay no loop soa diferente de antes do amp e de depois dele', () => {
  const echo = () => item('rack.digital-delay', 'dly');
  const before = renderOnce([echo(), item('amp.brit-800', 'amp')]);
  const inLoop = renderOnce([looped('amp.brit-800', 'amp', [echo()])]);
  const after = renderOnce([item('amp.brit-800', 'amp'), echo()]);
  for (const [a, b] of [[before, inLoop], [inLoop, after], [before, after]]) assert.ok(maxError(a, b) > 1e-3);
  // No loop, a cauda do delay ainda passa pela potência do amp.
  assert.ok(energyOf(half(inLoop)) > 0);
});

test('o snapshot segue a ordem do motor e cada efeito do loop tem controles próprios', () => {
  const engine = hard([looped('amp.brit-800', 'amp', [item('stomp.clean-boost', 'boost')]), item('cab.factory.brit-4x12', 'cab')]);
  try {
    assert.deepEqual(snapshot(engine).map((entry) => entry.instanceId), ['amp', 'boost', 'cab']);
    const plain = renderStereo(engine, 30).left;
    assert.equal(core._ibifx_set_parameter(engine, 1, controlIndex(engine, 1, '0:gain'), 1), 1);
    assert.ok(maxError(renderStereo(engine, 30).left, plain) > 1e-3);
  } finally { core._ibifx_destroy(engine); }
});

test('bypass de um efeito do loop soa como o loop vazio', () => {
  const empty = renderOnce([looped('amp.brit-800', 'amp', [])]);
  const bypassed = renderOnce([looped('amp.brit-800', 'amp', [item('rack.digital-delay', 'dly')])],
    (engine) => assert.equal(core._ibifx_set_bypassed(engine, 1, 1), 1));
  assert.ok(maxError(bypassed, empty) < 1e-6);
});

test('bypass do amp leva pré e potência e deixa o loop tocando sozinho', () => {
  // O amp em bypass mantém a latência declarada (pré e potência, 31 + 31):
  // a saída é o loop sozinho, 62 amostras depois. O sinal só entra quando
  // as rampas de partida já assentaram, para o atraso não mudar o resultado.
  const quiet = 4096;
  const settled = (n) => n < quiet ? 0 : burst(n - quiet);
  const late = (signal, samples) => Float32Array.from(signal, (_, i) => i < samples ? 0 : signal[i - samples]);
  const alone = late(renderOnce([item('rack.digital-delay', 'dly')], () => {}, 160, settled), 62);
  const ampOff = renderOnce([looped('amp.brit-800', 'amp', [item('rack.digital-delay', 'dly')])], (engine) => {
    assert.equal(core._ibifx_set_bypassed(engine, 0, 1), 1);
  }, 160, settled);
  assert.ok(energyOf(alone) > 0);
  assert.ok(maxError(ampOff, alone) < 1e-6);
  // Na receita de dois módulos o loop fica entre o pré e o master.
  const iron = renderOnce([looped('amp.ironheart-120', 'amp', [item('rack.digital-delay', 'dly')])],
    (engine) => assert.equal(core._ibifx_set_bypassed(engine, 0, 1), 1), 160, settled);
  assert.ok(maxError(iron, alone) < 1e-6);
});

test('rejeita loops que o motor não sabe montar', () => {
  const cases = [
    [[looped('amp.nam', 'nam', [])], 'Este equipamento não tem loop de efeitos: amp.nam'],
    [[looped('route.split', 's', []), item('route.merge', 'm')], 'Este equipamento não tem loop de efeitos: route.split'],
    [[looped('stomp.clean-boost', 'b', [])], 'Este equipamento não tem loop de efeitos: stomp.clean-boost'],
    [[{ ...item('amp.brit-800', 'amp'), loop: {} }], 'Loop de efeitos inválido'],
    [[looped('amp.brit-800', 'amp', [item('cab.factory.brit-4x12', 'cab')])], 'Equipamento não permitido no loop: cab.factory.brit-4x12'],
    [[looped('amp.brit-800', 'amp', [item('amp.brit-plexi', 'other')])], 'Equipamento não permitido no loop: amp.brit-plexi'],
    [[looped('amp.brit-800', 'amp', [item('rack.ironheart-master', 'm')])], 'Equipamento não permitido no loop: rack.ironheart-master'],
    [[looped('amp.brit-800', 'amp', [looped('stomp.clean-boost', 'b', [])])], 'Equipamento não permitido no loop: stomp.clean-boost'],
    [[looped('amp.brit-800', 'amp', [{ ...item('stomp.clean-boost', 'b'), filePath: '/model.nam' }])], 'Equipamento não permitido no loop: stomp.clean-boost'],
  ];
  for (const [items, message] of cases) {
    assert.equal(create(items), 0, message);
    assert.equal(core.UTF8ToString(core._ibifx_last_error()), message);
  }
  // A identidade é única e o limite conta os efeitos do loop.
  assert.equal(create([looped('amp.brit-800', 'same', [item('stomp.gate', 'same')])]), 0);
  assert.equal(create([looped('amp.brit-800', 'amp', Array.from({ length: 16 }, (_, i) => item('stomp.gate', `g${i}`)))]), 0);
  const full = create([looped('amp.brit-800', 'amp', Array.from({ length: 15 }, (_, i) => item('stomp.gate', `g${i}`)))]);
  assert.ok(full);
  core._ibifx_destroy(full);
});

test('edições aleatórias com loops geram rigs que o núcleo aceita', () => {
  const flags = new Map(catalog.map((entry) => [entry.id, entry]));
  const rules = { hasLoop: (id) => flags.get(id)?.loop === true, loopable: (id) => flags.get(id)?.loopable === true };
  const next = random(23);
  let serial = 0;
  const pick = (list) => list[Math.floor(next() * list.length)];
  const pool = ['amp.brit-800', 'amp.ironheart-120', 'stomp.clean-boost', 'rack.digital-delay', 'cab.factory.brit-4x12'];
  let loops = 0;
  for (let round = 0; round < 40; round++) {
    let items = [];
    for (let step = 0; step < 30; step++) {
      const all = items.flatMap((entry) => [entry, ...(entry.loop ?? [])]);
      const target = all.length ? pick(all).instanceId : '';
      const amps = items.filter((entry) => rules.hasLoop(entry.gearId));
      const place = amps.length && next() < 0.5
        ? { index: Math.floor(next() * 3), loop: pick(amps).instanceId }
        : { index: Math.floor(next() * (items.length + 1)) };
      const edit = Math.floor(next() * 5);
      if (edit === 0) items = insertRouteSection(items, place.index, (gearId) => item(gearId, `r${++serial}`));
      else if (edit === 1) items = insertRouteGear(items, item(pick(pool), `e${++serial}`), place, rules);
      else if (edit === 2 && target) items = removeRouteItem(items, target);
      else if (target) items = moveRouteToSlot(items, target, place, rules);
      assert.equal(routeError(items), null);
    }
    loops += items.filter((entry) => entry.loop?.length).length;
    const engine = requireEngine(items);
    try { renderStereo(engine, 2); } finally { core._ibifx_destroy(engine); }
  }
  assert.ok(loops > 5, `poucos loops exercitados: ${loops}`);
});

test('a curva do Studio EQ na tela bate com o som do motor', async () => {
  const { studioEqResponse } = await import('../apps/web/src/audio/eqResponse.ts');
  const values = { lowCut: 90, lowMidFreq: 300, lowMidGain: -6, lowMidQ: 1.5, highMidFreq: 2500, highMidGain: 4, highMidQ: 0.8, highCut: 9000, level: -2 };
  const keyed = Object.fromEntries(Object.entries(values).map(([key, value]) => [`0:${key}`, value]));
  const tone = (engine, hz) => {
    const pointer = core._ibifx_buffer(engine);
    const samples = new Float32Array(core.HEAPF32.buffer, pointer, 128);
    let energy = 0;
    for (let block = 0; block < 300; block++) {
      for (let i = 0; i < 128; i++) samples[i] = 0.05 * Math.sin(2 * Math.PI * hz * (block * 128 + i) / 48000);
      assert.equal(core._ibifx_process(engine, 128), 1);
      if (block >= 150) for (const sample of samples) energy += sample * sample;
    }
    return energy;
  };
  for (const hz of [60, 300, 1000, 2500, 12000]) {
    const engine = requireEngine([item('eq.studio', 'eq', keyed)]);
    const flat = requireEngine([item('eq.studio', 'eq')]);
    try {
      const measured = 10 * Math.log10(tone(engine, hz) / tone(flat, hz));
      const [drawn] = studioEqResponse(values, [hz], 48000);
      assert.ok(Math.abs(measured - drawn) < 0.35, `${hz} Hz: medido ${measured.toFixed(2)} dB, desenhado ${drawn.toFixed(2)} dB`);
    } finally { core._ibifx_destroy(engine); core._ibifx_destroy(flat); }
  }
});

test('o motor mede loudness, true peak e espectro da saída', () => {
  const engine = requireEngine([item('eq.studio', 'eq')]);
  try {
    const pointer = core._ibifx_buffer(engine);
    const samples = new Float32Array(core.HEAPF32.buffer, pointer, 128);
    // Seno de 1 kHz em -20 dBFS por 1 s: ~-20 LUFS na saída estéreo.
    for (let block = 0; block < 375; block++) {
      for (let i = 0; i < 128; i++) samples[i] = 0.1 * Math.sin(2 * Math.PI * 1000 * (block * 128 + i) / 48000);
      assert.equal(core._ibifx_process(engine, 128), 1);
    }
    assert.ok(Math.abs(core._ibifx_loudness(engine, 0) + 20) < 0.5, `momentary ${core._ibifx_loudness(engine, 0)}`);
    assert.ok(Math.abs(core._ibifx_loudness(engine, 3) + 20) < 0.5, `true peak ${core._ibifx_loudness(engine, 3)}`);
    const bands = new Float32Array(core.HEAPF32.buffer, core._ibifx_spectrum(engine), core._ibifx_spectrum_bands());
    const loudest = bands.indexOf(Math.max(...bands));
    assert.ok(Math.abs(20 * 2 ** (loudest / 6) - 1000) < 120, `banda mais alta em ${20 * 2 ** (loudest / 6)} Hz`);
    core._ibifx_reset_loudness(engine);
    samples.fill(0);
    core._ibifx_process(engine, 128);
    assert.ok(core._ibifx_loudness(engine, 3) < -40, 'reset zera o pico');
  } finally { core._ibifx_destroy(engine); }
});

test('a arte da Série 04 cobre cada controle do motor, e o motor mede a redução de ganho', async () => {
  const series = JSON.parse(await readFile(new URL('../assets/gear/serie-04/catalogo.json', import.meta.url), 'utf8'));
  assert.deepEqual(series.map((gear) => gear.id), ['eq.studio', 'rack.studio-compressor', 'rack.maximizer']);
  for (const visual of series) {
    const model = catalog.find((entry) => entry.id === visual.id);
    assert.ok(model, visual.id);
    assert.equal(visual.controls.length, model.controls.length, visual.id);
    for (const control of model.controls) {
      const piece = visual.controls.find((entry) => `${entry.module}:${entry.id}` === control.key);
      assert.ok(piece, `${visual.id}/${control.key} sem peça visual`);
      assert.equal(piece.label.toLowerCase(), control.label.toLowerCase(), `${visual.id}/${control.key}`);
      assert.ok(Math.abs(piece.min - control.min) < 1e-5, `${visual.id}/${control.key} min`);
      assert.ok(Math.abs(piece.max - control.max) < 1e-5, `${visual.id}/${control.key} max`);
    }
  }
  // Compressor em 4:1 com threshold baixo e Maximizer empurrado: os dois reduzem.
  const engine = requireEngine([item('rack.studio-compressor', 'comp', { '0:threshold': -40, '0:ratio': 4 }),
    item('rack.maximizer', 'max', { '0:threshold': -12 }), item('stomp.clean-boost', 'boost')]);
  try {
    render(engine, 80);
    const comp = core._ibifx_take_reduction(engine, 0), max = core._ibifx_take_reduction(engine, 1);
    assert.ok(comp > 3, `compressor reduz ${comp} dB`);
    assert.ok(max >= 0, `maximizer mede ${max} dB`);
    assert.equal(core._ibifx_take_reduction(engine, 2), -1, 'um pedal comum não tem medidor');
    assert.equal(core._ibifx_take_reduction(engine, 0), 0, 'cada leitura abre outra janela');
  } finally { core._ibifx_destroy(engine); }
});
