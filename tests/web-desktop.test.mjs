// A ponte do IbiFX Studio vista pela página: as funções que o programa expõe
// recebem e devolvem linhas JSON, como o NativeHost. Com IBIFX_NATIVE_ENGINE,
// as funções falam com o motor nativo de verdade.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { mkdtemp, readdir, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

import { defaultControls } from '../apps/web/src/audio/contract.ts';
import { isDesktopHost, openDesktopBridge, revealDesktopFile, saveDesktopPreset, storeDesktopFile, uploadChunk }
  from '../apps/web/src/audio/desktop.ts';
import { NativeAudioEngine } from '../apps/web/src/audio/native.ts';
import { openNativeBridge } from '../apps/engine/stdio.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const native = process.env.IBIFX_NATIVE_ENGINE;

// Um host falso que responde como o NativeHost::handleLine e o Studio.
function fakeHost(handle) {
  const stored = [];
  let upload = null;
  const reply = async (work) => {
    try { return JSON.stringify({ result: await work() }); }
    catch (error) { return JSON.stringify({ error: error.message }); }
  };
  return {
    stored,
    ibifxNative: (line) => reply(() => handle(JSON.parse(line))),
    ibifxStoreFile: (meta, base64) => reply(() => {
      const { name, kind, first, last } = JSON.parse(meta);
      if (first) upload = { name, kind, parts: [] };
      upload.parts.push(Buffer.from(base64, 'base64'));
      if (!last) return null;
      stored.push({ name, kind, chunks: upload.parts.length, bytes: Buffer.concat(upload.parts) });
      return `/cache/${name}`;
    }),
    ibifxReveal: async (path) => path.startsWith('/música/'),
    ibifxSavePreset: (name, text) => reply(() => { stored.push({ name, text }); return `/música/Presets/${name}`; }),
  };
}

test('a página só se vê no Studio com as funções do host', () => {
  assert.equal(isDesktopHost({}), false);
  assert.equal(isDesktopHost({ ibifxNative: async () => '' }), false);
  assert.equal(isDesktopHost(fakeHost(() => true)), true);
});

test('a ponte do Studio devolve resultados e erros do host', async () => {
  const host = fakeHost((command) => {
    if (command.type === 'info') return { engine: 'x' };
    throw new Error('Sessão parada');
  });
  const bridge = await openDesktopBridge(host);
  assert.deepEqual(await bridge.request({ type: 'info' }), { engine: 'x' });
  await assert.rejects(bridge.request({ type: 'state' }), /Sessão parada/);
  await assert.rejects(openDesktopBridge({}), /não está no IbiFX Studio/);
});

test('um arquivo escolhido chega inteiro ao host, em partes', async () => {
  const host = fakeHost(() => true);
  const small = Uint8Array.from({ length: 70000 }, (_, i) => (i * 37) & 255);
  assert.equal(await storeDesktopFile(new File([small], 'Minha IR.wav'), 'ir', host), '/cache/Minha IR.wav');
  assert.deepEqual(new Uint8Array(host.stored[0].bytes), small);
  assert.equal(host.stored[0].chunks, 1);
  // Uma faixa maior que duas partes chega em três pedidos, na ordem.
  const big = Uint8Array.from({ length: 2 * uploadChunk + 123 }, (_, i) => (i * 13) & 255);
  await storeDesktopFile(new File([big], 'Faixa.wav'), 'track', host);
  assert.equal(host.stored[1].kind, 'track');
  assert.equal(host.stored[1].chunks, 3);
  assert.ok(Buffer.from(big).equals(host.stored[1].bytes));
  // Um arquivo vazio ainda é um pedido.
  await storeDesktopFile(new File([], 'vazio.wav'), 'ir', host);
  assert.equal(host.stored[2].bytes.length, 0);
});

test('o Studio salva presets e mostra só as gravações dele', async () => {
  const host = fakeHost(() => true);
  assert.equal(await saveDesktopPreset('Lead.ibifxpreset', 'preset Lead\n', host), '/música/Presets/Lead.ibifxpreset');
  assert.equal(await revealDesktopFile('/música/take.wav', host), true);
  assert.equal(await revealDesktopFile('/etc/passwd', host), false);
  assert.equal(await revealDesktopFile('/música/take.wav', {}), false);
});

