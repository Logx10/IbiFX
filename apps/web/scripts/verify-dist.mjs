// Confere o pacote estático em dist/ antes de publicar. Roda no CI depois de
// `npm run build` e pode rodar à mão:
//
//   node scripts/verify-dist.mjs [pasta]
//
// Falha se faltar arquivo, se o áudio não for o do manifesto, se a interface
// e o motor vierem de builds diferentes, se o motor não tocar, se houver
// caminho absoluto da máquina de build ou se o pacote passar do orçamento.
import { createHash } from 'node:crypto';
import { gunzipSync } from 'node:zlib';
import { readdir, readFile, stat } from 'node:fs/promises';
import { dirname, join, relative, resolve, sep } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const web = fileURLToPath(new URL('../', import.meta.url));
const root = resolve(web, '../..');
const dist = resolve(web, process.argv[2] ?? 'dist');
// Orçamento: as artes PNG pesam a maior parte. O motor fica bem abaixo.
// Os modelos 3D (GLB com gzip) só baixam no modo 3D, um por equipamento, e têm
// orçamento próprio: 72 MB desde a Série 05 (oito modelos novos, ~19 MB).
const budgets = { total: 96 * 1024 * 1024, engine: 16 * 1024 * 1024, models: 72 * 1024 * 1024 };

const problems = [];
const fail = (message) => problems.push(message);
const sha256 = (bytes) => createHash('sha256').update(bytes).digest('hex');
const megabytes = (bytes) => `${(bytes / 1024 / 1024).toFixed(1)} MB`;

async function walk(folder) {
  const result = [];
  for (const entry of await readdir(folder, { withFileTypes: true })) {
    const path = join(folder, entry.name);
    if (entry.isDirectory()) result.push(...await walk(path));
    else result.push(path);
  }
  return result;
}
const exists = (path) => stat(path).then(() => true, () => false);

