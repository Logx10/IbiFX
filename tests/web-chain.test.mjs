import assert from 'node:assert/strict';
import { test } from 'node:test';
import { countItems, insertRigItem, moveRigItem, maxRigItems } from '../apps/web/src/audio/rig.ts';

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

import { addLane, insertGear, insertSection, moveBy, moveToSlot, removeItem, routeError, sections } from '../apps/web/src/audio/routes.ts';
import { chainLayout, nearestSlot } from '../apps/web/src/gear/chainLayout.ts';

let serial = 0;
const make = (gearId) => ({ instanceId: `${gearId}-${++serial}`, gearId, values: {}, bypassed: false });
const gear = (instanceId) => ({ instanceId, gearId: 'stomp.clean-boost', values: {}, bypassed: false });
const ids = (items) => items.map((entry) => entry.gearId === 'stomp.clean-boost' ? entry.instanceId : entry.gearId.slice(6));

test('Split entra com um caminho mudo e o Merge, nunca dentro de outro trecho', () => {
  const chain = insertSection([gear('amp'), gear('cab')], 1, make);
  assert.deepEqual(ids(chain), ['amp', 'split', 'branch', 'merge', 'cab']);
  assert.equal(chain[2].bypassed, true);
  assert.equal(chain[1].bypassed, false);
  assert.equal(routeError(chain), null);
  for (const at of [2, 3]) assert.equal(insertSection(chain, at, make), chain);
  assert.notEqual(insertSection(chain, 4, make), chain);
  const full = Array.from({ length: maxRigItems - 2 }, (_, i) => gear(`${i}`));
  assert.equal(insertSection(full, 0, make), full);
});

test('equipamento num caminho vazio e mudo liga o caminho', () => {
  const chain = insertSection([], 0, make);
  const withAmp = insertGear(chain, gear('amp'), 1);
  assert.deepEqual(ids(withAmp), ['split', 'amp', 'branch', 'merge']);
  assert.equal(withAmp[2].bypassed, true, 'o caminho A não muda o B');
  const second = insertGear(withAmp, gear('cab'), 3);
  assert.deepEqual(ids(second), ['split', 'amp', 'branch', 'cab', 'merge']);
  assert.equal(second[2].bypassed, false);
  assert.equal(insertGear(second, make('route.split'), 0), second);
});

test('no máximo três caminhos, cada novo começa mudo antes do Merge', () => {
  let chain = insertSection([gear('amp')], 1, make);
  chain = addLane(chain, chain[1].instanceId, make);
  assert.deepEqual(ids(chain), ['amp', 'split', 'branch', 'branch', 'merge']);
  assert.equal(chain[3].bypassed, true);
  assert.equal(addLane(chain, chain[4].instanceId, make), chain);
  assert.equal(addLane(chain, 'amp', make), chain);
});

test('remover Split leva o trecho, remover Caminho leva a via e o Merge fica', () => {
  const chain = [gear('in'), make('route.split'), gear('a'), make('route.branch'), gear('b1'), gear('b2'),
    make('route.branch'), gear('c'), make('route.merge'), gear('out')];
  assert.deepEqual(ids(removeItem(chain, chain[3].instanceId)), ['in', 'split', 'a', 'branch', 'c', 'merge', 'out']);
  assert.deepEqual(ids(removeItem(chain, chain[1].instanceId)), ['in', 'out']);
  assert.equal(removeItem(chain, chain[8].instanceId), chain);
  assert.deepEqual(ids(removeItem(chain, 'b1')), ['in', 'split', 'a', 'branch', 'b2', 'branch', 'c', 'merge', 'out']);
});

