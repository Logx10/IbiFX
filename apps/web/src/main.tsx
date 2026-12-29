import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import { App } from './App';
import { isDesktopHost, isPluginHost, openDesktopBridge, restoreDesktopFile, revealDesktopFile, storeDesktopFile } from './audio/desktop';
import { WebAssemblyAudioEngine } from './audio/engine';
import type { AudioEngine } from './audio/contract';
import { packagedBuild } from './audio/manifest';
import { NativeAudioEngine } from './audio/native';
import './styles.css';

// No IbiFX Studio e no plugin o áudio roda no motor C++; no navegador, no WASM.
const native = isDesktopHost()
  ? new NativeAudioEngine(() => openDesktopBridge(), (file, kind) => storeDesktopFile(file, kind), packagedBuild,
    (path) => revealDesktopFile(path))
  : null;
const engine: AudioEngine = !native ? new WebAssemblyAudioEngine(packagedBuild)
  : isPluginHost() ? { start: (options) => native.start(options),
    attach: (onError) => native.attachTo((path) => restoreDesktopFile(path), onError) }
    : native;

createRoot(document.getElementById('root')!).render(
  <StrictMode><App engine={engine} /></StrictMode>,
);
