import { useRef, useState, type PointerEvent } from 'react';
import { clock, type Studio } from './useStudio';

const pickups = ['Original', 'Single → humbucker', 'Humbucker → single'];
const speeds = [0.5, 0.6, 0.7, 0.8, 0.9, 1];

// Prática: faixa de apoio com trecho A–B, metrônomo, loop de DI, gravação da
// sessão e simulação de captador. Tudo roda no motor nativo; a tela só manda
// comandos e lê o estado.
export function PracticePanel({ studio, onClose }: { studio: Studio; onClose: () => void }) {
  const { practice, run, loadTrack, error } = studio;
  const fileInput = useRef<HTMLInputElement>(null);
  const [markA, setMarkA] = useState<number | null>(null);
  const [loading, setLoading] = useState(false);
  const [stretching, setStretching] = useState<number | null>(null);
  const taps = useRef<number[]>([]);
  if (!practice) return null;
  const { track, loop, diLoop, drums } = practice;
  const length = track?.seconds ?? 0;
  const percent = (seconds: number) => `${length ? Math.min(100, (seconds / length) * 100) : 0}%`;
  const hasLoop = loop.end > loop.start && length > 0;

  function seek(event: PointerEvent<HTMLDivElement>) {
    if (!length) return;
    const box = event.currentTarget.getBoundingClientRect();
    void run({ action: 'seek', seconds: Math.max(0, Math.min(length, ((event.clientX - box.left) / box.width) * length)) });
  }
  function markB() {
    if (markA === null || practice!.position <= markA) return;
    void run({ action: 'loop', start: markA, end: practice!.position, enabled: true });
  }
  function tap() {
    const now = performance.now();
    taps.current = [...taps.current.filter((at) => now - at < 3000), now].slice(-5);
    if (taps.current.length < 2) return;
    const gaps = taps.current.slice(1).map((at, index) => at - taps.current[index]);
    const bpm = Math.round(60000 / (gaps.reduce((sum, gap) => sum + gap, 0) / gaps.length));
    if (bpm >= 30 && bpm <= 300) void run({ action: 'bpm', bpm });
  }
  // Recalcular a faixa leva até um ou dois segundos: o botão escolhido fica
  // marcado enquanto isso.
  async function changeSpeed(speed: number) {
    setStretching(speed);
    await run({ action: 'speed', speed });
    setStretching(null);
  }
  async function choose(file: File | undefined) {
    if (!file) return;
    setLoading(true);
    setMarkA(null);
    await loadTrack(file);
    setLoading(false);
  }

  return <section className="practice-panel" aria-label="Prática">
    <header>
      <h2>Prática</h2>
      {error && <p className="practice-error" role="alert">{error}</p>}
      <button type="button" aria-label="Fechar prática" onClick={onClose}>×</button>
    </header>

    <div className="practice-track">
      <div className="practice-title">
        <button type="button" disabled={loading} onClick={() => fileInput.current?.click()}>{loading ? 'Abrindo…' : track ? 'Trocar faixa' : 'Escolher faixa .wav'}</button>
        <input ref={fileInput} type="file" accept=".wav,audio/wav" hidden aria-label="Faixa de prática"
          onChange={(event) => { void choose(event.target.files?.[0]); event.target.value = ''; }} />
        <span title={track?.name}>{track ? track.name : 'Toque junto com uma música: escolha um .wav.'}</span>
      </div>
      <div className="practice-transport">
        <button type="button" className="practice-play" disabled={!track && !practice.metronome && !practice.drums?.enabled} aria-label={practice.playing ? 'Pausar' : 'Tocar'}
          onClick={() => void run({ action: practice.playing ? 'pause' : 'play' })}>{practice.playing ? '❚❚' : '▶'}</button>
        <button type="button" disabled={!track} aria-label="Voltar ao início do trecho"
          onClick={() => void run({ action: 'seek', seconds: loop.enabled && hasLoop ? loop.start : 0 })}>⏮</button>
        <span className="practice-clock">{clock(practice.position)} / {clock(length)}</span>
        <div className="practice-timeline" role="slider" aria-label="Posição na faixa" aria-valuemin={0} aria-valuemax={Math.round(length)}
          aria-valuenow={Math.round(practice.position)} aria-valuetext={clock(practice.position)} tabIndex={track ? 0 : -1}
          data-empty={!track} onPointerDown={seek}
          onKeyDown={(event) => {
            if (!track || (event.key !== 'ArrowLeft' && event.key !== 'ArrowRight')) return;
            void run({ action: 'seek', seconds: Math.max(0, Math.min(length, practice.position + (event.key === 'ArrowLeft' ? -5 : 5))) });
          }}>
          {hasLoop && <span className="practice-loop" data-enabled={loop.enabled}
            style={{ left: percent(loop.start), width: `calc(${percent(loop.end)} - ${percent(loop.start)})` }} />}
          {markA !== null && !hasLoop && <span className="practice-mark" style={{ left: percent(markA) }}>A</span>}
          <span className="practice-head" style={{ left: percent(practice.position) }} />
        </div>
        <div className="practice-ab" role="group" aria-label="Trecho A–B">
          <button type="button" disabled={!track} onClick={() => { setMarkA(practice.position); }}>Marcar A</button>
          <button type="button" disabled={markA === null || practice.position <= markA} onClick={markB}>Marcar B</button>
          <button type="button" aria-pressed={loop.enabled} disabled={!hasLoop}
            onClick={() => void run({ action: 'loop', start: loop.start, end: loop.end, enabled: !loop.enabled })}>Repetir</button>
          <button type="button" disabled={!hasLoop && markA === null}
            onClick={() => { setMarkA(null); if (hasLoop) void run({ action: 'loop', start: 0, end: 0, enabled: false }); }}>Limpar</button>
        </div>
        <label className="practice-volume">Faixa
          <input type="range" min={0} max={1} step={0.01} value={practice.volume} disabled={!track}
            onChange={(event) => void run({ action: 'volume', volume: Number(event.target.value) })} />
        </label>
        <div className="practice-speed" role="group" aria-label="Velocidade da faixa" title="Mais devagar, sem mudar o tom">
          <span>Velocidade</span>
          {speeds.map((speed) => {
            const current = Math.abs((stretching ?? practice.speed ?? 1) - speed) < 0.001;
            return <button key={speed} type="button" aria-pressed={current} disabled={!track || stretching !== null}
              onClick={() => { if (!current) void changeSpeed(speed); }}>{Math.round(speed * 100)}%</button>;
          })}
        </div>
      </div>
    </div>

    <div className="practice-columns">
      <section aria-label="Metrônomo">
        <h3>Metrônomo</h3>
        <div className="practice-row">
          <button type="button" aria-pressed={practice.metronome}
            onClick={() => void run({ action: 'metronome', enabled: !practice.metronome, volume: practice.metronomeVolume })}>
            {practice.metronome ? 'Ligado' : 'Desligado'}</button>
          <button type="button" aria-label="Menos 1 BPM" onClick={() => void run({ action: 'bpm', bpm: Math.max(30, Math.round(practice.bpm) - 1) })}>−</button>
          <output className="practice-bpm">{Math.round(practice.bpm)}<small>BPM</small></output>
          <button type="button" aria-label="Mais 1 BPM" onClick={() => void run({ action: 'bpm', bpm: Math.min(300, Math.round(practice.bpm) + 1) })}>+</button>
          <button type="button" title="Toque no ritmo da música" onClick={tap}>Tap</button>
        </div>
        <label className="practice-volume">Clique
          <input type="range" min={0} max={1} step={0.01} value={practice.metronomeVolume}
            onChange={(event) => void run({ action: 'metronome', enabled: practice.metronome, volume: Number(event.target.value) })} />
        </label>
        {drums && <div className="practice-drums" role="group" aria-label="Bateria">
          <div className="practice-row">
            <button type="button" aria-pressed={drums.enabled}
              onClick={() => void run({ action: 'drums', enabled: !drums.enabled, style: drums.style, volume: drums.volume })}>
              Bateria {drums.enabled ? 'ligada' : 'desligada'}</button>
            <select aria-label="Ritmo da bateria" value={drums.style}
              onChange={(event) => void run({ action: 'drums', enabled: drums.enabled, style: Number(event.target.value), volume: drums.volume })}>
              {drums.styles.map((name, index) => <option key={name} value={index}>{name}</option>)}
            </select>
          </div>
          <label className="practice-volume">Bateria
            <input type="range" min={0} max={1} step={0.01} value={drums.volume}
              onChange={(event) => void run({ action: 'drums', enabled: drums.enabled, style: drums.style, volume: Number(event.target.value) })} />
          </label>
        </div>}
      </section>

      <section aria-label="Loop de DI">
        <h3>Loop de DI <small>timbre sem tocar</small></h3>
        <div className="practice-row">
          {diLoop.state === 'recording'
            ? <button type="button" className="is-recording" onClick={() => void run({ action: 'diLoop', command: 'stopRecord' })}>■ Parar {clock(diLoop.recorded)}</button>
            : <button type="button" onClick={() => void run({ action: 'diLoop', command: 'record' })}>● Gravar DI</button>}
          <button type="button" disabled={diLoop.state === 'empty' || diLoop.state === 'recording'}
            onClick={() => void run({ action: 'diLoop', command: diLoop.state === 'playing' ? 'stop' : 'play' })}>
            {diLoop.state === 'playing' ? 'Parar' : 'Tocar'}</button>
          <button type="button" aria-pressed={diLoop.loop} onClick={() => void run({ action: 'diLoop', command: 'loop', loop: !diLoop.loop })}>Repetir</button>
          <button type="button" disabled={diLoop.state === 'empty'} onClick={() => void run({ action: 'diLoop', command: 'clear' })}>Descartar</button>
        </div>
        <p className="practice-note">{diLoop.state === 'empty' ? 'Grave um riff e ajuste o timbre ouvindo ele em loop.'
          : diLoop.state === 'playing' ? `Tocando ${clock(diLoop.playhead)} de ${clock(diLoop.take)} no lugar da guitarra.`
          : diLoop.state === 'recording' ? 'Gravando a guitarra seca…' : `Take de ${clock(diLoop.take)} pronto.`}</p>
      </section>

      <section aria-label="Sessão">
        <h3>Sessão</h3>
        <div className="practice-row">
          <button type="button" className={practice.recording.session ? 'is-recording' : undefined}
            onClick={() => void run({ action: 'record', kind: 'session', on: !practice.recording.session })}>
            {practice.recording.session ? `■ Parar ${clock(practice.recording.seconds)}` : '● Gravar tudo'}</button>
        </div>
        <p className="practice-note">Grava o que você ouve: guitarra, faixa e clique.</p>
        <label className="practice-select">Captador
          <select value={practice.pickup} onChange={(event) => void run({ action: 'pickup', mode: Number(event.target.value) })}>
            {pickups.map((name, index) => <option key={name} value={index}>{name}</option>)}
          </select>
        </label>
      </section>
    </div>
  </section>;
}
