import { copyFile, mkdir, writeFile } from 'node:fs/promises';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { resolve } from 'node:path';

const root = fileURLToPath(new URL('../../../', import.meta.url));
// O caminho opcional é relativo à raiz do repositório, nunca ao terminal.
const source = resolve(root, process.env.IBIFX_WASM_DIR ?? 'build-wasm-release/web');
const destination = resolve(root, 'apps/web/public/audio');

await mkdir(destination, { recursive: true });
try {
  for (const name of ['ibifx-core.mjs', 'default-cabinet.wav', 'open-cabinet.wav']) {
    await copyFile(resolve(source, name), resolve(destination, name));
  }
  await copyFile(resolve(root, 'apps/web/processor.js'), resolve(destination, 'processor.js'));
  const { default: createModule } = await import(pathToFileURL(resolve(source, 'ibifx-core.mjs')).href);
  const module = await createModule();
  if (!module._ibifx_catalog_json) throw new Error('O WASM é antigo; recompile o alvo ibifx_web.');
  const pointer = module._ibifx_catalog_json();
  if (!pointer) throw new Error(module.UTF8ToString(module._ibifx_last_error()));
  const catalog = module.UTF8ToString(pointer);
  JSON.parse(catalog);
  await writeFile(resolve(destination, 'gear-catalog.json'), catalog + '\n');
  console.info(`Áudio WASM preparado a partir de ${source}`);
} catch (error) {
  console.error(`Não foi possível preparar o áudio: ${error.message}`);
  console.error('Compile o alvo ibifx_web antes de iniciar. Veja docs/webassembly.md.');
  process.exitCode = 1;
}
