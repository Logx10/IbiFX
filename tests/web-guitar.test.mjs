// A guitarra gravada por cima da música, no motor nativo sem dispositivo: o
// áudio anda por pedidos "render", então cada posição é conhecida.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { mkdtemp, readdir, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

import { defaultControls } from '../apps/web/src/audio/contract.ts';
import { openNativeBridge } from '../apps/engine/stdio.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const native = process.env.IBIFX_NATIVE_ENGINE;
const rate = 48000;

function wavOf(samples) {
  const bytes = Buffer.alloc(44 + samples.length * 2);
  bytes.write('RIFF', 0); bytes.writeUInt32LE(36 + samples.length * 2, 4); bytes.write('WAVEfmt ', 8);
  bytes.writeUInt32LE(16, 16); bytes.writeUInt16LE(1, 20); bytes.writeUInt16LE(1, 22);
  bytes.writeUInt32LE(rate, 24); bytes.writeUInt32LE(rate * 2, 28); bytes.writeUInt16LE(2, 32); bytes.writeUInt16LE(16, 34);
  bytes.write('data', 36); bytes.writeUInt32LE(samples.length * 2, 40);
  samples.forEach((sample, i) => bytes.writeInt16LE(Math.round(sample * 32767), 44 + 2 * i));
  return bytes;
}

// Um .wav de 24 bits como o motor grava; devolve os canais.
function readWav24(bytes) {
  assert.equal(bytes.readUInt16LE(34), 24);
  const channels = bytes.readUInt16LE(22), frames = (bytes.length - 44) / (3 * channels);
  return Array.from({ length: channels }, (_, channel) =>
    Float32Array.from({ length: frames }, (_, i) => bytes.readIntLE(44 + 3 * (i * channels + channel), 3) / 8388607));
}

// Uma palhetada: 1 kHz que some em ~20 ms, começando em `at`.
function pluck(target, at, level = 0.3) {
  for (let i = 0; i < 4000 && at + i < target.length; i++) target[at + i] += level * Math.exp(-i / 900) * Math.sin((2 * Math.PI * 1000 * i) / rate);
}
const onset = (signal, from = 0, threshold = 0.02) => signal.findIndex((sample, i) => i >= from && Math.abs(sample) > threshold);
const peak = (signal, from, to) => signal.slice(from, to).reduce((most, sample) => Math.max(most, Math.abs(sample)), 0);

