import assert from 'node:assert/strict';
import { test } from 'node:test';
import { insertRigItem, moveRigItem, maxRigItems } from '../apps/web/src/audio/rig.ts';

const item = (instanceId) => ({ instanceId, gearId: 'amp.nam', values: { '0:input': 3 }, bypassed: false,
  file: new File([instanceId], `${instanceId}.nam`) });

test('inserir entre dois modelos preserva a identidade de cada ocorrência', () => {
  const a = item('a'), b = item('b'), inserted = item('new');
  const original = [a, b];
  const next = insertRigItem(original, inserted, 1);
  assert.deepEqual(next.map((entry) => entry.instanceId), ['a', 'new', 'b']);
  assert.deepEqual(original, [a, b]);
  assert.equal(next[2], b);
});

test('arrastar a mesma receita para outra posição preserva arquivo, knobs e bypass', () => {
  const a = item('a'), b = item('b'), c = item('c');
  b.bypassed = true;
  const moved = moveRigItem([a, b, c], 'b', 0);
  assert.deepEqual(moved.map((entry) => entry.instanceId), ['b', 'a', 'c']);
  assert.equal(moved[0], b);
  assert.equal(moved[0].file.name, 'b.nam');
  assert.equal(moved[0].values['0:input'], 3);
  assert.equal(moved[0].bypassed, true);
  assert.deepEqual(moveRigItem(moved, 'b', 99).map((entry) => entry.instanceId), ['a', 'c', 'b']);
});

test('limites e IDs repetidos não criam equipamento duplicado por acidente', () => {
  const a = item('a');
  assert.deepEqual(insertRigItem([a], a, 0), [a]);
  const full = Array.from({ length: maxRigItems }, (_, i) => item(`${i}`));
  assert.equal(insertRigItem(full, item('extra'), 0), full);
  assert.equal(moveRigItem(full, 'unknown', 0), full);
});
