import { useEffect, useState } from 'react';
import type { StudioTools, TunerReading } from './contract';

const inTune = 3;

// Afinador grande, para ler com a guitarra no colo. Liga a análise ao abrir
// e desliga ao fechar: o YIN custa CPU na thread de áudio.
export function TunerPanel({ tools, onClose }: { tools: StudioTools; onClose: () => void }) {
  const [muted, setMuted] = useState(true);
  const [reading, setReading] = useState<TunerReading | null>(null);

  useEffect(() => {
    void tools.run({ action: 'tuner', enabled: true, muted }).catch(() => {});
  }, [tools, muted]);

  useEffect(() => {
    let active = true, busy = false;
    const timer = window.setInterval(() => {
      if (busy) return;
      busy = true;
      tools.tuner().then((next) => { if (active) setReading(next); }, () => {}).finally(() => { busy = false; });
    }, 60);
    return () => {
      active = false;
      window.clearInterval(timer);
      void tools.run({ action: 'tuner', enabled: false, muted: false }).catch(() => {});
    };
  }, [tools]);

  useEffect(() => {
    const close = (event: KeyboardEvent) => { if (event.key === 'Escape') onClose(); };
    window.addEventListener('keydown', close);
    return () => window.removeEventListener('keydown', close);
  }, [onClose]);

  const valid = !!reading?.valid;
  const cents = valid ? reading!.cents : 0;
  const tuned = valid && Math.abs(cents) <= inTune;
  const note = valid ? reading!.note.replace(/-?\d+$/, '') : '·';
  const octave = valid ? reading!.note.match(/-?\d+$/)?.[0] : '';
  return <section className="tuner-panel" role="dialog" aria-label="Afinador" data-tuned={tuned}>
    <header><h2>Afinador</h2><button type="button" aria-label="Fechar afinador" onClick={onClose}>×</button></header>
    <div className={valid ? 'tuner-note' : 'tuner-note is-idle'} aria-live="polite">{note}<small>{octave}</small></div>
    <div className="tuner-meter" aria-hidden="true">
      <span className="tuner-zone" />
      {[-50, -25, 0, 25, 50].map((mark) => <i key={mark} style={{ left: `${50 + mark}%` }} />)}
      <b style={{ left: `${50 + Math.max(-50, Math.min(50, cents))}%`, opacity: valid ? 1 : 0.25 }} />
    </div>
    <p className="tuner-detail">{valid ? `${reading!.hz.toFixed(1).replace('.', ',')} Hz · ${cents > 0 ? '+' : ''}${Math.round(cents)} cents`
      : 'Toque uma corda solta'}{tuned ? ' · afinada' : ''}</p>
    <label className="tuner-mute"><input type="checkbox" checked={muted} onChange={(event) => setMuted(event.target.checked)} />
      Silenciar a saída enquanto afina</label>
  </section>;
}