test('mover cruza caminhos, mas marcadores e estruturas inválidas ficam como estão', () => {
  const chain = [gear('in'), make('route.split'), gear('a'), make('route.branch'), gear('b'), make('route.merge')];
  assert.deepEqual(ids(moveBy(chain, 'a', 1)), ['in', 'split', 'branch', 'a', 'b', 'merge']);
  assert.deepEqual(ids(moveBy(chain, 'in', 1)), ['split', 'in', 'a', 'branch', 'b', 'merge']);
  assert.deepEqual(ids(moveToSlot(chain, 'b', 6)), ['in', 'split', 'a', 'branch', 'merge', 'b']);
  assert.equal(moveToSlot(chain, chain[1].instanceId, 0), chain);
  assert.equal(moveToSlot(chain, chain[5].instanceId, 1), chain);
  assert.equal(moveBy(chain, 'in', -1), chain);
  // Esvaziar o caminho B e voltar com outro equipamento liga o caminho de novo.
  const muted = chain.map((entry, i) => i === 3 ? { ...entry, bypassed: true } : entry);
  assert.equal(moveToSlot(muted, 'b', 6)[3].bypassed, true);
  assert.equal(moveToSlot(moveToSlot(muted, 'b', 6), 'in', 4)[2].bypassed, false);
});

test('layout empilha caminhos e cada ponto de inserção volta ao seu índice', () => {
  const chain = [gear('in'), make('route.split'), gear('a'), make('route.branch'), gear('b1'), gear('b2'),
    make('route.merge'), gear('out')];
  const layout = chainLayout(chain);
  const at = Object.fromEntries(layout.placed.map((entry) => [entry.id, entry]));
  assert.equal(layout.rows, 2);
  assert.equal(at.a.y, at[chain[1].instanceId].y);
  assert.ok(at.b1.y > at.a.y);
  assert.equal(at[chain[6].instanceId].y, at.in.y);
  assert.ok(at[chain[6].instanceId].x > at.b2.x);
  const edge = (from, to) => layout.edges.some(([a, b]) => a === from && b === to);
  assert.ok(edge(chain[1].instanceId, chain[3].instanceId));
  assert.ok(edge('a', chain[6].instanceId) && edge('b2', chain[6].instanceId));
  assert.ok(edge('input', 'in') && edge('out', 'output'));
  for (const slot of layout.slots) assert.deepEqual(nearestSlot(layout, slot), { index: slot.index });
  assert.deepEqual([...new Set(layout.slots.map((slot) => slot.index))].sort((x, y) => x - y),
    Array.from({ length: chain.length + 1 }, (_, i) => i));
  assert.equal(sections(chain).length, 1);
});

// Loop de efeitos: amps com loop e efeitos permitidos vêm da receita do motor.
const rules = { hasLoop: (id) => id.startsWith('amp.'), loopable: (id) => id.startsWith('stomp.') };
const amp = (instanceId, loop) => ({ instanceId, gearId: 'amp.brit-800', values: {}, bypassed: false, ...(loop ? { loop } : {}) });
const pedal = (instanceId) => ({ instanceId, gearId: 'stomp.delay', values: {}, bypassed: false });
const cab = (instanceId) => ({ instanceId, gearId: 'cab.brit', values: {}, bypassed: false });
const shape = (items) => items.map((entry) => entry.loop ? `${entry.instanceId}[${entry.loop.map((x) => x.instanceId)}]` : entry.instanceId);

test('loop aceita só efeitos permitidos num amp com loop e conta no limite', () => {
  const chain = [pedal('drive'), amp('amp'), cab('cab')];
  const one = insertGear(chain, pedal('dly'), { index: 0, loop: 'amp' }, rules);
  assert.deepEqual(shape(one), ['drive', 'amp[dly]', 'cab']);
  assert.deepEqual(shape(insertGear(one, pedal('chorus'), { index: 0, loop: 'amp' }, rules)), ['drive', 'amp[chorus,dly]', 'cab']);
  assert.equal(insertGear(one, cab('cab2'), { index: 0, loop: 'amp' }, rules), one);
  assert.equal(insertGear(one, pedal('x'), { index: 0, loop: 'cab' }, rules), one);
  assert.equal(insertGear(one, pedal('x'), { index: 0, loop: 'amp' }), one, 'sem regras não há loop');
  assert.equal(insertGear(one, pedal('dly'), 0, rules), one, 'ID repetido dentro do loop');
  const full = Array.from({ length: maxRigItems - 3 }, (_, i) => pedal(`p${i}`))
    .reduce((rig, entry) => insertGear(rig, entry, rig.length), one);
  assert.equal(countItems(full), maxRigItems);
  assert.equal(insertGear(full, pedal('extra'), { index: 0, loop: 'amp' }, rules), full);
  assert.equal(insertSection([amp('a', [pedal('l1'), pedal('l2')])].concat(Array.from({ length: 11 }, (_, i) => pedal(`q${i}`))), 1, make).length, 12);
});

