import { useEffect, useState } from 'react';
import type { AudioSession, Levels } from './contract';

// Fonte do espectro para quem desenha (o gráfico do Studio EQ). O App
// registra a sessão ao ligar o áudio; sem sessão, não há espectro.
let current: AudioSession | null = null;
const listeners = new Set<() => void>();

export function setAnalysisSession(session: AudioSession | null) {
  current = session;
  for (const listener of listeners) listener();
}

// Centro de cada banda de 1/6 de oitava, como OutputAnalyzer::bandCenter.
export const spectrumBandHz = (band: number) => 20 * 2 ** (band / 6);

// Lê o espectro ~15 vezes por segundo enquanto enabled. A queda é lenta
// (~20 dB/s) para dar tempo de ler; a subida é imediata.
export function useSpectrum(enabled: boolean) {
  const [bands, setBands] = useState<number[] | null>(null);
  const [session, setSession] = useState(current);
  useEffect(() => {
    const update = () => setSession(current);
    listeners.add(update);
    return () => { listeners.delete(update); };
  }, []);
  useEffect(() => {
    if (!enabled || !session) { setBands(null); return; }
    let alive = true, busy = false;
    const timer = window.setInterval(() => {
      if (busy) return;
      busy = true;
      session.readSpectrum().then((next) => {
        if (!alive || !next) return;
        setBands((previous) => previous && previous.length === next.length
          ? next.map((value, i) => Math.max(value, previous[i] - 1.4)) : next);
      }, () => {}).finally(() => { busy = false; });
    }, 66);
    return () => { alive = false; window.clearInterval(timer); };
  }, [enabled, session]);
  return bands;
}

// Medidores da sessão (loudness e redução de ganho) para as artes que os
// mostram. O App publica a cada leitura; só quem assina redesenha.
let levels: Levels = { input: 0, output: 0 };
const levelListeners = new Set<(next: Levels) => void>();

export function publishLevels(next: Levels) {
  levels = next;
  for (const listener of levelListeners) listener(next);
}

export function useLevels() {
  const [current, setCurrent] = useState(levels);
  useEffect(() => {
    levelListeners.add(setCurrent);
    setCurrent(levels);
    return () => { levelListeners.delete(setCurrent); };
  }, []);
  return current;
}
