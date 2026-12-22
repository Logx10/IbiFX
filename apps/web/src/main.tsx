import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import { App } from './App';
import { isDesktopHost, openDesktopBridge, revealDesktopFile, storeDesktopFile } from './audio/desktop';
import { WebAssemblyAudioEngine } from './audio/engine';
import { packagedBuild } from './audio/manifest';
import { NativeAudioEngine } from './audio/native';
import './styles.css';

// No IbiFX Studio o áudio roda no motor C++; no navegador, no WASM.
const engine = isDesktopHost()
  ? new NativeAudioEngine(() => openDesktopBridge(), (file, kind) => storeDesktopFile(file, kind), packagedBuild,
    (path) => revealDesktopFile(path))
  : new WebAssemblyAudioEngine(packagedBuild);

createRoot(document.getElementById('root')!).render(
  <StrictMode><App engine={engine} /></StrictMode>,
);
