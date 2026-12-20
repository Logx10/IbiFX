import { useCallback, useEffect, useRef, useState } from 'react';
import { createAudioSession, defaultControls, type AudioSession, type ControlId, type Levels } from './audio/engine';
import logo from '../../../assets/brand/ibifx-logo.png';
import { GearBrowser } from './gear/GearBrowser';
import { createRigItem } from './gear/catalog';
import type { RigUpdate } from './audio/rig';

function LevelMeter({ label, value }: { label: string; value: number }) {
  return <div className="level-meter">
    <span>{label}</span>
    <meter aria-label={`Nível de ${label.toLowerCase()}`} min={0} max={100} low={65} high={90} optimum={40} value={value} />
  </div>;
}

export function App() {
  const [controls, setControls] = useState(defaultControls);
  const [items, setItems] = useState(() => [createRigItem('amp.brit-800', 'main-amp'), createRigItem('cab.factory.brit-4x12', 'main-cab')]);
  const [phase, setPhase] = useState<'idle' | 'starting' | 'running' | 'stopping' | 'error'>('idle');
  const [message, setMessage] = useState('Conecte sua guitarra e encontre seu som.');
  const [sampleRate, setSampleRate] = useState<number | null>(null);
  const [levels, setLevels] = useState<Levels>({ input: 0, output: 0 });
  const session = useRef<AudioSession | null>(null);
  const mounted = useRef(false);
  const busy = phase === 'starting' || phase === 'stopping';
  const locked = busy || phase === 'running';

  useEffect(() => {
    mounted.current = true;
    return () => {
      mounted.current = false;
      void session.current?.stop();
      session.current = null;
    };
  }, []);

  useEffect(() => {
    if (phase !== 'running') return;
    const timer = window.setInterval(() => {
      if (session.current) setLevels(session.current.readLevels());
    }, 50);
    return () => window.clearInterval(timer);
  }, [phase]);

  async function stop(error?: string) {
    const current = session.current;
    session.current = null;
    setPhase('stopping');
    try {
      await current?.stop();
    } catch (cause) {
      error = cause instanceof Error ? cause.message : 'Não foi possível encerrar a sessão de áudio.';
    } finally {
      if (mounted.current) {
        setLevels({ input: 0, output: 0 });
        setSampleRate(null);
        setPhase(error ? 'error' : 'idle');
        setMessage(error ?? 'Áudio parado. Seu rig está pronto para a próxima sessão.');
      }
    }
  }

  async function start() {
    setPhase('starting');
    setMessage('Preparando seu rig e solicitando acesso à entrada de áudio…');
    try {
      const current = await createAudioSession({ controls, items, onError: (error) => void stop(error) });
      // Se a tela foi desmontada durante a permissão do microfone, libera tudo.
      if (!mounted.current) { await current.stop(); return; }
      session.current = current;
      setSampleRate(current.sampleRate);
      setPhase('running');
      setMessage('Áudio ativo. Ajuste os controles enquanto toca.');
    } catch (error) {
      if (!mounted.current) return;
      setPhase('error');
      setMessage(error instanceof Error ? error.message : 'Não foi possível iniciar o áudio.');
    }
  }

  function changeControl(id: ControlId, value: number) {
    setControls((previous) => ({ ...previous, [id]: value }));
    session.current?.setControl(id, value);
  }

  const updateItem = useCallback((instanceId: string, changes: RigUpdate) => {
    setItems((previous) => previous.map((item) => item.instanceId === instanceId
      ? { ...item, ...changes, values: { ...item.values, ...changes.values }, bypassed: changes.bypassed ?? item.bypassed } : item));
    for (const [key, value] of Object.entries(changes.values ?? {})) session.current?.setParameter(instanceId, key, value);
    if (changes.bypassed !== undefined) session.current?.setBypassed(instanceId, changes.bypassed);
  }, []);

  return <div className="app-shell">
    <header className="app-header">
      <a className="brand" href="./" aria-label="IbiFX — início"><img src={logo} alt="IbiFX" /></a>
      <h1>Meu rig <span>EXPERIMENTAL</span></h1>
      <div className="header-transport">
        <span className={`audio-state ${phase === 'running' ? 'is-live' : ''}`}><i />{phase === 'running' ? `${sampleRate ? sampleRate / 1000 : '—'} kHz · Ao vivo` : busy ? 'Preparando…' : 'Áudio desligado'}</span>
        <button className={`power-button ${phase === 'running' ? 'is-active' : ''}`} disabled={busy} onClick={() => phase === 'running' ? void stop() : void start()}>
          <span aria-hidden="true">⏻</span>{phase === 'starting' ? 'Iniciando…' : phase === 'stopping' ? 'Parando…' : phase === 'running' ? 'Parar áudio' : 'Iniciar áudio'}
        </button>
      </div>
    </header>

    <main>
      <GearBrowser items={items} onItemsChange={setItems} onUpdate={updateItem} locked={locked} disabled={busy} />
    </main>

    <footer className="app-dock">
      <div className="io-control"><LevelMeter label="IN" value={levels.input} /><input type="range" aria-label="Ganho de entrada" min={-24} max={12} step={1} value={controls.gain} disabled={busy} onChange={(event) => changeControl('gain', Number(event.target.value))} /><output>{controls.gain} dB</output></div>
      <label className="low-cut-control">HP<input type="range" aria-label="Corte de graves" min={20} max={250} step={5} value={controls.lowCut} disabled={busy} onChange={(event) => changeControl('lowCut', Number(event.target.value))} /><output>{controls.lowCut} Hz</output></label>
      <span className={phase === 'error' ? 'transport-message has-error' : 'transport-message'} role="status">{message}</span>
      <div className="io-control"><LevelMeter label="OUT" value={levels.output} /><input type="range" aria-label="Ganho de saída" min={-24} max={12} step={1} value={controls.output} disabled={busy} onChange={(event) => changeControl('output', Number(event.target.value))} /><output>{controls.output} dB</output></div>
    </footer>
  </div>;
}