test('a guitarra gravada volta no lugar, por outro timbre, e sai em arquivo', { skip: !native && 'IBIFX_NATIVE_ENGINE não definido' }, async (t) => {
  const folder = await mkdtemp(join(tmpdir(), 'ibifx-guitarra-'));
  t.after(() => rm(folder, { recursive: true, force: true }));
  process.env.IBIFX_RECORDINGS = folder;
  const bridge = await openNativeBridge(native, '--offline', root);
  delete process.env.IBIFX_RECORDINGS;
  t.after(() => bridge.close());
  const tool = (command) => bridge.request({ type: 'tool', ...command });
  const guitar = async () => (await bridge.request({ type: 'practice' })).guitar;
  const render = async (input) => {
    const out = [];
    for (let at = 0; at < input.length; at += 24000) out.push(...(await bridge.request({ type: 'render', input: Array.from(input.slice(at, at + 24000)) })).left);
    return out;
  };
  const silence = (seconds) => new Float32Array(Math.round(seconds * rate));
  const rig = [{ instanceId: 'boost', gearId: 'stomp.clean-boost', values: {}, bypassed: false }];
  const start = () => bridge.request({ type: 'start', items: rig, controls: { ...defaultControls, gain: 0, output: 0 }, outputDb: 0, scenes: [] });
  await start();
  await assert.rejects(tool({ action: 'guitar', command: 'record' }), /música/);

  // Música muda de 4 s, com um tom fraco no último segundo.
  const song = silence(4);
  for (let i = 3 * rate; i < 4 * rate; i++) song[i] = 0.05 * Math.sin(i * 0.1);
  const songPath = join(folder, 'base.wav');
  await writeFile(songPath, wavOf(song));
  const load = () => tool({ action: 'load', path: songPath, name: 'base.wav' });
  await load();

  await tool({ action: 'guitar', command: 'record' });
  const input = silence(2);
  pluck(input, rate);
  const live = await render(input);
  assert.equal((await guitar()).recording, true);
  await assert.rejects(tool({ action: 'seek', seconds: 1 }), /gravação/);
  await tool({ action: 'guitar', command: 'stop' });
  let now = await guitar();
  assert.equal(now.takes.length, 1);
  assert.deepEqual([now.takes[0].start, now.takes[0].end, now.recording], [0, 2, false]);
  const layout = async () => (await guitar()).pieces.map(({ take, start, end }) => [take, start, end]);
  const pieceId = async (index) => (await guitar()).pieces[index].id;
  assert.deepEqual(await layout(), [[1, 0, 2]]);

  // Tocando: com a entrada muda, a palhetada sai do mesmo lugar em que saiu ao
  // vivo, a menos da latência da cadeia, que a pista desconta.
  await tool({ action: 'seek', seconds: 0 });
  await tool({ action: 'play' });
  const played = await render(silence(2));
  await tool({ action: 'pause' });
  assert.ok(onset(live) >= rate, 'ao vivo a palhetada não sai antes de ser tocada');
  assert.ok(Math.abs(onset(played) - onset(live)) <= 100);
  assert.ok(peak(played, rate, 2 * rate) > 0.05);

  // O corte tira a nota do que toca, não do arquivo.
  await tool({ action: 'guitar', command: 'trim', piece: await pieceId(0), start: 0, end: 0.5 });
  await tool({ action: 'seek', seconds: 0 });
  await tool({ action: 'play' });
  assert.ok(peak(await render(silence(2)), 0, 2 * rate) < 1e-5);
  await tool({ action: 'pause' });
  const { peaks } = { peaks: await tool({ action: 'guitar', command: 'wave', id: 1 }) };
  assert.equal(peaks.length, 200);
  assert.ok(peaks[100] > 40 && peaks[95] === 0);
  const dry = (await readdir(folder)).find((name) => name.endsWith(' guitarra.wav'));
  const [dryLeft] = readWav24(await readFile(join(folder, dry)));
  assert.equal(dryLeft.length, 2 * rate);
  assert.ok(peak(dryLeft, rate, rate + 500) > 0.2);
  await tool({ action: 'guitar', command: 'trim', piece: await pieceId(0), start: 0.5, end: 99 });
  assert.deepEqual(await layout(), [[1, 0.5, 2]]);

  // Cortar no cursor, apagar o meio, desfazer e refazer.
  const at = (seconds) => tool({ action: 'seek', seconds });
  await at(0.9);
  await tool({ action: 'guitar', command: 'split' });
  await at(1.1);
  await tool({ action: 'guitar', command: 'split' });
  assert.deepEqual(await layout(), [[1, 0.5, 0.9], [1, 0.9, 1.1], [1, 1.1, 2]]);
  await tool({ action: 'guitar', command: 'erase', piece: await pieceId(1) });
  await at(0);
  await tool({ action: 'play' });
  assert.ok(peak(await render(silence(1.1)), rate, 1.1 * rate) < 0.005, 'a palhetada estava no pedaço apagado');
  await tool({ action: 'pause' });
  await tool({ action: 'guitar', command: 'undo' });
  assert.equal((await layout()).length, 3);
  await tool({ action: 'guitar', command: 'redo' });
  assert.equal((await layout()).length, 2);
  // Puxar uma borda para na do vizinho; aparar no cursor.
  await tool({ action: 'guitar', command: 'trim', piece: await pieceId(1), start: 0, end: 2 });
  assert.deepEqual(await layout(), [[1, 0.5, 0.9], [1, 0.9, 2]]);
  await at(1.5);
  await tool({ action: 'guitar', command: 'trimHere', edge: 'end' });
  assert.deepEqual(await layout(), [[1, 0.5, 0.9], [1, 0.9, 1.5]]);
  await at(1.8);
  await assert.rejects(tool({ action: 'guitar', command: 'split' }), /cursor/);
  while ((await guitar()).canUndo) await tool({ action: 'guitar', command: 'undo' });
  assert.deepEqual(await layout(), []);
  await tool({ action: 'guitar', command: 'redo' });
  assert.deepEqual(await layout(), [[1, 0, 2]]);

  // Repetindo um trecho, cada volta é uma tomada; a cortada no meio não fica.
  await tool({ action: 'loop', start: 1, end: 2, enabled: true });
  await at(1);
  await tool({ action: 'guitar', command: 'record' });
  const passes = silence(3.2);
  pluck(passes, 0.25 * rate, 0.1); pluck(passes, 1.5 * rate, 0.2); pluck(passes, 2.75 * rate, 0.3);
  await render(passes);
  await tool({ action: 'pause' });
  now = await guitar();
  assert.deepEqual(now.takes.map((take) => take.id), [1, 2, 3, 4]);
  // A regravação trocou só o trecho repetido.
  assert.deepEqual(await layout(), [[1, 0, 1], [4, 1, 2]]);
  await tool({ action: 'guitar', command: 'erase', piece: await pieceId(0) });
  for (const [id, at] of [[2, 1.25], [3, 1.5], [4, 1.75]]) {
    const take = now.takes.find((entry) => entry.id === id);
    assert.ok(Math.abs(take.start - 1) < 1e-6 && Math.abs(take.end - 2) < 1e-6);
    await tool({ action: 'loop', start: 0, end: 0, enabled: false });
    await tool({ action: 'guitar', command: 'place', take: id, piece: await pieceId(0) });
    await tool({ action: 'seek', seconds: 0 });
    await tool({ action: 'play' });
    const heard = await render(silence(2.5));
    await tool({ action: 'pause' });
    assert.ok(Math.abs(onset(heard, 0, 0.005) - at * rate) < 150, `tomada ${id} em ${onset(heard, 0, 0.005) / rate}`);
  }

  // Passou da metade: a volta incompleta fica na lista, mas toca a inteira.
  await tool({ action: 'loop', start: 1, end: 2, enabled: true });
  await tool({ action: 'seek', seconds: 1 });
  await tool({ action: 'guitar', command: 'record' });
  await render(silence(1.75));
  await tool({ action: 'guitar', command: 'stop' });
  now = await guitar();
  assert.deepEqual([now.takes.length, now.pieces[0].take, now.takes[5].end], [6, 5, 1.75]);
  await tool({ action: 'guitar', command: 'remove', take: 5 });
  await tool({ action: 'guitar', command: 'remove', take: 6 });
  await tool({ action: 'loop', start: 0, end: 0, enabled: false });
  await tool({ action: 'guitar', command: 'place', take: 4 });

  // Exportar: a guitarra sozinha é muda onde só há música; a mistura, não.
  const exported = async (kind) => {
    await tool({ action: 'guitar', command: 'export', kind });
    for (let tries = 0; tries < 200; tries++) {
      const { export: job } = await guitar();
      if (!job.running) { assert.equal(job.error, ''); return readWav24(await readFile(job.file)); }
      await new Promise((resolve) => setTimeout(resolve, 50));
    }
    throw new Error('exportação não terminou');
  };
  const [alone] = await exported('guitar');
  const [mix] = await exported('mix');
  assert.equal(alone.length, mix.length);
  assert.ok(Math.abs(onset(alone, 0, 0.005) - 1.75 * rate) < 150);
  assert.ok(peak(alone, 3.5 * rate, 4 * rate) < 0.001 && peak(mix, 3.5 * rate, 4 * rate) > 0.02);

  // Em outra velocidade a tomada espera; de volta, toca.
  await tool({ action: 'speed', speed: 0.5 });
  await assert.rejects(tool({ action: 'guitar', command: 'export', kind: 'mix' }), /velocidade/);
  await tool({ action: 'seek', seconds: 0 });
  await tool({ action: 'play' });
  assert.ok(peak(await render(silence(5)), 0, 5 * rate) < 1e-5);
  await tool({ action: 'pause' });

  // Fechar tudo e abrir a mesma música traz as tomadas; a descartada não volta.
  await tool({ action: 'guitar', command: 'place', take: 1 });
  await tool({ action: 'guitar', command: 'place', take: 3 });
  assert.deepEqual(await layout(), [[1, 0, 1], [3, 1, 2]]);
  await assert.rejects(tool({ action: 'guitar', command: 'place', take: 2, piece: await pieceId(0) }), /não cobre/);
  await tool({ action: 'guitar', command: 'remove', take: 1 });
  await bridge.request({ type: 'stop' });
  await start();
  await load();
  now = await guitar();
  assert.deepEqual(now.takes.map((take) => take.id), [2, 3, 4]);
  assert.deepEqual(await layout(), [[3, 1, 2]]);
  assert.ok((await readdir(folder)).includes(dry), 'o .wav da tomada descartada continua na pasta');
  await tool({ action: 'load', path: join(root, 'tests/data/tom.mp3'), name: 'tom.mp3' });
  assert.deepEqual((await guitar()).takes, []);
  await bridge.request({ type: 'stop' });
});
