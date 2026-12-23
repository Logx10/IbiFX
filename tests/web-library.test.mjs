// Navegador de presets e leitura das cenas de volta para a tela: só lógica,
// sem DOM. Os presets de fábrica de verdade passam pelo mesmo leitor.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { readdir, readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';

import { describePreset, loadFavorites, loadRecent, matchesPreset, maxRecent, rememberPreset, toggleFavorite }
  from '../apps/web/src/audio/presetLibrary.ts';
import { withEngineState } from '../apps/web/src/audio/rig.ts';

const gear = {
  'amp.american-clean': { name: 'American Clean', family: 'Clean', category: 'Amplificadores' },
  'amp.brit-800': { name: 'Brit 800', family: 'High gain', category: 'Amplificadores' },
  'cab.factory.brit-4x12': { name: 'Brit 4x12', family: 'Caixa', category: 'Gabinetes' },
  'stomp.green-screamer': { name: 'Green Screamer', family: 'Overdrive', category: 'Pedais' },
  'stomp.orange-turbo': { name: 'Orange Turbo', family: 'Distorção', category: 'Pedais' },
};
const lookup = (id) => gear[id];

function memoryStore() {
  const data = new Map();
  return { getItem: (key) => data.get(key) ?? null, setItem: (key, value) => data.set(key, String(value)), data };
}

test('o leitor de preset acha amp, equipamentos, cenas e timbre sem montar o rig', () => {
  const text = 'preset Lead\nitem stomp.green-screamer 4\nitem amp.brit-800 4\nitem cab.factory.brit-4x12 1\n'
    + 'scene 0 1 4 0 -3 "Base"\nendScene\nscene 1 2 4 1 -2 "Solo alto"\nendScene\n';
  assert.deepEqual(describePreset('Reflective Lead', text, lookup),
    { amp: 'Brit 800', items: 3, scenes: ['Base', 'Solo alto'], characters: ['High gain', 'Solo'] });
  // O nome vale mais que o amp: "Clean" num amp de high gain também é limpo.
  assert.deepEqual(describePreset('Clean Brit', 'item amp.brit-800 4\n', lookup).characters, ['Limpo', 'High gain']);
  assert.deepEqual(describePreset('Vazio', '', lookup), { amp: null, items: 0, scenes: [], characters: [] });
  // Pedal de drive ligado num amp limpo muda o timbre; em bypass, não.
  const rig = (turbo) => 'item stomp.orange-turbo 1\nitem amp.american-clean 4\n'
    + `module OrangeTurbo ${turbo ? 0 : 1}\nmodule BlackfacePreamp 0\nmodule Gain 0\nmodule PowerAmp 0\nmodule Gain 0\n`;
  assert.deepEqual(describePreset('Grunge', rig(true), lookup).characters, ['High gain']);
  assert.deepEqual(describePreset('Grunge', rig(false), lookup).characters, ['Limpo']);
  assert.deepEqual(describePreset('Blues', 'item stomp.green-screamer 4\nitem amp.american-clean 4\n', lookup).characters, ['Crunch']);
});

test('a busca junta nome, amp, cena e timbre, com todas as palavras', () => {
  const entry = { id: 'f:1', source: 'factory', name: 'Quatro Cenas', text: '' };
  const info = { amp: 'American Clean', items: 6, scenes: ['Clean', 'Crunch'], characters: ['Limpo'] };
  assert.ok(matchesPreset(entry, info, '', null));
  assert.ok(matchesPreset(entry, info, 'american crunch', null));
  assert.ok(matchesPreset(entry, info, '  QUATRO  ', 'Limpo'));
  assert.equal(matchesPreset(entry, info, 'brit', null), false);
  assert.equal(matchesPreset(entry, info, '', 'Solo'), false);
});