test('mover entra e sai do loop, anda dentro dele e o amp leva o loop junto', () => {
  const chain = [pedal('drive'), amp('amp', [pedal('dly'), pedal('rev')]), cab('cab')];
  assert.deepEqual(shape(moveToSlot(chain, 'drive', { index: 1, loop: 'amp' }, rules)), ['amp[dly,drive,rev]', 'cab']);
  assert.deepEqual(shape(moveToSlot(chain, 'rev', { index: 2 }, rules)), ['drive', 'amp[dly]', 'rev', 'cab']);
  assert.deepEqual(shape(moveToSlot(chain, 'dly', { index: 2, loop: 'amp' }, rules)), ['drive', 'amp[rev,dly]', 'cab']);
  assert.equal(moveToSlot(chain, 'dly', { index: 1, loop: 'amp' }, rules), chain);
  assert.equal(moveToSlot(chain, 'dly', { index: 9, loop: 'amp' }, rules), chain);
  assert.equal(moveToSlot(chain, 'cab', { index: 0, loop: 'amp' }, rules), chain);
  assert.equal(moveToSlot(chain, 'amp', { index: 0, loop: 'amp' }, rules), chain, 'amp não entra no próprio loop');
  assert.deepEqual(shape(moveToSlot(chain, 'amp', 3, rules)), ['drive', 'cab', 'amp[dly,rev]']);
  assert.deepEqual(shape(moveBy(chain, 'dly', 1, rules)), ['drive', 'amp[rev,dly]', 'cab']);
  assert.equal(moveBy(chain, 'dly', -1, rules), chain, 'a seta não sai do loop');
  assert.equal(moveBy(chain, 'rev', 1, rules), chain);
  assert.deepEqual(shape(moveBy(chain, 'amp', -1, rules)), ['amp[dly,rev]', 'drive', 'cab']);
  assert.deepEqual(shape(removeItem(chain, 'dly')), ['drive', 'amp[rev]', 'cab']);
  assert.deepEqual(shape(removeItem(chain, 'amp')), ['drive', 'cab']);
  const split = insertSection(chain, 3, make);
  const lane = split.findIndex((entry) => entry.gearId === 'route.branch');
  const intoLane = moveToSlot(split, 'rev', { index: lane + 1 }, rules);
  assert.deepEqual(shape(intoLane).slice(0, 3), ['drive', 'amp[dly]', 'cab']);
  assert.equal(intoLane[lane + 1].instanceId, 'rev');
  assert.equal(intoLane[lane].bypassed, false, 'o caminho mudo acorda');
  assert.equal(routeError(intoLane), null);
});

