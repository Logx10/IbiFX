// Contas do desenho da faixa na aba Prática.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { practiceAction } from '../apps/web/src/audio/practiceKeys.ts';

import { clampView, columnPeaks, dragRange, followView, snapToBeat, visibleBeats, zoomView, trimPiece } from '../apps/web/src/audio/waveView.ts';

const grid = { bpm: 120, first: 0.25 };
const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-9, `${a} ≠ ${b}`);

test('o zoom mantém o ponto do mouse e respeita as pontas da faixa', () => {
  const view = zoomView({ start: 0, end: 100 }, 0.5, 40, 100);
  near(view.end - view.start, 50);
  near((40 - view.start) / 50, 0.4);
  assert.deepEqual(zoomView(view, 100, 40, 100), { start: 0, end: 100 });
  near(zoomView(view, 1e-6, 40, 100).end - zoomView(view, 1e-6, 40, 100).start, 1);
  assert.deepEqual(clampView({ start: 90, end: 120 }, 100), { start: 70, end: 100 });
  // Uma faixa menor que o zoom mínimo aparece inteira.
  assert.deepEqual(zoomView({ start: 0, end: 0.4 }, 0.5, 0.2, 0.4), { start: 0, end: 0.4 });
});

test('a tela vira a página quando o cursor sai dela', () => {
  const view = { start: 10, end: 20 };
  assert.equal(followView(view, 15, 100), view);
  assert.deepEqual(followView(view, 20.5, 100), { start: 20.5, end: 30.5 });
  assert.deepEqual(followView(view, 2, 100), { start: 2, end: 12 });
  assert.deepEqual(followView(view, 97, 100), { start: 90, end: 100 });
});

test('cada coluna mostra o maior pico do pedaço dela', () => {
  const peaks = [0, 51, 0, 255, 0, 0, 102, 0];
  assert.deepEqual(columnPeaks(peaks, { start: 0, end: 8 }, 8, 4), [0.2, 1, 0, 0.4]);
  assert.deepEqual(columnPeaks(peaks, { start: 2, end: 4 }, 8, 4), [0, 0, 1, 1]);
  assert.equal(columnPeaks(peaks, { start: 0, end: 8 }, 8, 1000).length, 1000);
  assert.deepEqual(columnPeaks([], { start: 0, end: 8 }, 8, 4), []);
});

test('o trecho arrastado prende nas batidas e aceita qualquer direção', () => {
  near(snapToBeat(1.3, grid, 60), 1.25);
  near(snapToBeat(0.01, grid, 60), 0.25);
  near(snapToBeat(59.99, grid, 60), 59.75);
  near(snapToBeat(1.3, null, 60), 1.3);
  assert.deepEqual(dragRange(5.2, 1.3, grid, 60), { start: 1.25, end: 5.25 });
  assert.equal(dragRange(1.2, 1.3, grid, 60), null);
  assert.equal(dragRange(1.2, 1.25, null, 60), null);
});

test('as linhas de batida aparecem só quando cabem', () => {
  const close = visibleBeats(grid, { start: 0, end: 5 }, 1000);
  assert.equal(close.length, 10);
  assert.deepEqual(close.filter((beat) => beat.bar).map((beat) => beat.at), [0.25, 2.25, 4.25]);
  assert.ok(visibleBeats(grid, { start: 0, end: 100 }, 1000).every((beat) => beat.bar));
  assert.deepEqual(visibleBeats(grid, { start: 0, end: 3600 }, 1000), []);
  assert.deepEqual(visibleBeats(null, { start: 0, end: 5 }, 1000), []);
});

test('a borda do pedaço não passa da outra nem do que foi gravado', () => {
  const piece = { from: 9, to: 21, start: 10, end: 20 };
  assert.deepEqual(trimPiece(piece, 'start', 12), { start: 12, end: 20 });
  assert.deepEqual(trimPiece(piece, 'start', 2), { start: 9, end: 20 });
  assert.deepEqual(trimPiece(piece, 'start', 30), { start: 19.98, end: 20 });
  assert.deepEqual(trimPiece(piece, 'end', 30), { start: 10, end: 21 });
  assert.deepEqual(trimPiece(piece, 'end', 3), { start: 10, end: 10.02 });
});

test('as teclas da Prática seguem o costume e não roubam as do sistema', () => {
  const press = (key, held = {}) => practiceAction({ key, metaKey: false, ctrlKey: false, altKey: false, shiftKey: false, ...held });
  assert.equal(press('c'), 'split');
  assert.equal(press('C'), 'split');
  assert.equal(press(' '), 'play');
  assert.equal(press('Backspace'), 'erase');
  assert.equal(press('ArrowRight', { shiftKey: true }), 'barForward');
  assert.equal(press('z', { metaKey: true }), 'undo');
  assert.equal(press('Z', { ctrlKey: true, shiftKey: true }), 'redo');
  assert.equal(press('c', { metaKey: true }), null, 'copiar continua do sistema');
  assert.equal(press('r', { metaKey: true }), null);
  assert.equal(press('1'), null, 'os números continuam das cenas');
  assert.equal(press('constructor'), null);
});