test('favoritos e recentes ficam guardados e aguentam lixo no armazenamento', () => {
  const store = memoryStore();
  assert.deepEqual(toggleFavorite('f:a', store), ['f:a']);
  assert.deepEqual(toggleFavorite('r:b', store), ['f:a', 'r:b']);
  assert.deepEqual(toggleFavorite('f:a', store), ['r:b']);
  assert.deepEqual(loadFavorites(store), ['r:b']);
  store.data.set('ibifx.presetFavorites', '{quebrado');
  assert.deepEqual(loadFavorites(store), []);
  assert.deepEqual(loadFavorites(null), []);

  rememberPreset('A', 'preset A\n', store);
  rememberPreset('B', 'preset B\n', store);
  // Reabrir A o traz para o topo sem duplicar.
  const recent = rememberPreset('A', 'preset A v2\n', store);
  assert.deepEqual(recent.map((entry) => [entry.id, entry.text]), [['r:A', 'preset A v2\n'], ['r:B', 'preset B\n']]);
  for (let i = 0; i < maxRecent + 5; i++) rememberPreset(`P${i}`, 'x', store);
  assert.equal(loadRecent(store).length, maxRecent);
  store.data.set('ibifx.recentPresets', JSON.stringify([{ name: 1 }, { name: 'ok', text: 't' }, null]));
  assert.deepEqual(loadRecent(store).map((entry) => entry.name), ['ok']);
});

test('os presets de fábrica abrem no navegador com amp e timbre', async () => {
  const folder = new URL('../presets/factory/', import.meta.url);
  const files = (await readdir(folder)).filter((file) => file.endsWith('.ibifxpreset'));
  assert.ok(files.length >= 7);
  for (const file of files) {
    const text = await readFile(new URL(file, folder), 'utf8');
    const name = /^preset (.*)$/m.exec(text)[1];
    const info = describePreset(name, text, (id) => id.startsWith('amp.') ? { name: id, family: '', category: 'Amplificadores' } : undefined);
    assert.ok(info.amp, `${file} sem amp`);
    assert.ok(info.items > 1, file);
  }
  const quatro = await readFile(fileURLToPath(new URL('08-quatro-cenas.ibifxpreset', folder)), 'utf8');
  assert.deepEqual(describePreset('Quatro Cenas', quatro, () => undefined).scenes, ['Clean', 'Crunch', 'High Gain', 'Solo']);
});

test('depois de uma cena, a tela copia valores e bypass do motor e mantém o resto', () => {
  const file = { name: 'x.nam' };
  const items = [
    { instanceId: 'od', gearId: 'stomp.x', values: { '0:drive': 0.5, '0:level': 1 }, bypassed: true },
    { instanceId: 'amp', gearId: 'amp.brit-800', values: { '2:drive': 1 }, bypassed: false, file,
      loop: [{ instanceId: 'dly', gearId: 'rack.digital-delay', values: { '0:mix': 0.2 }, bypassed: false }] },
  ];
  const next = withEngineState(items, [
    { instanceId: 'od', values: { '0:drive': 0.8 }, bypassed: false },
    { instanceId: 'amp', values: { '2:drive': 1 }, bypassed: false },
    { instanceId: 'dly', values: { '0:mix': 0.2 }, bypassed: true },
  ]);
  assert.deepEqual(next[0].values, { '0:drive': 0.8, '0:level': 1 });
  assert.equal(next[0].bypassed, false);
  assert.equal(next[1].file, file, 'o arquivo do amp continua');
  assert.equal(next[1].loop[0].bypassed, true);
  // Sem mudança, a mesma lista volta: nada redesenha à toa.
  assert.equal(withEngineState(next, [{ instanceId: 'od', values: { '0:drive': 0.8 }, bypassed: false }]), next);
});

test('o catálogo do motor diz categoria e família de cada efeito, inclusive os sem arte', async () => {
  const catalog = JSON.parse(await readFile(new URL('../apps/web/public/audio/gear-catalog.json', import.meta.url), 'utf8'));
  for (const model of catalog.filter((entry) => !entry.id.startsWith('route.'))) {
    assert.ok(['Stomp', 'Amp', 'Cabinet', 'Rack', 'EQ'].includes(model.category), `${model.id}: ${model.category}`);
    // Gabinetes guardam o microfone, não uma família.
    if (model.category !== 'Cabinet') assert.ok(model.family, `${model.id} sem família`);
  }
  const transpose = catalog.find((entry) => entry.id === 'stomp.transpose');
  assert.deepEqual(transpose.controls.map((control) => [control.key, control.min, control.max, control.value]),
    [['0:semitones', -12, 12, -1], ['0:mix', 0, 1, 1]]);
  assert.equal(transpose.family, 'Pitch');
  assert.equal(catalog.find((entry) => entry.id === 'stomp.octave-down').controls[0].value, -12);
});
