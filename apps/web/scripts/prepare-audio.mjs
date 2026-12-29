import { createHash } from 'node:crypto';
import { copyFile, mkdir, readdir, readFile, writeFile } from 'node:fs/promises';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { resolve } from 'node:path';

const root = fileURLToPath(new URL('../../../', import.meta.url));
// O caminho opcional é relativo à raiz do repositório, nunca ao terminal.
const source = resolve(root, process.env.IBIFX_WASM_DIR ?? 'build-wasm-release/web');
const destination = resolve(root, 'apps/web/public/audio');

// IRs de fábrica: os nomes que o CMake dá a cada arquivo de irs/Factory.
const cabinets = ['default', 'open', 'brit-closed', 'v30', 'studio', 'open-american', 'chime', 'tweed'].map((name) => `${name}-cabinet.wav`);

await mkdir(destination, { recursive: true });
try {
  for (const name of ['ibifx-core.mjs', 'ibifx-presets.mjs', ...cabinets]) {
    await copyFile(resolve(source, name), resolve(destination, name));
  }
  await copyFile(resolve(root, 'apps/web/processor.js'), resolve(destination, 'processor.js'));
  const { default: createModule } = await import(pathToFileURL(resolve(source, 'ibifx-core.mjs')).href);
  const module = await createModule();
  if (!module._ibifx_build_info || !module._ibifx_catalog_json || !module._ibifx_latency_samples || !module._ibifx_set_bypass_policy || !module._ibifx_pending || !module._ibifx_set_scene || !module._ibifx_take_peak || !module._ibifx_right_buffer || !module._ibifx_scenes_json || !module._ibifx_set_solo) throw new Error('O WASM é antigo; recompile o alvo ibifx_web.');
  const pointer = module._ibifx_catalog_json();
  if (!pointer) throw new Error(module.UTF8ToString(module._ibifx_last_error()));
  const catalog = module.UTF8ToString(pointer);
  JSON.parse(catalog);
  await writeFile(resolve(destination, 'gear-catalog.json'), catalog + '\n');
  // Presets de fábrica para o menu da tela, no mesmo formato do desktop.
  const factory = resolve(root, 'presets/factory');
  const presets = [];
  for (const name of (await readdir(factory)).filter((file) => file.endsWith('.ibifxpreset')).sort()) {
    const text = await readFile(resolve(factory, name), 'utf8');
    presets.push({ file: name, name: text.match(/^preset (.+)$/m)?.[1] ?? name, text });
  }
  await writeFile(resolve(destination, 'factory-presets.json'), JSON.stringify(presets) + '\n');
  // Identidade do motor e hash de cada arquivo servido. A interface compara a
  // identidade no início da sessão; scripts/verify-dist.mjs confere os hashes.
  const build = JSON.parse(module.UTF8ToString(module._ibifx_build_info()));
  const files = {};
  for (const name of ['ibifx-core.mjs', 'ibifx-presets.mjs', 'processor.js', 'gear-catalog.json',
    'factory-presets.json', ...cabinets]) {
    files[name] = createHash('sha256').update(await readFile(resolve(destination, name))).digest('hex');
  }
  await writeFile(resolve(destination, 'build-manifest.json'), JSON.stringify({ ...build, files }, null, 2) + '\n');
  console.info(`Áudio WASM preparado a partir de ${source}`);
} catch (error) {
  console.error(`Não foi possível preparar o áudio: ${error.message}`);
  console.error('Compile o alvo ibifx_web antes de iniciar. Veja docs/webassembly.md.');
  process.exitCode = 1;
}
