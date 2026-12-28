import assert from 'node:assert/strict';
import { test } from 'node:test';
import { readFile } from 'node:fs/promises';
import createPresets from '../apps/web/public/audio/ibifx-presets.mjs';
import createCore from '../apps/web/public/audio/ibifx-core.mjs';
import { presetConverter, presetFileName, structureKey } from '../apps/web/src/audio/presets.ts';
import { validateRig, defaultControls } from '../apps/web/src/audio/contract.ts';

// O mesmo conversor C++ que a interface carrega, e o motor do AudioWorklet.
const presets = presetConverter(await createPresets());
const core = await createCore();
const source = (path) => readFile(new URL(`../${path}`, import.meta.url), 'utf8');
const factory = await source('presets/factory/08-quatro-cenas.ibifxpreset');
core.FS.writeFile('/brit.wav', await readFile(new URL('../irs/Factory/Brit 4x12.wav', import.meta.url)));

function engineFor(document) {
  core.FS.writeFile('/rig.json', JSON.stringify({ items: document.items, controls: defaultControls,
    outputDb: document.outputDb, scenes: document.scenes }));
  const engine = core._ibifx_create(48000, 128);
  assert.ok(engine, core.UTF8ToString(core._ibifx_last_error()));
  return engine;
}
const snapshot = (engine) => JSON.parse(core.UTF8ToString(core._ibifx_snapshot_json(engine)));
const scenesOf = (engine) => JSON.parse(core.UTF8ToString(core._ibifx_scenes_json(engine)));
const drain = (engine) => {
  const left = new Float32Array(core.HEAPF32.buffer, core._ibifx_buffer(engine), 128);
  for (let block = 0; block < 4; ++block) { left.fill(0); assert.equal(core._ibifx_process(engine, 128), 1); }
};
const valueOf = (engine, item, key) => {
  const controls = snapshot(engine)[item].controls;
  return core._ibifx_parameter_value(engine, item, controls.findIndex((control) => control.key === key));
};

test('preset de fábrica abre com itens, cenas e saída, sem pedir arquivo', () => {
  const opened = presets.open(factory);
  assert.equal(opened.name, 'Quatro Cenas');
  assert.equal(opened.format, 4);
  assert.equal(opened.outputDb, -3);
  assert.deepEqual(opened.items.map((item) => item.gearId), ['stomp.green-screamer', 'amp.american-clean',
    'cab.factory.brit-4x12', 'rack.digital-delay', 'rack.hall', 'rack.output-limiter']);
  assert.deepEqual(opened.scenes.map((scene) => scene.name), ['Clean', 'Crunch', 'High Gain', 'Solo']);
  assert.deepEqual(opened.files, []);
  assert.doesNotThrow(() => validateRig({ controls: defaultControls, items: opened.items, outputDb: opened.outputDb,
    scenes: opened.scenes, onError() {} }));
});

test('salvar e abrir de novo devolve o mesmo rig e as mesmas cenas', () => {
  const opened = presets.open(factory);
  const text = presets.save({ name: 'Cópia', outputDb: opened.outputDb, items: opened.items, scenes: opened.scenes });
  assert.match(text, /^preset Cópia\nformat 5\n/);
  const again = presets.open(text);
  assert.deepEqual(again.items, opened.items);
  assert.deepEqual(again.scenes, opened.scenes);
  assert.equal(presets.save({ ...again, name: 'Cópia' }), text);
});

test('as cenas do preset trocam os valores no motor e voltam iguais', () => {
  const opened = presets.open(factory);
  const engine = engineFor(opened);
  try {
    assert.equal(core._ibifx_scene_mask(engine), 0xF);
    assert.deepEqual(scenesOf(engine), opened.scenes);
    const before = valueOf(engine, 1, '0:volume');
    assert.equal(core._ibifx_set_scene(engine, 2), 1);
    drain(engine);
    const highGain = opened.scenes[2].slots[4].parameters.volume;
    assert.ok(Math.abs(valueOf(engine, 1, '0:volume') - highGain) < 1e-6);
    assert.notEqual(before, highGain);
  } finally { core._ibifx_destroy(engine); }
});

