// A tela ligada ao plugin CLAP, com um host mínimo tocando do lado.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { setTimeout as wait } from 'node:timers/promises';

import { isPluginHost, restoreDesktopFile, storeDesktopFile } from '../apps/web/src/audio/desktop.ts';
import { NativeAudioEngine } from '../apps/web/src/audio/native.ts';
import { withEngineState } from '../apps/web/src/audio/rig.ts';
import { openNativeBridge } from '../apps/engine/stdio.mjs';

const plugin = process.env.IBIFX_CLAP_HOST;

test('a página reconhece o plugin e devolve os arquivos do projeto', async () => {
  const host = { ibifxNative: async () => '', ibifxStoreFile: async () => { throw new Error('não devia enviar de novo'); } };
  assert.equal(isPluginHost(host), false);
  assert.equal(isPluginHost({ ...host, ibifxPlugin: async () => true }), true);
  assert.equal(isPluginHost({ ibifxPlugin: async () => true }), false);

  let asked;
  const path = '/Users/alguem/Library/Application Support/IbiFX/arquivos/0123456789abcdef-Meu amp.nam';
  const file = await restoreDesktopFile(path, async (url) => { asked = url; return new Response('{"a":1}'); });
  assert.equal(asked, './arquivos-do-rig/0123456789abcdef-Meu%20amp.nam');
  assert.equal(file.name, 'Meu amp.nam');
  assert.equal(await file.text(), '{"a":1}');
  assert.equal(await storeDesktopFile(file, 'nam', host), path);
  // Fora da pasta do plugin a tela mostra o nome, e o rig segue inteiro.
  const missing = await restoreDesktopFile('/outro/lugar/ir.wav', async () => new Response('', { status: 404 }));
  assert.equal(missing.name, 'ir.wav');
  assert.equal(missing.size, 0);
});

test('a tela entra e sai sem mexer no som, e acompanha o DAW', { skip: !plugin && 'compile test_clap_plugin e passe IBIFX_CLAP_HOST' }, async () => {
  const bridge = await openNativeBridge(plugin, '--serve');
  const fail = (message) => { throw new Error(message); };
  // A janela fecha; o processo (o DAW) continua.
  const page = () => new NativeAudioEngine(async () => ({ request: (command) => bridge.request(command), close: async () => {} }), undefined, null);
  const settle = async (session) => { for (;;) { const state = await session.getState(); if (!state.pending) return state; await wait(10); } };
  try {
    const first = await page().attachTo(restoreDesktopFile, fail);
    assert.equal(first.session.sampleRate, 48000);
    assert.deepEqual(first.rig.items.map((item) => item.gearId), ['amp.brit-800', 'cab.factory.brit-4x12-closed']);
    assert.equal(first.rig.name, 'Meu rig');
    const key = Object.keys(first.rig.items[0].values)[0];
    first.session.setParameter('main-amp', key, 0.25);
    first.session.setName('Base');
    await settle(first.session);
    await first.session.stop();

    const second = await page().attachTo(restoreDesktopFile, fail);
    assert.ok(Math.abs(second.rig.items[0].values[key] - 0.25) < 1e-6, 'reabrir a janela mostra o que está tocando');
    assert.equal(second.rig.name, 'Base');

    // Automação do DAW.
    await bridge.request({ type: 'host', module: '', param: 'Saída (dB)', value: -9 });
    await wait(60);
    const state = await settle(second.session);
    assert.ok(Math.abs(state.controls.output + 9) < 1e-3);
    assert.equal(withEngineState(second.rig.items, state.items), second.rig.items, 'nada mudou nos itens: a tela não redesenha');

    // Trocar a cadeia pela tela, e o projeto levar tudo.
    await second.session.rebuild({ items: [{ instanceId: 'd1', gearId: 'stomp.green-screamer', values: {}, bypassed: false }, ...second.rig.items],
      controls: { ...second.rig.controls, output: -9 }, name: 'Solo' });
    const project = await bridge.request({ type: 'host' });
    await second.session.rebuild({ items: second.rig.items, controls: second.rig.controls, name: 'Outro' });
    assert.equal(await bridge.request({ type: 'host', load: project }), true);
    const third = await page().attachTo(restoreDesktopFile, fail);
    assert.equal(third.rig.name, 'Solo');
    assert.equal(third.rig.items.length, 3);
    assert.equal(third.rig.controls.output, -9);
  } finally { await bridge.close(); }
});