test('o motor nativo toca pela ponte do Studio, com afinador, prática, gravação e troca de rig',
  { skip: !native && 'IBIFX_NATIVE_ENGINE não definido' }, async (t) => {
    const recordings = await mkdtemp(join(tmpdir(), 'ibifx-gravacoes-'));
    t.after(() => rm(recordings, { recursive: true, force: true }));
    const previous = process.env.IBIFX_RECORDINGS;
    process.env.IBIFX_RECORDINGS = recordings;
    const process_ = await openNativeBridge(native, '--null', root);
    if (previous === undefined) delete process.env.IBIFX_RECORDINGS; else process.env.IBIFX_RECORDINGS = previous;
    try {
      const host = fakeHost((command) => process_.request(command));
      const engine = new NativeAudioEngine(() => openDesktopBridge(host), (file, kind) => storeDesktopFile(file, kind, host), null);
      const errors = [];
      const amp = { instanceId: 'amp', gearId: 'amp.brit-800', values: {}, bypassed: false };
      const cab = { instanceId: 'cab', gearId: 'cab.factory.brit-4x12', values: {}, bypassed: false };
      const session = await engine.start({ controls: defaultControls, onError: (message) => errors.push(message), items: [amp, cab] });
      assert.equal(session.backend, 'native');
      assert.equal(session.sampleRate, 48000);
      const until = async (read, ok) => {
        for (let tries = 0; tries < 50; tries++) {
          const value = await read();
          if (ok(value)) return value;
          await new Promise((resolve) => setTimeout(resolve, 20));
        }
        return read();
      };
      // O comando passa pela fila do motor; o callback do modo nulo o aplica.
      session.setParameter('amp', '2:gain', 0.75);
      const state = await until(() => session.getState(), (value) => value.items[0].values['2:gain'] === 0.75);
      assert.equal(state.items[0].values['2:gain'], 0.75);

      const tools = session.tools;
      assert.ok(tools);
      await tools.run({ action: 'tuner', enabled: true, muted: true });
      assert.deepEqual(await tools.tuner(), { enabled: true, muted: true, valid: false, note: '', hz: 0, cents: 0 });
      await tools.run({ action: 'bpm', bpm: 92 });
      await assert.rejects(tools.run({ action: 'bpm', bpm: 900 }), /bpm/);
      await assert.rejects(tools.run({ action: 'loop', start: 2, end: 1, enabled: true }), /fim do trecho/);
      await tools.run({ action: 'metronome', enabled: true, volume: 0.3 });

      await tools.run({ action: 'record', kind: 'take', on: true });
      assert.equal((await tools.practice()).recording.take, true);
      await new Promise((resolve) => setTimeout(resolve, 100));
      await tools.run({ action: 'record', kind: 'take', on: false });
      const recorded = (await readdir(recordings)).sort();
      assert.equal(recorded.length, 2);
      assert.match(recorded[0], / DI\.wav$/);
      assert.match(recorded[1], / processado\.wav$/);

      // Trocar a cadeia na mesma sessão: o metrônomo e o afinador continuam.
      await session.rebuild({ controls: defaultControls, items: [
        { instanceId: 'boost', gearId: 'stomp.clean-boost', values: {}, bypassed: false }, amp, cab] });
      const rebuilt = await session.getState();
      assert.deepEqual(rebuilt.items.map((item) => item.instanceId), ['boost', 'amp', 'cab']);
      const practice = await tools.practice();
      assert.equal(practice.bpm, 92);
      assert.equal(practice.metronome, true);
      assert.equal(practice.metronomeVolume, 0.3);
      assert.equal((await tools.tuner()).enabled, true);
      // Bateria de estudo e velocidade da faixa passam pelo motor do app.
      assert.deepEqual(practice.drums.styles.length > 3, true);
      assert.equal(practice.drums.enabled, false);
      await tools.run({ action: 'drums', enabled: true, style: 2, volume: 0.4 });
      const drums = (await tools.practice()).drums;
      assert.equal(drums.enabled, true);
      assert.equal(drums.style, 2);
      assert.ok(Math.abs(drums.volume - 0.4) < 1e-6);
      await tools.run({ action: 'speed', speed: 0.75 });
      assert.equal((await tools.practice()).speed, 0.75);
      await tools.run({ action: 'speed', speed: 1 });
      // Uma troca inválida devolve o erro e o rig anterior continua tocando.
      await assert.rejects(session.rebuild({ controls: defaultControls, items: [
        { instanceId: 'x', gearId: 'stomp.inexistente', values: {}, bypassed: false }] }));
      assert.deepEqual((await session.getState()).items.map((item) => item.instanceId), ['boost', 'amp', 'cab']);
      await session.stop();
      assert.deepEqual(errors, []);
    } finally {
      await process_.close();
    }
  });