test('cena salva durante a sessão entra no preset gravado', () => {
  const opened = presets.open(factory);
  const engine = engineFor({ ...opened, scenes: [] });
  try {
    assert.equal(core._ibifx_scene_mask(engine), 0);
    const volume = snapshot(engine)[1].controls.findIndex((control) => control.key === '0:volume');
    assert.equal(core._ibifx_set_parameter(engine, 1, volume, 0.9), 1);
    drain(engine);
    assert.equal(core._ibifx_save_scene(engine, 3, 50), 1);
    const scenes = scenesOf(engine);
    assert.equal(scenes.length, 1);
    const reopened = presets.open(presets.save({ name: 'Sessão', outputDb: 0, items: opened.items, scenes }));
    assert.equal(reopened.scenes[0].index, 3);
    assert.equal(reopened.scenes[0].transitionMs, 50);
    assert.ok(Math.abs(reopened.scenes[0].slots[4].parameters.volume - 0.9) < 1e-6);
  } finally { core._ibifx_destroy(engine); }
});

test('loop, rotas e arquivos escolhidos sobrevivem ao arquivo', () => {
  const item = (instanceId, gearId, extra = {}) => ({ instanceId, gearId, values: {}, bypassed: false, ...extra });
  const items = [
    item('s', 'route.split'), item('drive', 'stomp.green-screamer'), item('b', 'route.branch'), item('m', 'route.merge'),
    item('amp', 'amp.brit-800', { loop: [item('dly', 'rack.digital-delay', { bypassed: true })] }),
    item('cab', 'visual.studio-2x12', { file: { name: 'Sala grande.wav' } }),
    item('nam', 'amp.nam', { fileName: 'Captura.nam' }),
  ];
  const text = presets.save({ name: 'Completo', outputDb: -2, items, scenes: [] });
  assert.match(text, /item amp\.brit-800 7 loop 1\nitem rack\.digital-delay 1\n/);
  assert.match(text, /\nir Sala grande\.wav\n/);
  assert.match(text, /\nmodel Captura\.nam\n/);
  const opened = presets.open(text);
  assert.deepEqual(opened.items.map((entry) => entry.gearId), items.map((entry) => entry.gearId));
  assert.equal(opened.items[4].loop[0].gearId, 'rack.digital-delay');
  assert.equal(opened.items[4].loop[0].bypassed, true);
  assert.equal(opened.items[5].fileName, 'Sala grande.wav');
  assert.equal(opened.items[6].fileName, 'Captura.nam');
  assert.deepEqual(opened.files.map((file) => [file.kind, file.name]), [['ir', 'Sala grande.wav'], ['nam', 'Captura.nam']]);
  assert.equal(opened.outputDb, -2);
  assert.throws(() => validateRig({ controls: defaultControls, items: opened.items, onError() {} }), /o preset pede Sala grande\.wav/);
});

test('o mic B do gabinete vai e volta pelo preset', () => {
  const base = presets.open(factory).items[2];
  assert.equal(base.gearId, 'cab.factory.brit-4x12');
  const items = [{ ...base, micBName: 'Ribbon.wav', values: { ...base.values, '0:blend': 0.25, '0:offset': -0.25 } }];
  const text = presets.save({ name: 'Dois mics', outputDb: 0, items, scenes: [] });
  assert.match(text, /\nir2 Ribbon\.wav\n/);
  const opened = presets.open(text);
  assert.equal(opened.items[0].micBName, 'Ribbon.wav');
  assert.equal(opened.items[0].fileName, undefined);
  assert.equal(opened.items[0].values['0:blend'], 0.25);
  assert.deepEqual(opened.files.map((file) => [file.kind, file.mic, file.name]), [['ir', 'b', 'Ribbon.wav']]);
  // Sem o arquivo, a sessão abre com um microfone; o nome segue no item.
  assert.doesNotThrow(() => validateRig({ controls: defaultControls, items: opened.items, onError() {} }));
  assert.equal(presets.save({ name: 'Dois mics', outputDb: 0, items: opened.items, scenes: [] }), text);
  assert.throws(() => validateRig({ controls: defaultControls, items: [{ ...presets.open(factory).items[1], micBName: 'x.wav' }],
    onError() {} }), /Mic B só existe em gabinetes/);
});

