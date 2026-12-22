import manifest from '../../public/audio/build-manifest.json';
import type { BuildInfo } from './build';

// Gerado por prepare:audio a partir do próprio WASM. Só o bundle importa
// este arquivo; os adaptadores recebem a identidade por parâmetro.
export const packagedBuild: BuildInfo = {
  engine: manifest.engine, presetFormat: manifest.presetFormat, catalogHash: manifest.catalogHash,
};
