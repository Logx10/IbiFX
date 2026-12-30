// Modelos 3D das séries de arte: cada equipamento tem um GLB, e cada
// controle do motor acha seu pivô nele (como o modo 3D procura). Sem DOM.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { readdir, readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('../', import.meta.url));
const gear = `${root}assets/gear/`;
const engine = JSON.parse(await readFile(`${root}apps/web/public/audio/gear-catalog.json`, 'utf8'));
const aliases = JSON.parse(await readFile(`${root}apps/web/src/gear/visual-bindings.json`, 'utf8'));
// Os controles do segundo microfone das caixas não têm peça física.
const secondMic = new Set(['0:blend', '0:offset', '0:invert']);

async function nodes(path) {
  const bytes = await readFile(path);
  assert.equal(bytes.toString('ascii', 0, 4), 'glTF', path);
  assert.equal(bytes.readUInt32LE(8), bytes.length, `${path} cortado`);
  const json = JSON.parse(bytes.toString('utf8', 20, 20 + bytes.readUInt32LE(12)));
  return json.nodes;
}

const series = (await readdir(gear)).filter((name) => name.startsWith('serie-'));

test('cada equipamento com arte tem um GLB com raiz identificada', async () => {
  let count = 0;
  for (const name of series) {
    for (const { id } of JSON.parse(await readFile(`${gear}${name}/catalogo.json`, 'utf8'))) {
      const list = await nodes(`${gear}${name}/models/${id}.glb`);
      // A Série 04 repete o gearId nos pivôs e visores; a raiz é o nó que não é peça.
      const roots = list.filter((node) => node.extras?.gearId === id && node.extras.parameterId == null && node.extras.part == null);
      assert.equal(roots.length, 1, `${id}: raiz com gearId`);
      count++;
    }
  }
  assert.ok(count >= 50, `só ${count} modelos`);
});

test('cada controle do motor gira um pivô do GLB', async () => {
  for (const name of series) {
    for (const { id } of JSON.parse(await readFile(`${gear}${name}/catalogo.json`, 'utf8'))) {
      const model = engine.find((entry) => entry.id === id);
      assert.ok(model, `${id} ausente no motor`);
      const keys = new Set((await nodes(`${gear}${name}/models/${id}.glb`)).flatMap(({ extras }) =>
        extras?.parameterId == null ? [] : [typeof extras.controlKey === 'string' ? extras.controlKey.replace('/', ':')
          : `${extras.moduleOffset ?? 0}:${extras.parameterId}`]));
      for (const control of model.controls) {
        const key = `${control.module}:${control.id}`;
        if (id.match(/^(cab|visual)\./) && secondMic.has(key)) continue;
        // Bright, canal e Lead Master não existem na arte: ficam no inspetor.
        if (id.startsWith('amp.') && id !== 'amp.ironheart-120' && ['channel', 'lead', 'bright'].includes(control.id)) continue;
        const visual = aliases[id]?.[key] ?? key;
        assert.ok(keys.has(visual), `${id}: controle ${key} sem pivô ${visual} no GLB`);
      }
    }
  }
});

// O modo 2D troca body por open ao tirar a grade; a biblioteca usa thumb.
test('cada caixa da Série 06A traz as vistas que a tela usa', async () => {
  const folder = `${gear}serie-06a/`;
  const list = JSON.parse(await readFile(`${folder}catalogo.json`, 'utf8'));
  assert.equal(list.length, 6);
  for (const { id, W, H } of list) {
    for (const view of ['body', 'open', 'thumb']) {
      const png = await readFile(`${folder}${id}/${view}.png`);
      assert.equal(png.toString('latin1', 1, 4), 'PNG', `${id}/${view}`);
      const width = png.readUInt32BE(16), height = png.readUInt32BE(20);
      assert.ok(Math.abs(width / height - W / H) < 0.01, `${id}/${view}: ${width}×${height} não é o quadro ${W}×${H}`);
    }
    // Um grupo só para o tecido, a placa e a assinatura (README do pacote).
    const nodesOf = await nodes(`${folder}models/${id}.glb`);
    assert.equal(nodesOf.filter((node) => node.extras?.isGrille).length, 1, `${id}: grade`);
  }
});

// A biblioteca e a cadeia mostram a thumb; sem ela o card fica vazio.
test('todo equipamento com arte tem miniatura leve', async () => {
  for (const series of (await readdir(gear)).filter((name) => name.startsWith('serie-'))) {
    for (const { id } of JSON.parse(await readFile(`${gear}${series}/catalogo.json`, 'utf8'))) {
      const png = await readFile(`${gear}${series}/${id}/thumb.png`);
      assert.ok(png.readUInt32BE(16) <= 520, `${series}/${id}: miniatura com ${png.readUInt32BE(16)} px`);
    }
  }
});