// Preset salvo pelo desktop com captura NAM e IR da biblioteca do usuário.
// Fica no teste: os presets pessoais de presets/ não vão para o git.
const desktopCapture = `preset Captura 200W + 4x12 421
rig amp amp.nam-file.captura-200w
rig cab cab.captura-4x12.mic-421
item amp.nam-file.captura-200w 1
item cab.captura-4x12.mic-421 1
item - 1
module NamModel 0
model models/Captura 200W.nam
param input 0
param output -9
module Cabinet 0
ir irs/Captura 4x12/Mic 421.wav
param mix 1
module Limiter 0
param threshold 0.899999976
`;

test('presets do desktop com capturas e erros explicados', () => {
  const capture = presets.open(desktopCapture);
  assert.deepEqual(capture.items.map((item) => item.gearId), ['amp.nam', 'visual.v30-4x12', 'rack.output-limiter']);
  assert.equal(capture.items[0].fileName, 'Captura 200W.nam');
  assert.equal(capture.notes.length, 2);
  assert.throws(() => presets.open('preset A\nformat 9\n'), /formato 9, mais novo que este IbiFX/);
  assert.throws(() => presets.open('preset A\nformat 2\nitem - 1\nmodule Delay 0\n'), /módulo avulso/);
  assert.throws(() => presets.open('preset A\nmodule\n'), /malformado/);
  // Um erro não deixa o conversor num estado ruim.
  assert.equal(presets.open(factory).items.length, 6);
});

test('a chave de estrutura ignora valores e percebe equipamentos e loops', () => {
  const opened = presets.open(factory);
  const key = structureKey(opened.items);
  assert.equal(structureKey(opened.items.map((item) => ({ ...item, values: {}, bypassed: !item.bypassed }))), key);
  assert.notEqual(structureKey(opened.items.slice(1)), key);
  const amp = opened.items[1];
  assert.equal(structureKey(opened.items.map((item) => item === amp ? { ...item, loop: [] } : item)), key);
  assert.notEqual(structureKey(opened.items.map((item) => item === amp
    ? { ...item, loop: [{ instanceId: 'x', gearId: 'rack.room', values: {}, bypassed: false }] } : item)), key);
  assert.equal(presetFileName('Lead / Solo: 2'), 'Lead Solo 2.ibifxpreset');
  assert.equal(presetFileName('   '), 'Preset.ibifxpreset');
});

// Modelos NAM sintéticos: um LSTM pequeno, com a contagem exata de pesos.
const lstmWeights = (hidden) => 4 * hidden * (1 + hidden) + 6 * hidden + hidden + 1;
const lstmModel = (hidden, rate, extra = {}) => ({ version: '0.7.0', architecture: 'LSTM',
  config: { num_layers: 1, input_size: 1, hidden_size: hidden },
  weights: Array.from({ length: lstmWeights(hidden) }, (_, index) => 0.1 * Math.sin(index + 1)),
  sample_rate: rate, ...extra });

test('o modelo NAM é conferido e medido antes de ligar o áudio', () => {
  const report = presets.namReport(JSON.stringify(lstmModel(4, 44100, { metadata: { name: 'Teste', loudness: -12 } })), 'teste.nam');
  assert.equal(report.core, 'LSTM');
  assert.equal(report.modelRate, 44100);
  assert.equal(report.engineRate, 48000);
  assert.equal(report.weights, lstmWeights(4));
  assert.ok(report.resampled && report.latency > 0, 'um modelo de 44,1 kHz é convertido no motor de 48 kHz');
  assert.ok(report.load > 0 && report.worstBlock >= report.load);
  assert.equal(report.loudness, -12);
  assert.ok(report.lines.some((line) => line.includes('converte de 48 kHz')), report.lines.join('\n'));

  const container = { version: '0.7.0', architecture: 'SlimmableContainer', weights: [], sample_rate: 48000,
    config: { submodels: [{ max_value: 0.5, model: lstmModel(2, 48000) }, { max_value: 1, model: lstmModel(6, 48000) }] } };
  const sized = presets.namReport(JSON.stringify(container), 'tamanhos.nam');
  assert.deepEqual(sized.sizes, [lstmWeights(2), lstmWeights(6)]);
  assert.equal(sized.resampled, false);
  assert.ok(sized.notes.some((note) => note.includes('2 tamanhos')));

  const short = lstmModel(4, 48000);
  short.weights.pop();
  assert.throws(() => presets.namReport(JSON.stringify(short), 'curto.nam'), /pesos, e a configuração LSTM pede/);
  assert.throws(() => presets.namReport('hello', 'texto.nam'), /JSON válido/);
  assert.throws(() => presets.namReport(JSON.stringify({ ...lstmModel(4, 48000), version: '9.0.0' }), 'novo.nam'), /versão 9\.0\.0/);
  // Um erro não deixa o módulo num estado ruim.
  assert.equal(presets.open(factory).items.length, 6);
});