test('layout desenha o loop na linha do amp, com potência e pontos de inserção próprios', () => {
  const empty = chainLayout([amp('amp'), cab('cab')], rules.hasLoop);
  const tab = empty.placed.find((entry) => entry.kind === 'tab');
  assert.equal(tab.loopOf, 'amp');
  assert.deepEqual(nearestSlot(empty, { x: tab.x, y: tab.y - 20 }), { index: 0, loop: 'amp' });
  assert.deepEqual(nearestSlot(empty, { x: tab.x, y: tab.y - 20 }, false), { index: 0 }, 'gabinete cai na cadeia principal');
  assert.equal(empty.frames.length, 0);

  const chain = [pedal('drive'), amp('amp', [pedal('dly'), pedal('rev')]), cab('cab')];
  const layout = chainLayout(chain, rules.hasLoop);
  const at = Object.fromEntries(layout.placed.map((entry) => [entry.id, entry]));
  assert.equal(at.dly.y, at.amp.y);
  assert.ok(at.amp.x < at.dly.x && at.dly.x < at.rev.x && at.rev.x < at['amp#retorno'].x && at['amp#retorno'].x < at.cab.x);
  assert.equal(at.dly.label, '2.1');
  assert.equal(at['amp#retorno'].kind, 'return');
  const edge = (from, to) => layout.edges.some(([a, b]) => a === from && b === to);
  assert.ok(edge('drive', 'amp') && edge('amp', 'dly') && edge('dly', 'rev') && edge('rev', 'amp#retorno') && edge('amp#retorno', 'cab'));
  assert.equal(layout.frames.length, 1);
  for (const slot of layout.slots)
    assert.deepEqual(nearestSlot(layout, slot), slot.loop ? { index: slot.index, loop: slot.loop } : { index: slot.index });
  assert.deepEqual(layout.slots.filter((slot) => slot.loop).map((slot) => slot.index), [0, 1, 2]);
  assert.deepEqual(layout.slots.filter((slot) => !slot.loop).map((slot) => slot.index), [0, 1, 2, 3]);
  assert.equal(locationOf(chain, 'rev'), '02.2 · Loop');
  assert.equal(locationOf(chain, 'cab'), '03 · Em série');
});

import { copyForRig, dragValue, locationInRig, locationOf, matchesModel, pageFor } from '../apps/web/src/gear/workspace.ts';

test('busca combina nome, categoria e família sem exigir acentos ou o símbolo ×', () => {
  const pedal = { id: 'rodent', name: 'Black Rodent', category: 'Pedais', family: 'Distorção' };
  assert.ok(matchesModel(pedal, ' DISTORCAO  rodent pedais '));
  assert.ok(matchesModel(pedal, ''));
  assert.equal(matchesModel(pedal, 'rodent delay'), false);
  assert.ok(matchesModel({ ...pedal, name: 'Brit 4×12', category: 'Gabinetes' }, '4x12 BRIT'));
  assert.ok(matchesModel({ ...pedal, family: 'Pré-amplificador' }, 'pre amplificador'));
});

test('página segue a seleção e o tamanho da biblioteca até a navegação manual', () => {
  const models = Array.from({ length: 12 }, (_, index) => ({ id: String(index) }));
  assert.equal(pageFor(models, '8', 4, null), 2);
  assert.equal(pageFor(models, '8', 6, null), 1);
  assert.equal(pageFor(models, '8', 6, 0), 0);
  assert.equal(pageFor(models, '8', 6, 7), 1);
  assert.equal(pageFor(models, 'fora', 4, null), 0);
  assert.equal(pageFor([], 'fora', 4, 1), 0);
});

test('pedais iguais são identificados pela posição e pelo caminho de cada ocorrência', () => {
  const chain = [gear('in'), make('route.split'), gear('a'), make('route.branch'), gear('b'), make('route.merge'), gear('out')];
  assert.equal(locationInRig(chain, -1), 'Prévia');
  assert.equal(locationInRig(chain, 0), '01 · Em série');
  assert.equal(locationInRig(chain, 2), '03 · Caminho A');
  assert.equal(locationInRig(chain, 4), '05 · Caminho B');
  assert.equal(locationInRig(chain, 6), '07 · Em série');
  const two = insertGear(insertSection(chain, chain.length, make), gear('c'), 8);
  assert.equal(locationInRig(two, 4), '05 · Caminho 1B');
  assert.equal(locationInRig(two, 8), '09 · Caminho 2A');
});

test('arraste relativo preserva o valor ao tocar, com ajuste fino e limites', () => {
  assert.equal(dragValue(0.35, 0, 1, 0, false), 0.35);
  const coarse = dragValue(0.35, 0, 1, 40, false);
  assert.equal(coarse, 0.6);
  assert.equal(dragValue(coarse, 0, 1, 40, true), 0.625);
  assert.equal(dragValue(0, -12, 12, -900, false), -12);
  assert.equal(dragValue(10, -12, 12, 900, false), 12);
});

