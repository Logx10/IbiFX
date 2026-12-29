// Ponte com o IbiFX Studio (apps/studio): a mesma página, dentro de uma janela
// nativa, com o áudio no motor C++. O programa expõe duas funções antes do
// primeiro script da página; fora dele elas não existem e a página usa o WASM.
import type { FileKind, NativeBridge } from './native.ts';

type HostFunction = (...args: string[]) => Promise<string>;
type HostWindow = { ibifxNative?: HostFunction; ibifxStoreFile?: HostFunction; ibifxReveal?: (path: string) => Promise<boolean>;
  ibifxSavePreset?: HostFunction };

function hostFunctions(scope: unknown = globalThis) {
  const { ibifxNative, ibifxStoreFile, ibifxReveal, ibifxSavePreset } = scope as HostWindow;
  return typeof ibifxNative === 'function' && typeof ibifxStoreFile === 'function'
    ? { native: ibifxNative, store: ibifxStoreFile, reveal: ibifxReveal, savePreset: ibifxSavePreset } : null;
}

export const isDesktopHost = (scope?: unknown) => hostFunctions(scope) !== null;

function unwrap(text: string): unknown {
  const reply = JSON.parse(text) as { result?: unknown; error?: string };
  if (reply.error !== undefined) throw new Error(reply.error);
  return reply.result;
}

// O host atende um pedido por vez, na ordem de chegada, na thread da janela.
export async function openDesktopBridge(scope?: unknown): Promise<NativeBridge> {
  const host = hostFunctions(scope);
  if (!host) throw new Error('Esta página não está no IbiFX Studio.');
  return {
    async request(command) { return unwrap(await host.native(JSON.stringify(command))); },
    async close() {},
  };
}

// Dentro do plugin a mesma página vive na janela do DAW: o som é da pista.
export const isPluginHost = (scope: unknown = globalThis) =>
  isDesktopHost(scope) && typeof (scope as { ibifxPlugin?: unknown }).ibifxPlugin === 'function';

// Em blocos: String.fromCharCode com o arquivo inteiro estoura a pilha.
async function base64(file: Blob): Promise<string> {
  const bytes = new Uint8Array(await file.arrayBuffer());
  let binary = '';
  for (let at = 0; at < bytes.length; at += 0x8000) binary += String.fromCharCode(...bytes.subarray(at, at + 0x8000));
  return btoa(binary);
}

// O WebView entrega o conteúdo do arquivo, não o caminho. O host guarda uma
// cópia no cache do usuário e devolve o caminho para o motor. O arquivo vai
// em partes de 4 MB: uma faixa de prática pode ter centenas de MB.
export const uploadChunk = 4 * 1024 * 1024;

// Onde cada arquivo já guardado ficou: trocar a cadeia não o envia de novo.
const storedPaths = new WeakMap<File, string>();

// O NAM ou a IR que o projeto do DAW usa, de volta para a tela. O host só
// entrega o que está na pasta de arquivos do plugin; fora dela, fica o nome.
export async function restoreDesktopFile(path: string, load: typeof fetch = fetch): Promise<File> {
  const base = path.split(/[\\/]/).pop() ?? path;
  const reply = await load(`./arquivos-do-rig/${encodeURIComponent(base)}`).catch(() => null);
  const file = new File(reply?.ok ? [await reply.blob()] : [], base.replace(/^[0-9a-f]{16}-/, ''));
  storedPaths.set(file, path);
  return file;
}

export async function storeDesktopFile(file: File, kind: FileKind, scope?: unknown): Promise<string> {
  const known = storedPaths.get(file);
  if (known) return known;
  const host = hostFunctions(scope);
  if (!host) throw new Error('Esta página não está no IbiFX Studio.');
  let path: unknown = null;
  for (let at = 0; at === 0 || at < file.size; at += uploadChunk) {
    const last = at + uploadChunk >= file.size;
    const meta = JSON.stringify({ name: file.name, kind, first: at === 0, last });
    path = unwrap(await host.store(meta, await base64(file.slice(at, at + uploadChunk))));
    if (last) break;
  }
  storedPaths.set(file, path as string);
  return path as string;
}

// Mostra uma gravação no Finder ou no Explorer; falso fora do Studio.
export async function revealDesktopFile(path: string, scope?: unknown): Promise<boolean> {
  const host = hostFunctions(scope);
  return host?.reveal ? !!(await host.reveal(path)) : false;
}

// O WebView não baixa arquivos: o Studio grava o preset na pasta do usuário
// e devolve onde ficou.
export async function saveDesktopPreset(fileName: string, text: string, scope?: unknown): Promise<string> {
  const host = hostFunctions(scope);
  if (!host?.savePreset) throw new Error('Esta versão do IbiFX Studio não salva presets.');
  return unwrap(await host.savePreset(fileName, text)) as string;
}
