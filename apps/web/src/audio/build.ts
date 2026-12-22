// Identidade de um build do motor: versão do IbiFX, formato de preset e hash
// do catálogo. A interface conhece a do motor que foi empacotado junto
// (manifest.ts) e recusa outro: catálogo, faixas de controle e formato de
// preset precisam bater. Ver docs/web-distribution.md.
export type BuildInfo = { engine: string; presetFormat: number; catalogHash: string };

const describe = (build: BuildInfo) => `${build.engine} · formato ${build.presetFormat} · catálogo ${build.catalogHash}`;

// Nulo quando bate; senão, a mensagem para a pessoa.
export function buildMismatch(actual: Partial<BuildInfo> | null | undefined, expected: BuildInfo): string | null {
  if (actual?.engine === expected.engine && actual.presetFormat === expected.presetFormat
    && actual.catalogHash === expected.catalogHash) return null;
  const found = actual?.engine ? describe(actual as BuildInfo) : 'desconhecido';
  return `A interface e o motor de áudio vêm de builds diferentes (interface ${describe(expected)}; motor ${found}). `
    + 'Recarregue a página sem cache ou instale a mesma versão dos dois.';
}