test('inserir prévia e duplicar preservam os ajustes da origem com edições independentes', () => {
  const draft = item('preview');
  const first = copyForRig(draft);
  first.values['0:input'] = 7;
  first.bypassed = true;
  const second = copyForRig(first);
  assert.notEqual(first.instanceId, draft.instanceId);
  assert.notEqual(second.instanceId, first.instanceId);
  assert.equal(second.values['0:input'], 7);
  assert.equal(second.bypassed, true);
  assert.equal(second.file, draft.file);
  second.values['0:input'] = 1;
  second.bypassed = false;
  assert.equal(first.values['0:input'], 7);
  assert.equal(first.bypassed, true);
  assert.equal(draft.values['0:input'], 3);
  assert.equal(draft.bypassed, false);
});

// Amp e caixa fixos, roteamentos prontos e troca de modelo no lugar.
import { addRoutedLane, canDrag, removeFromRig, replaceGear, replaceTargets, routingOf, setRouting } from '../apps/web/src/audio/routing.ts';

const rigRules = {
  hasLoop: (id) => id.startsWith('amp.'), loopable: (id) => id.startsWith('stomp.'),
  kindOf: (id) => id.startsWith('amp.') ? 'amp' : id.startsWith('cab.') ? 'cab' : 'other',
  cabFor: (id) => id === 'amp.clean' ? 'cab.open' : id.startsWith('amp.') ? 'cab.closed' : undefined,
};
const unit = (instanceId, gearId, extra = {}) => ({ instanceId, gearId, values: { '0:gain': 0.7 }, bypassed: false, ...extra });
const basic = () => [unit('drive', 'stomp.drive'), unit('amp', 'amp.lead'), unit('cab', 'cab.closed'), unit('rev', 'stomp.rev')];
const kinds = (items) => items.map((entry) => entry.gearId.startsWith('route.') ? entry.gearId.slice(6) : entry.gearId.split('.')[1]);

test('roteamentos prontos: dois amps, duas caixas e duas cadeias, com cópias do amp e da caixa', () => {
  const single = basic();
  assert.equal(routingOf(single, rigRules), 'single');
  const amps = setRouting(single, 'amps', rigRules, make);
  assert.deepEqual(kinds(amps), ['drive', 'split', 'lead', 'closed', 'branch', 'lead', 'closed', 'merge', 'rev']);
  assert.equal(routingOf(amps, rigRules), 'amps');
  assert.equal(amps[4].bypassed, false, 'o caminho B já toca');
  assert.notEqual(amps[5].instanceId, 'amp');
  assert.deepEqual(amps[5].values, { '0:gain': 0.7 }, 'a cópia leva os ajustes');
  assert.equal(routeError(amps), null);

  const full = setRouting(amps, 'full', rigRules, make);
  assert.deepEqual(kinds(full), ['split', 'drive', 'lead', 'closed', 'branch', 'lead', 'closed', 'merge', 'rev']);
  assert.equal(routingOf(full, rigRules), 'full');
  assert.equal(full[5], amps[5], 'trocar entre os dois mantém o caminho B');
  assert.deepEqual(setRouting(full, 'amps', rigRules, make), amps);

  const cabs = setRouting(amps, 'cabs', rigRules, make);
  assert.deepEqual(kinds(cabs), ['drive', 'lead', 'split', 'closed', 'branch', 'closed', 'merge', 'rev']);
  assert.equal(routingOf(cabs, rigRules), 'cabs');
  assert.deepEqual(setRouting(cabs, 'single', rigRules, make), single);
  assert.equal(setRouting(single, 'single', rigRules, make), single);

  const pedals = [unit('drive', 'stomp.drive')];
  for (const mode of ['amps', 'cabs', 'full']) assert.equal(setRouting(pedals, mode, rigRules, make), pedals, 'sem amp não há divisão');
  assert.equal(routingOf([gear('a'), make('route.split'), gear('b'), make('route.branch'), make('route.merge')], rigRules), 'custom');
});

