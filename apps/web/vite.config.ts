import { readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { gzipSync } from 'node:zlib';
import { defineConfig, type Plugin } from 'vite';
import react from '@vitejs/plugin-react';

// Os GLBs das séries ficam em assets/gear/serie-*/models. Quase todo o peso é
// geometria sem compressão: com gzip caem a cerca de um terço. O pacote leva
// models/<série>/<id>.glb.gz e o modo 3D descomprime no navegador, sob demanda.
const gear = fileURLToPath(new URL('../../assets/gear', import.meta.url));
function gearModels(): { name: string; path: string }[] {
  return readdirSync(gear).filter((series) => series.startsWith('serie-')).flatMap((series) => {
    const folder = join(gear, series, 'models');
    try {
      return readdirSync(folder).filter((name) => name.endsWith('.glb')).map((name) => ({ name: `${series}/${name}`, path: join(folder, name) }));
    } catch { return []; }
  });
}

function compressedModels(): Plugin {
  const cache = new Map<string, Buffer>();
  const packed = (path: string) => {
    if (!cache.has(path)) cache.set(path, gzipSync(readFileSync(path), { level: 9 }));
    return cache.get(path)!;
  };
  return {
    name: 'ibifx-gear-models',
    configureServer(server) {
      server.middlewares.use((request, response, next) => {
        const match = /\/models\/([\w-]+\/[\w.-]+\.glb)\.gz(?:\?.*)?$/.exec(request.url ?? '');
        const model = match && gearModels().find((entry) => entry.name === match[1]);
        if (!model) return next();
        response.setHeader('Content-Type', 'application/gzip');
        response.end(packed(model.path));
      });
    },
    generateBundle() {
      for (const model of gearModels())
        this.emitFile({ type: 'asset', fileName: `models/${model.name}.gz`, source: packed(model.path) });
    },
  };
}

export default defineConfig({
  plugins: [react(), compressedModels()],
  base: './',
  // O chunk do 3D (three.js) passa de 500 kB, mas só baixa quando o 3D abre.
  build: { chunkSizeWarningLimit: 800 },
});