// 1. Página, recursos referenciados e base relativa.
const html = await readFile(join(dist, 'index.html'), 'utf8').catch(() => null);
if (!html) {
  console.error(`Sem ${join(dist, 'index.html')}. Rode npm run build antes.`);
  process.exit(1);
}
for (const [, url] of html.matchAll(/(?:src|href)="([^"]+)"/g)) {
  if (/^(https?:|data:|#)/.test(url)) continue;
  // Base relativa: o pacote precisa abrir em qualquer subpasta do servidor.
  if (url.startsWith('/')) fail(`index.html aponta para caminho absoluto: ${url}`);
  else if (!await exists(join(dist, url))) fail(`index.html aponta para arquivo ausente: ${url}`);
}

// 2. Áudio igual ao manifesto, byte a byte.
const audio = join(dist, 'audio');
const manifest = JSON.parse(await readFile(join(audio, 'build-manifest.json'), 'utf8').catch(() => 'null'));
if (!manifest) fail('dist/audio/build-manifest.json ausente');
else {
  for (const [name, hash] of Object.entries(manifest.files ?? {})) {
    const bytes = await readFile(join(audio, name)).catch(() => null);
    if (!bytes) fail(`dist/audio/${name} ausente`);
    else if (sha256(bytes) !== hash) fail(`dist/audio/${name} difere do manifesto`);
  }
  for (const name of ['ibifx-core.mjs', 'ibifx-presets.mjs', 'processor.js', 'gear-catalog.json', 'factory-presets.json'])
    if (!manifest.files?.[name]) fail(`o manifesto não lista ${name}`);
}

// 3. A interface foi empacotada com este mesmo motor.
const assets = (await walk(join(dist, 'assets'))).filter((path) => path.endsWith('.js'));
if (manifest) {
  let found = false;
  for (const path of assets) if ((await readFile(path, 'utf8')).includes(manifest.catalogHash)) found = true;
  if (!found) fail(`nenhum script da interface traz o catálogo ${manifest.catalogHash}: interface e motor de builds diferentes`);
}

// 4. O motor empacotado se identifica, exporta o catálogo e toca.
if (manifest) {
  try {
    const { default: createCore } = await import(pathToFileURL(join(audio, 'ibifx-core.mjs')).href);
    const core = await createCore();
    const info = JSON.parse(core.UTF8ToString(core._ibifx_build_info()));
    for (const key of ['engine', 'presetFormat', 'catalogHash'])
      if (info[key] !== manifest[key]) fail(`o motor diz ${key} = ${info[key]}, o manifesto ${manifest[key]}`);
    const catalog = core.UTF8ToString(core._ibifx_catalog_json());
    if (catalog.trim() !== (await readFile(join(audio, 'gear-catalog.json'), 'utf8')).trim())
      fail('gear-catalog.json não é o catálogo do motor');
    core.FS.writeFile('/brit.wav', await readFile(join(audio, 'default-cabinet.wav')));
    core.FS.writeFile('/rig.json', JSON.stringify({ items: [
      { instanceId: 'amp', gearId: 'amp.brit-800', values: {}, bypassed: false },
      { instanceId: 'cab', gearId: 'cab.factory.brit-4x12', values: {}, bypassed: false }] }));
    const engine = core._ibifx_create(48000, 128);
    if (!engine) fail(`o motor não montou um rig: ${core.UTF8ToString(core._ibifx_last_error())}`);
    else {
      const samples = new Float32Array(core.HEAPF32.buffer, core._ibifx_buffer(engine), 128);
      let energy = 0;
      for (let block = 0; block < 100; block++) {
        for (let i = 0; i < 128; i++) samples[i] = 0.1 * Math.sin(2 * Math.PI * 220 * (block * 128 + i) / 48000);
        if (core._ibifx_process(engine, 128) !== 1) { fail('o motor recusou um bloco'); break; }
        for (const sample of samples) {
          if (!Number.isFinite(sample)) { fail('o motor produziu amostra não finita'); break; }
          energy += sample * sample;
        }
      }
      if (!(energy > 0)) fail('o motor não produziu som');
      core._ibifx_destroy(engine);
    }
    const { default: createPresets } = await import(pathToFileURL(join(audio, 'ibifx-presets.mjs')).href);
    const presets = await createPresets();
    if (typeof presets._ibifx_preset_to_rig !== 'function') fail('o conversor de presets não exporta preset_to_rig');
  } catch (error) {
    fail(`o motor empacotado não carregou: ${error.message}`);
  }
}

// 5. Nada da máquina de build vazou para o pacote.
const files = await walk(dist);
const leaks = [root, root.split(sep).join('/'), '/Users/', '/home/runner/', 'C:\\Users\\', 'D:\\a\\'];
for (const path of files.filter((file) => /\.(html|js|mjs|css|json|map|txt)$/.test(file))) {
  const text = await readFile(path, 'utf8');
  const leak = leaks.find((needle) => text.includes(needle));
  if (leak) fail(`${relative(dist, path)} contém o caminho local ${leak}`);
  if (path.endsWith('.map')) fail(`${relative(dist, path)}: source map no pacote`);
}

// 6. Licenças e orçamento.
for (const name of ['LICENSE.txt', 'licenses']) if (!await exists(join(dist, name))) fail(`${name} ausente no pacote`);
const models = join(dist, 'models');
let total = 0, engineBytes = 0, modelBytes = 0;
for (const path of files) {
  const { size } = await stat(path);
  if (path.startsWith(models + sep)) { modelBytes += size; continue; }
  total += size;
  if (dirname(path) === audio) engineBytes += size;
}
if (modelBytes > budgets.models) fail(`modelos 3D com ${megabytes(modelBytes)}, acima de ${megabytes(budgets.models)}`);

// 7. Cada equipamento com arte tem seu GLB comprimido, legível, na pasta da
// série: o mesmo ID pode ter arte em duas.
const gear = join(root, 'assets', 'gear');
for (const series of (await readdir(gear)).filter((name) => name.startsWith('serie-'))) {
  const list = JSON.parse(await readFile(join(gear, series, 'catalogo.json'), 'utf8'));
  for (const { id } of list) {
    const name = `models/${series}/${id}.glb.gz`;
    const packed = await readFile(join(dist, name)).catch(() => null);
    if (!packed) { fail(`${name} ausente`); continue; }
    try {
      const bytes = gunzipSync(packed);
      if (bytes.toString('ascii', 0, 4) !== 'glTF' || bytes.readUInt32LE(8) !== bytes.length) fail(`${name} não é um GLB inteiro`);
    } catch { fail(`${name} não descomprime`); }
  }
}
if (total > budgets.total) fail(`pacote com ${megabytes(total)}, acima de ${megabytes(budgets.total)}`);
if (engineBytes > budgets.engine) fail(`áudio com ${megabytes(engineBytes)}, acima de ${megabytes(budgets.engine)}`);

console.info(`dist: ${files.length} arquivos, ${megabytes(total)} (áudio ${megabytes(engineBytes)}) + modelos 3D ${megabytes(modelBytes)}`);
if (manifest) console.info(`motor ${manifest.engine} · formato ${manifest.presetFormat} · catálogo ${manifest.catalogHash}`);
if (problems.length) {
  for (const problem of problems) console.error(`✖ ${problem}`);
  process.exitCode = 1;
} else console.info('✔ pacote conferido');