test('amp e caixa são fixos: não se arrastam nem saem de um caminho, e um caminho novo repete os dois', () => {
  const amps = setRouting(basic(), 'amps', rigRules, make);
  assert.equal(canDrag(amps, 'amp', rigRules), false);
  assert.equal(canDrag(amps, 'cab', rigRules), false);
  assert.equal(canDrag(amps, 'drive', rigRules), true);
  assert.equal(canDrag(amps, amps[1].instanceId, rigRules), false, 'marcador');
  assert.equal(removeFromRig(amps, 'amp', rigRules), amps);
  assert.equal(removeFromRig(amps, amps[6].instanceId, rigRules), amps);
  assert.deepEqual(kinds(removeFromRig(amps, 'drive', rigRules)), kinds(amps).slice(1));
  assert.deepEqual(removeFromRig(amps, amps[4].instanceId, rigRules), basic(), 'tirar o caminho B volta a uma linha');
  assert.deepEqual(removeFromRig(amps, amps[1].instanceId, rigRules), basic(), 'tirar o Split fica com o caminho A');
  assert.deepEqual(kinds(removeFromRig(basic(), 'amp', rigRules)), ['drive', 'closed', 'rev'], 'na linha única o amp pode sair');
  const cabs = setRouting(basic(), 'cabs', rigRules, make);
  assert.equal(removeFromRig(cabs, 'amp', rigRules), cabs, 'o amp que alimenta as caixas fica');

  const three = addRoutedLane(amps, amps[1].instanceId, rigRules, make);
  assert.deepEqual(kinds(three), ['drive', 'split', 'lead', 'closed', 'branch', 'lead', 'closed', 'branch', 'lead', 'closed', 'merge', 'rev']);
  assert.equal(routingOf(three, rigRules), 'amps');
  assert.equal(addRoutedLane(three, three[1].instanceId, rigRules, make), three, 'no máximo três caminhos');
  assert.deepEqual(kinds(addRoutedLane(cabs, cabs[2].instanceId, rigRules, make)).slice(2, 8), ['split', 'closed', 'branch', 'closed', 'branch', 'closed']);
});

test('trocar o modelo no lugar: a caixa do par acompanha o amp e o loop segue quando dá', () => {
  const rig = [unit('drive', 'stomp.drive'), unit('amp', 'amp.lead', { loop: [unit('dly', 'stomp.dly')] }), unit('cab', 'cab.closed')];
  const clean = replaceGear(rig, 'amp', 'amp.clean', rigRules, make);
  assert.deepEqual(kinds(clean.items), ['drive', 'clean', 'open']);
  assert.equal(clean.items[1].instanceId, clean.id);
  assert.deepEqual(clean.items[1].loop.map((entry) => entry.instanceId), ['dly']);
  const custom = rig.map((entry) => entry.instanceId === 'cab' ? unit('cab', 'cab.v30') : entry);
  assert.deepEqual(kinds(replaceGear(custom, 'amp', 'amp.clean', rigRules, make).items), ['drive', 'clean', 'v30'], 'caixa escolhida à mão fica');
  const noLoop = replaceGear(rig, 'amp', 'nam.model', { ...rigRules, kindOf: (id) => id === 'nam.model' ? 'amp' : rigRules.kindOf(id) }, make);
  assert.deepEqual(noLoop.items.map((entry) => entry.instanceId).slice(2), ['dly', 'cab'], 'sem loop, os efeitos ficam depois do amp');
  assert.equal(replaceGear(rig, 'dly', 'stomp.chorus', rigRules, make).items[1].loop[0].gearId, 'stomp.chorus');
  assert.equal(replaceGear(rig, 'dly', 'cab.open', rigRules, make).items, rig, 'o loop só aceita efeitos');
  assert.equal(replaceGear(rig, 'amp', 'amp.lead', rigRules, make).items, rig);
  assert.deepEqual(replaceTargets(rig, 'amp.clean', rigRules).map((entry) => entry.instanceId), ['amp']);
  assert.deepEqual(replaceTargets(rig, 'stomp.chorus', rigRules), []);
});