test('o worklet converte a taxa do modelo e recusa arquivos inválidos', () => {
  const rig = (path) => ({ items: [{ instanceId: 'amp', gearId: 'amp.nam', values: {}, bypassed: false, filePath: path }],
    outputDb: 0, scenes: [] });
  core.FS.writeFile('/model-44.nam', JSON.stringify(lstmModel(4, 44100)));
  const engine = engineFor(rig('/model-44.nam'));
  assert.ok(core._ibifx_latency_samples(engine) > 0, 'a latência da conversão entra na conta do motor');
  const left = new Float32Array(core.HEAPF32.buffer, core._ibifx_buffer(engine), 128);
  let finite = true;
  for (let block = 0; block < 16; ++block) {
    left.fill(0.1);
    assert.equal(core._ibifx_process(engine, 128), 1);
    finite &&= left.every(Number.isFinite);
  }
  assert.ok(finite);
  core._ibifx_destroy(engine);

  const short = lstmModel(4, 48000);
  short.weights.pop();
  core.FS.writeFile('/model-short.nam', JSON.stringify(short));
  core.FS.writeFile('/rig.json', JSON.stringify({ ...rig('/model-short.nam'), controls: defaultControls }));
  assert.equal(core._ibifx_create(48000, 128), 0);
  assert.match(core.UTF8ToString(core._ibifx_last_error()), /pesos, e a configuração LSTM pede/);
});

test('o oversampling do equipamento chega ao motor e ao arquivo', () => {
  const rig = (oversampling) => ({ name: 'Modos', outputDb: 0, scenes: [], items: [
    { instanceId: 'drive', gearId: 'stomp.green-screamer', values: {}, bypassed: false, ...(oversampling ? { oversampling } : {}) },
    { instanceId: 'amp', gearId: 'amp.brit-800', values: {}, bypassed: false, ...(oversampling ? { oversampling } : {}) },
  ] });
  const latency = (document) => {
    const engine = engineFor(document);
    const samples = core._ibifx_latency_samples(engine);
    core._ibifx_destroy(engine);
    return samples;
  };
  // Um estágio no pedal e dois no amp, de 31 amostras cada.
  assert.equal(latency(rig()), 93);
  assert.equal(latency(rig(8)), 93);
  assert.equal(latency(rig(1)), 0);

  const text = presets.save(rig(8));
  assert.match(text, /^format 5$/m);
  assert.equal(text.match(/^oversampling 8$/gm)?.length, 3);
  assert.deepEqual(presets.open(text).items.map((item) => item.oversampling), [8, 8]);
  assert.ok(!presets.save(rig()).includes('oversampling'), 'o padrão de 4× não vai para o arquivo');
  assert.ok(!('oversampling' in presets.open(presets.save(rig(4))).items[0]));

  assert.throws(() => validateRig({ ...rig(3), controls: defaultControls }), /Oversampling deve ser 1, 2, 4 ou 8/);
  core.FS.writeFile('/rig.json', JSON.stringify({ ...rig(3), controls: defaultControls }));
  assert.equal(core._ibifx_create(48000, 128), 0);
  assert.match(core.UTF8ToString(core._ibifx_last_error()), /Oversampling deve ser 1, 2, 4 ou 8/);
});
