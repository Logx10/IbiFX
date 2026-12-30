import { useEffect, useRef, useState } from 'react';
import { clock, type Studio } from './useStudio';
import { GuitarControls } from './GuitarControls';
import { practiceAction, practiceHelp, type PracticeAction } from './practiceKeys';
import { TrackWave, type ZoomControl } from './TrackWave';
import { snapToBeat } from './waveView';

// O número é o modo do motor (src/PickupSimulator.h).
const pickups: [number, string][] = [[0, 'Original'], [3, 'Single → humbucker da ponte'], [4, 'Single → humbucker do braço'],
  [1, 'Single → humbucker (simples)'], [2, 'Humbucker → single']];
const decibels = (value: number) => `${value > 0 ? '+' : ''}${value.toLocaleString('pt-BR')} dB`;
const speeds = [0.5, 0.6, 0.7, 0.8, 0.9, 1];

// Prática: faixa de apoio com trecho A–B, metrônomo, loop de DI, gravação da
// sessão e simulação de captador. Tudo roda no motor nativo; a tela só manda
// comandos e lê o estado.
export function PracticePanel({ studio, onClose }: { studio: Studio; onClose: () => void }) {
  const { practice, wave, takePeaks, tools, run, loadTrack, error } = studio;
  const fileInput = useRef<HTMLInputElement>(null);
  const [markA, setMarkA] = useState<number | null>(null);
  const [snap, setSnap] = useState(true);
  const [loading, setLoading] = useState(false);
  const [stretching, setStretching] = useState<number | null>(null);
  const taps = useRef<number[]>([]);
  const [chosen, setChosen] = useState<number | null>(null);
  const [help, setHelp] = useState(false);
  const zoom = useRef<ZoomControl>(null);
  // As teclas valem com a Prática aberta e uma música carregada, e passam na
  // frente das do resto do app (R, L e espaço têm outro uso fora daqui).
  const act = useRef<(action: PracticeAction) => void>(() => {});
  const ready = !!practice?.track;
  useEffect(() => {
    const press = (event: KeyboardEvent) => {
      const { target } = event;
      const slider = target instanceof HTMLInputElement && target.type === 'range';
      if (target instanceof HTMLElement && !slider && (target.isContentEditable || ['INPUT', 'TEXTAREA', 'SELECT'].includes(target.tagName))) return;
      const action = practiceAction(event);
      if (!action || (!ready && action !== 'help' && action !== 'escape')) return;
      // Setas e Home movem o controle deslizante que está em foco; Enter aciona o botão.
      if (slider && /^(Arrow|Home)/.test(event.key)) return;
      if (event.key === 'Enter' && target instanceof HTMLButtonElement) return;
      event.preventDefault();
      event.stopPropagation();
      // Segurar a tecla só repete o que anda aos poucos.
      if (event.repeat && !['back', 'forward', 'barBack', 'barForward', 'zoomIn', 'zoomOut', 'undo', 'redo'].includes(action)) return;
      act.current(action);
    };
    window.addEventListener('keydown', press, true);
    return () => window.removeEventListener('keydown', press, true);
  }, [ready]);
  if (!practice) return null;
  const { track, loop, diLoop, drums } = practice;
  const length = track?.seconds ?? 0;
  // Mexer na posição no meio da gravação tiraria a tomada do tempo.
  const recording = practice.guitar?.recording ?? false;
  const counting = practice.countIn?.left ?? 0;
  const hasLoop = loop.end > loop.start && length > 0;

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
  const guitar = practice.guitar;
  const piece = guitar?.pieces.find((entry) => entry.id === chosen) ?? null;
  act.current = (action) => void onKey(action);
  async function onKey(action: PracticeAction) {
    if (action === 'help') { setHelp(!help); return; }
    if (action === 'escape') {
      if (help) setHelp(false); else if (piece) setChosen(null); else onClose();
      return;
    }
    if (action === 'zoomIn') zoom.current?.zoom(0.5);
    else if (action === 'zoomOut') zoom.current?.zoom(2);
    else if (action === 'zoomFit') zoom.current?.toggleFit();
    else if (action === 'metronome') await run({ action: 'metronome', enabled: !practice!.metronome, volume: practice!.metronomeVolume });
    else if (action === 'record') { if (guitar && !loading && stretching === null) await run({ action: 'guitar', command: recording ? 'stop' : 'record' }); }
    else if (action === 'play') await run({ action: practice!.playing ? 'pause' : 'play' });
    // Daqui em diante, nada se mexe no meio de uma gravação.
    else if (recording) return;
    else if (action === 'start') await run({ action: 'seek', seconds: loop.enabled && hasLoop ? loop.start : 0 });
    else if (action === 'loop') { if (hasLoop) await run({ action: 'loop', start: loop.start, end: loop.end, enabled: !loop.enabled }); }
    else if (action === 'markIn' || action === 'markOut') await mark(action === 'markIn' ? 'start' : 'end');
    else if (action === 'back' || action === 'forward' || action === 'barBack' || action === 'barForward') {
      const step = (60 / practice!.bpm) * (action.startsWith('bar') ? 4 : 1) * (action === 'back' || action === 'barBack' ? -1 : 1);
      const now = await position();
      await run({ action: 'seek', seconds: Math.min(Math.max(now + step, 0), length) });
    } else if (!guitar) return;
    else if (action === 'listen') await run({ action: 'guitar', command: 'listen', enabled: !guitar.listen });
    else if (action === 'undo' || action === 'redo') await run({ action: 'guitar', command: action });
    else if (action === 'split') await run({ action: 'guitar', command: 'split' });
    else if (action === 'trimStart' || action === 'trimEnd') await run({ action: 'guitar', command: 'trimHere', edge: action === 'trimStart' ? 'start' : 'end' });
    else if (action === 'erase') { if (piece) { await run({ action: 'guitar', command: 'erase', piece: piece.id }); setChosen(null); } }
    else if (action === 'takeUp' || action === 'takeDown') {
      const target = piece ?? guitar.pieces.find((entry) => entry.start <= practice!.position && practice!.position < entry.end);
      if (!target) return;
      const fits = guitar.takes.filter((take) => take.speed === guitar.speed && take.from <= target.start + 1e-6 && take.to >= target.end - 1e-6);
      const at = fits.findIndex((take) => take.id === target.take);
      const next = fits[(at + (action === 'takeUp' ? -1 : 1) + fits.length) % fits.length];
      if (next && next.id !== target.take) await run({ action: 'guitar', command: 'place', take: next.id, piece: target.id });
    }
  }
  // A posição da tela pode estar 250 ms atrás: pergunta ao motor.
  async function position() {
    return (await tools?.practice().catch(() => null))?.position ?? practice!.position;
  }
  // I e O: uma borda do trecho no cursor. A outra fica onde estava ou, se não
  // houver trecho, espera a próxima tecla.
  async function mark(edge: 'start' | 'end') {
    const grid = snap && track?.tempo?.steady ? { bpm: practice!.bpm, first: practice!.firstBeat ?? 0 } : null;
    const at = snapToBeat(await position(), grid, length);
    if (edge === 'start' && !(hasLoop && loop.end > at)) { setMarkA(at); return; }
    const start = edge === 'start' ? at : markA !== null && markA < at ? markA : hasLoop && loop.start < at ? loop.start : 0;
    const end = edge === 'start' ? loop.end : at;
    if (end - start < 0.1) return;
    setMarkA(null);
    await run({ action: 'loop', start, end, enabled: true });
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
      <button type="button" className="practice-keys-button" aria-pressed={help} title="Atalhos do teclado (?)" onClick={() => setHelp(!help)}>Atalhos</button>
      <button type="button" aria-label="Fechar prática" onClick={onClose}>×</button>
    </header>

    {help && <div className="practice-keys" role="group" aria-label="Atalhos do teclado">
      {practiceHelp(/Mac/.test(navigator.platform)).map(({ title, keys }) => <section key={title}>
        <h3>{title}</h3>
        <dl>{keys.map(([key, what]) => <div key={key} style={{ display: 'contents' }}><dt>{key}</dt><dd>{what}</dd></div>)}</dl>
      </section>)}
    </div>}

    <div className="practice-track">
      <div className="practice-title">
        <button type="button" disabled={loading || recording} onClick={() => fileInput.current?.click()}>{loading ? 'Abrindo…' : track ? 'Trocar faixa' : 'Escolher música'}</button>
        <input ref={fileInput} type="file" accept=".wav,.mp3,.flac,audio/wav,audio/mpeg,audio/flac" hidden aria-label="Faixa de prática"
          onChange={(event) => { void choose(event.target.files?.[0]); event.target.value = ''; }} />
        <span title={track?.name}>{track ? track.name : 'Toque junto com uma música: escolha um .mp3, .flac ou .wav.'}</span>
      </div>
      <div className="practice-transport">
        <button type="button" className="practice-play" disabled={!track && !practice.metronome && !practice.drums?.enabled} aria-label={practice.playing ? 'Pausar' : 'Tocar'}
          onClick={() => void run({ action: practice.playing ? 'pause' : 'play' })}>{practice.playing ? '❚❚' : '▶'}</button>
        <button type="button" disabled={!track || recording} aria-label="Voltar ao início do trecho"
          onClick={() => void run({ action: 'seek', seconds: loop.enabled && hasLoop ? loop.start : 0 })}>⏮</button>
        <span className="practice-clock" aria-live="off">{counting ? `Entra em ${counting}…` : `${clock(practice.position)} / ${clock(length)}`}</span>
        {practice.countIn && <button type="button" aria-pressed={practice.countIn.enabled} title="Quatro cliques antes de a música entrar"
          onClick={() => void run({ action: 'countIn', enabled: !practice.countIn!.enabled })}>Contagem</button>}
        <div className="practice-ab" role="group" aria-label="Trecho A–B">
          <button type="button" disabled={!track} onClick={() => { setMarkA(practice.position); }}>Marcar A</button>
          <button type="button" disabled={recording || markA === null || practice.position <= markA} onClick={markB}>Marcar B</button>
          <button type="button" aria-pressed={loop.enabled} disabled={!hasLoop || recording}
            onClick={() => void run({ action: 'loop', start: loop.start, end: loop.end, enabled: !loop.enabled })}>Repetir</button>
          <button type="button" disabled={recording || (!hasLoop && markA === null)}
            onClick={() => { setMarkA(null); if (hasLoop) void run({ action: 'loop', start: 0, end: 0, enabled: false }); }}>Limpar</button>
          {track?.tempo?.steady && <button type="button" aria-pressed={snap} title="O trecho arrastado começa e termina em cima de uma batida"
            onClick={() => setSnap(!snap)}>Prender nas batidas</button>}
        </div>
        <label className="practice-volume">Faixa
          <input type="range" min={0} max={1} step={0.01} value={practice.volume} disabled={!track}
            onChange={(event) => void run({ action: 'volume', volume: Number(event.target.value) })} />
        </label>
        <TrackWave practice={practice} wave={wave} takePeaks={takePeaks} snap={snap} markA={markA} selected={chosen} onSelect={setChosen} zoomRef={zoom} run={run} />
        <div className="practice-speed" role="group" aria-label="Velocidade da faixa" title="Mais devagar, sem mudar o tom">
          <span>Velocidade</span>
          {speeds.map((speed) => {
            const current = Math.abs((stretching ?? practice.speed ?? 1) - speed) < 0.001;
            return <button key={speed} type="button" aria-pressed={current} disabled={!track || stretching !== null || recording}
              onClick={() => { if (!current) void changeSpeed(speed); }}>{Math.round(speed * 100)}%</button>;
          })}
        </div>
        {practice.guitar && track && <GuitarControls guitar={practice.guitar} speed={practice.speed} disabled={loading || stretching !== null}
          selected={piece} run={run} changeSpeed={changeSpeed} reveal={(path) => void tools?.reveal(path)} />}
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
          <button type="button" aria-label="Metade do BPM" disabled={practice.bpm / 2 < 30} onClick={() => void run({ action: 'bpm', bpm: practice.bpm / 2 })}>÷2</button>
          <button type="button" aria-label="Dobro do BPM" disabled={practice.bpm * 2 > 300} onClick={() => void run({ action: 'bpm', bpm: practice.bpm * 2 })}>×2</button>
          <button type="button" disabled={!track} title="Clique quando ouvir o tempo 1 do compasso"
            onClick={() => void run({ action: 'downbeat' })}>Tempo 1 aqui</button>
        </div>
        {track?.tempo && <p className="practice-note">{track.tempo.steady
          ? `Música em ${Math.round(track.tempo.bpm)} BPM. Se o clique ficar no dobro ou na metade, use ÷2 ou ×2.`
          : `Cerca de ${Math.round(track.tempo.bpm)} BPM, mas o andamento varia: o clique pode sair do lugar.`}</p>}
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
            {pickups.map(([mode, name]) => <option key={mode} value={mode}>{name}</option>)}
          </select>
        </label>
        {practice.pickup > 0 && practice.pickupTone !== undefined && practice.pickupLevel !== undefined && <>
          <label className="practice-volume">Brilho
            <input type="range" min={-6} max={6} step={0.5} value={practice.pickupTone} aria-label="Brilho do captador"
              onChange={(event) => void run({ action: 'pickup', mode: practice.pickup, tone: Number(event.target.value) })} />
            <output>{decibels(practice.pickupTone)}</output>
          </label>
          <label className="practice-volume">Volume
            <input type="range" min={-6} max={6} step={0.5} value={practice.pickupLevel} aria-label="Volume do captador"
              onChange={(event) => void run({ action: 'pickup', mode: practice.pickup, level: Number(event.target.value) })} />
            <output>{decibels(practice.pickupLevel)}</output>
          </label>
          {practice.pickup >= 3 && <p className="practice-note">Na guitarra, use só o captador {practice.pickup === 3 ? 'da ponte' : 'do braço'}, com o tone aberto.</p>}
        </>}
      </section>
    </div>
  </section>;
}
