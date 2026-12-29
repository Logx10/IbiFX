import { useCallback, useEffect, useRef, useState } from 'react';
import type { AudioSession, PracticeState, ToolCommand, Wave } from './contract';

const noWave: Wave = { peaks: [], levels: [] };

// Estado das ferramentas do app (prática, gravação, loop de DI), lido do
// motor a cada 250 ms enquanto a sessão roda. No navegador fica nulo.
export function useStudio(session: AudioSession | null) {
  const tools = session?.tools ?? null;
  const [practice, setPractice] = useState<PracticeState | null>(null);
  const [wave, setWave] = useState(noWave);
  const [error, setError] = useState<string | null>(null);
  const reading = useRef(false);

  const refresh = useCallback(async () => {
    if (!tools || reading.current) return;
    reading.current = true;
    try { setPractice(await tools.practice()); }
    catch { /* a sessão pode ter acabado entre um pedido e outro */ }
    finally { reading.current = false; }
  }, [tools]);

  useEffect(() => {
    setPractice(null);
    if (!tools) return;
    void refresh();
    const timer = window.setInterval(() => void refresh(), 250);
    return () => window.clearInterval(timer);
  }, [tools, refresh]);

  // O desenho da faixa só muda quando ela muda.
  const trackId = practice?.track ? practice.track.id ?? 0 : null;
  useEffect(() => {
    setWave(noWave);
    if (!tools || trackId === null) return;
    let current = true;
    tools.waveform().then((next) => { if (current) setWave(next); }, () => { /* sem desenho, a barra ainda funciona */ });
    return () => { current = false; };
  }, [tools, trackId]);

  const run = useCallback(async (command: ToolCommand) => {
    if (!tools) return false;
    try {
      await tools.run(command);
      setError(null);
      return true;
    } catch (cause) {
      setError(cause instanceof Error ? cause.message : String(cause));
      return false;
    } finally { void refresh(); }
  }, [tools, refresh]);

  const loadTrack = useCallback(async (file: File) => {
    if (!tools) return;
    try { await tools.loadTrack(file); setError(null); }
    catch (cause) { setError(cause instanceof Error ? cause.message : String(cause)); }
    finally { void refresh(); }
  }, [tools, refresh]);

  return { tools, practice, wave, error, run, loadTrack, clearError: () => setError(null) };
}

export type Studio = ReturnType<typeof useStudio>;

export function clock(seconds: number) {
  const whole = Math.max(0, seconds);
  const minutes = Math.floor(whole / 60);
  return `${minutes}:${Math.floor(whole % 60).toString().padStart(2, '0')}`;
}
