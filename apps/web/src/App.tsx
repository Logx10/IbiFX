import { useCallback, useEffect, useRef, useState } from 'react';
import { defaultControls, validateRig, type AudioEngine, type AudioSession, type ControlId, type Levels, type Loudness, type PresetScene } from './audio/contract';
import { PresetBar } from './audio/PresetBar';
import { loadPresetConverter, presetFileName, structureKey } from './audio/presets';
import { itemName } from './gear/catalog';
import logo from '../../../assets/brand/ibifx-logo.png';
import { DspPanel } from './audio/DspPanel';
import { MeterRate } from './gear/display/LiveDisplay';
import { GearBrowser } from './gear/GearBrowser';
import { createRigItem } from './gear/catalog';
import { flatItems, needsFile, rigKey, updateDeep, withEngineState, type RigItem, type RigUpdate } from './audio/rig';
import { clock, useStudio } from './audio/useStudio';
import { TunerPanel } from './audio/TunerPanel';
import { PracticePanel } from './audio/PracticePanel';
import { isDesktopHost, saveDesktopPreset } from './audio/desktop';
import { useWebMidi } from './audio/useWebMidi';
import { PresetBrowser } from './audio/PresetBrowser';
import { LivePanel } from './audio/LivePanel';
import { loadRecent, rememberPreset, type PresetEntry } from './audio/presetLibrary';
import { publishLevels, setAnalysisSession } from './audio/analysis';

type FactoryPreset = { file: string; name: string; text: string };
// Retrato do rig para saber se há alterações desde o último abrir ou salvar.
const snapshotOf = (items: RigItem[]) => JSON.stringify(items);

function LevelMeter({ label, value }: { label: string; value: number }) {
  return <div className="level-meter">
    <span>{label}</span>
    <meter aria-label={`Nível de ${label.toLowerCase()}`} min={0} max={100} low={65} high={90} optimum={40} value={value} />
  </div>;
}

// Loudness da saída (LUFS, BS.1770): curto prazo em destaque, integrado e
// true peak ao lado. Clicar zera o integrado e o pico, para medir um trecho.
const lufsText = (value?: number) => value === undefined || value < -70 ? '—' : value.toFixed(1).replace('-', '−');
function LoudnessReadout({ loudness, onReset }: { loudness?: Loudness; onReset?: () => void }) {
  const hot = loudness !== undefined && loudness.truePeak > -1;
  return <button type="button" className="loudness-readout" disabled={!onReset} onClick={onReset}
    title="Loudness da saída (BS.1770). Clique para zerar o integrado e o pico."
    aria-label={`Loudness: curto prazo ${lufsText(loudness?.shortTerm)} LUFS, integrado ${lufsText(loudness?.integrated)} LUFS, true peak ${lufsText(loudness?.truePeak)} dBTP. Zerar.`}>
    <strong>{lufsText(loudness?.shortTerm)}<small>LUFS</small></strong>
    <span>I {lufsText(loudness?.integrated)}</span>
    <span data-hot={hot}>TP {lufsText(loudness?.truePeak)}</span>
  </button>;
}

// Teclas de atalho só fora de campos de texto e listas.
const typing = (target: EventTarget | null) => target instanceof HTMLElement
  && (target.isContentEditable || ['INPUT', 'TEXTAREA', 'SELECT'].includes(target.tagName));

export function App({ engine }: { engine: AudioEngine }) {
  const [controls, setControls] = useState(defaultControls);
  const [items, setItems] = useState<RigItem[]>(() => [createRigItem('amp.brit-800', 'main-amp'), createRigItem('cab.factory.brit-4x12-closed', 'main-cab')]);
  // Preset em uso. As cenas valem enquanto a estrutura for a da gravação.
  const [preset, setPreset] = useState<{ name: string; outputDb: number; scenes: PresetScene[]; structure: string }>(
    () => ({ name: 'Meu rig', outputDb: 0, scenes: [], structure: '' }));
  const [factory, setFactory] = useState<PresetEntry[]>([]);
  const [recent, setRecent] = useState(loadRecent);
  const [browsing, setBrowsing] = useState(false);
  const [liveMode, setLiveMode] = useState(false);
  const exitLive = useCallback(() => setLiveMode(false), []);
  const [baseline, setBaseline] = useState(() => snapshotOf(items));
  const [rigGeneration, setRigGeneration] = useState(0);
  const [sceneMask, setSceneMask] = useState(0);
  const [activeScene, setActiveScene] = useState<number | null>(null);
  const [armed, setArmed] = useState(false);
  const presetScenes = preset.structure === structureKey(items) ? preset.scenes : [];
  const [phase, setPhase] = useState<'idle' | 'starting' | 'running' | 'stopping' | 'error'>('idle');
  const [message, setMessage] = useState('Conecte sua guitarra e clique em Iniciar áudio.');
  const [sampleRate, setSampleRate] = useState<number | null>(null);
  const [levels, setLevels] = useState<Levels>({ input: 0, output: 0 });
  const [live, setLive] = useState<AudioSession | null>(null);
  // O gráfico do Studio EQ lê o espectro da sessão ligada.
  useEffect(() => { setAnalysisSession(live); return () => setAnalysisSession(null); }, [live]);
  const [panel, setPanel] = useState<'tuner' | 'practice' | null>(null);
  const [lastTake, setLastTake] = useState<string | null>(null);
  const [midiOn, setMidiOn] = useState(false);
  const session = useRef<AudioSession | null>(null);
  const mounted = useRef(false);
  // Rig que o motor está tocando e a estrutura das cenas dele.
  const appliedKey = useRef('');
  const engineStructure = useRef('');
  const applying = useRef(false);
  const itemsRef = useRef(items);
  itemsRef.current = items;
  const [applyTick, setApplyTick] = useState(0);
  const busy = phase === 'starting' || phase === 'stopping';
  const running = phase === 'running';
  const studio = useStudio(running ? live : null);
  const practice = studio.practice;
  const tools = studio.tools;
  const desktop = isDesktopHost();
  // No plugin quem toca e grava é o DAW: a tela só mostra e ajusta o rig.
  const hosted = !!engine.attach;
  const lastEdit = useRef(0);

  useEffect(() => {
    mounted.current = true;
    return () => {
      mounted.current = false;
      void session.current?.stop();
      session.current = null;
    };
  }, []);

  useEffect(() => {
    fetch('./audio/factory-presets.json').then((response) => response.ok ? response.json() : [])
      .then((list: FactoryPreset[]) => {
        if (mounted.current) setFactory(list.map((entry) => ({ id: `f:${entry.file}`, source: 'factory', name: entry.name, text: entry.text })));
      }, () => {});
  }, []);

  useEffect(() => {
    if (!running) return;
    const timer = window.setInterval(() => {
      if (!session.current) return;
      const next = session.current.readLevels();
      setLevels(next);
      publishLevels(next);
    }, 50);
    return () => window.clearInterval(timer);
  }, [running]);

  // Uma cena muda valores e bypass no motor: a tela lê de volta quando o
  // motor terminar de aplicar, para knobs e pedais mostrarem o som real.
  const syncScene = useCallback(async () => {
    const current = session.current;
    for (let tries = 0; current && tries < 20; tries++) {
      const state = await current.getState().catch(() => null);
      if (!state || current !== session.current) return;
      if (!state.pending) { setItems((previous) => withEngineState(previous, state.items)); return; }
      await new Promise((resolve) => window.setTimeout(resolve, 25));
    }
  }, []);

  // O Studio troca a cena por MIDI no motor e só avisa a tela.
  useEffect(() => {
    const changed = (event: Event) => { setActiveScene((event as CustomEvent<number>).detail); void syncScene(); };
    window.addEventListener('ibifx-scene', changed);
    return () => window.removeEventListener('ibifx-scene', changed);
  }, []);

  const applySolo = (current: AudioSession, list: RigItem[]) => {
    for (const item of list) if (item.solo) current.setSolo(item.instanceId, true);
  };

  async function stop(error?: string) {
    const current = session.current;
    session.current = null;
    setLive(null);
    setPanel(null);
    setPhase('stopping');
    setArmed(false);
    try {
      // As cenas gravadas durante a sessão continuam no preset.
      const scenes = current && !error ? await current.getScenes().catch(() => null) : null;
      if (scenes) setPreset((previous) => ({ ...previous, scenes, structure: engineStructure.current }));
      await current?.stop();
    } catch (cause) {
      error = cause instanceof Error ? cause.message : 'Não foi possível encerrar a sessão de áudio.';
    } finally {
      if (mounted.current) {
        setLevels({ input: 0, output: 0 });
        publishLevels({ input: 0, output: 0 });
        setSampleRate(null);
        setPhase(error ? 'error' : 'idle');
        setMessage(error ?? 'Áudio parado. Seu rig está pronto para a próxima sessão.');
      }
    }
  }

  // Plugin: a tela assume o rig que já está tocando.
  async function attach() {
    if (!engine.attach) return;
    setPhase('starting');
    try {
      const { session: current, rig } = await engine.attach((error) => void stop(error));
      if (!mounted.current) { await current.stop(); return; }
      session.current = current;
      const structure = structureKey(rig.items);
      setItems(rig.items);
      setControls(rig.controls);
      setPreset({ name: rig.name, outputDb: rig.outputDb, scenes: rig.scenes, structure });
      setBaseline(snapshotOf(rig.items));
      setRigGeneration((value) => value + 1);
      appliedKey.current = rigKey(rig.items);
      engineStructure.current = structure;
      setLive(current);
      setSceneMask((await current.getState()).sceneMask);
      setActiveScene(null);
      setSampleRate(current.sampleRate);
      setPhase('running');
      setMessage(rig.problem ? `O rig deste projeto não abriu: ${rig.problem}. Ele continua guardado no projeto até você montar outro.`
        : 'O som vem da pista do DAW, e o rig é salvo junto com o projeto.');
    } catch (error) {
      if (!mounted.current) return;
      setPhase('error');
      setMessage(error instanceof Error ? error.message : 'Não foi possível falar com o plugin.');
    }
  }
  const attachRef = useRef(attach);
  attachRef.current = attach;
  useEffect(() => {
    if (!hosted) return;
    const reopen = () => void attachRef.current();
    reopen();
    // O DAW abriu outro projeto ou preset com a tela aberta.
    window.addEventListener('ibifx-rig', reopen);
    return () => window.removeEventListener('ibifx-rig', reopen);
  }, [hosted]);

  // A automação do DAW gira os botões: a tela acompanha, menos o que a pessoa
  // está mexendo agora.
  useEffect(() => {
    if (!hosted || !live) return;
    let reading = false;
    const timer = window.setInterval(() => {
      if (reading || performance.now() - lastEdit.current < 500) return;
      reading = true;
      void live.getState().then((state) => {
        if (state.pending || performance.now() - lastEdit.current < 500) return;
        setItems((previous) => withEngineState(previous, state.items));
        const tidy = (value: number) => Math.round(value * 100) / 100;
        setControls((previous) => (Object.keys(previous) as ControlId[]).some((id) => Math.abs(previous[id] - state.controls[id]) > 0.01)
          ? { gain: tidy(state.controls.gain), lowCut: tidy(state.controls.lowCut), output: tidy(state.controls.output) } : previous);
      }, () => {}).finally(() => { reading = false; });
    }, 150);
    return () => window.clearInterval(timer);
  }, [hosted, live]);

  useEffect(() => { if (hosted && live) live.setName?.(preset.name); }, [hosted, live, preset.name]);

  async function start(list = items) {
    if (hosted) return attach();
    setPhase('starting');
    setMessage('Preparando seu rig e solicitando acesso à entrada de áudio…');
    const scenes = preset.structure === structureKey(list) ? preset.scenes : [];
    try {
      const current = await engine.start({ controls, items: list, outputDb: preset.outputDb, scenes,
        onError: (error) => void stop(error) });
      // Se a tela foi desmontada durante a permissão do microfone, libera tudo.
      if (!mounted.current) { await current.stop(); return; }
      session.current = current;
      appliedKey.current = rigKey(list);
      engineStructure.current = structureKey(list);
      applySolo(current, list);
      setLive(current);
      setSceneMask((await current.getState()).sceneMask);
      setActiveScene(null);
      setSampleRate(current.sampleRate);
      setPhase('running');
      setMessage('Áudio ativo. Monte e ajuste o rig enquanto toca.');
    } catch (error) {
      if (!mounted.current) return;
      setPhase('error');
      setMessage(error instanceof Error ? error.message : 'Não foi possível iniciar o áudio.');
    }
  }

  // Trocar a cadeia com o áudio ligado: o app remonta o rig na mesma sessão
  // (afinador, faixa e loop de DI continuam); no navegador, a sessão reinicia.
  async function applyRig() {
    const current = session.current;
    if (!current || applying.current) return;
    const list = itemsRef.current;
    const key = rigKey(list);
    if (key === appliedKey.current) return;
    try {
      validateRig({ controls, items: list, onError() {} });
    } catch (error) {
      setMessage(`${error instanceof Error ? error.message : String(error)} O áudio segue com o rig anterior.`);
      return;
    }
    applying.current = true;
    try {
      const structure = structureKey(list);
      const scenes = structure === engineStructure.current ? await current.getScenes().catch(() => [])
        : structure === preset.structure ? preset.scenes : [];
      if (current.rebuild) {
        if (scenes.length && structure === engineStructure.current)
          setPreset((previous) => ({ ...previous, scenes, structure }));
        await current.rebuild({ controls, items: list, outputDb: preset.outputDb, scenes, name: preset.name });
        appliedKey.current = key;
        if (structure !== engineStructure.current) setActiveScene(null);
        engineStructure.current = structure;
        applySolo(current, list);
        setSceneMask((await current.getState()).sceneMask);
        setMessage('Rig atualizado.');
      } else {
        await stop();
        await start(list);
      }
    } catch (error) {
      setMessage(`Não foi possível trocar o rig: ${error instanceof Error ? error.message : String(error)}`);
      appliedKey.current = key;
    } finally {
      applying.current = false;
      if (rigKey(itemsRef.current) !== key) setApplyTick((tick) => tick + 1);
    }
  }

  const currentKey = rigKey(items);
  useEffect(() => {
    if (!running || currentKey === appliedKey.current) return;
    const timer = window.setTimeout(() => void applyRig(), 200);
    return () => window.clearTimeout(timer);
    // applyRig lê o estado mais novo pelos refs.
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [currentKey, running, applyTick]);

  function changeControl(id: ControlId, value: number) {
    lastEdit.current = performance.now();
    setControls((previous) => ({ ...previous, [id]: value }));
    session.current?.setControl(id, value);
  }

  async function openPresetText(text: string, fallbackName: string, remember = false) {
    try {
      const opened = (await loadPresetConverter()).open(text);
      setItems(opened.items);
      setBaseline(snapshotOf(opened.items));
      if (remember) setRecent(rememberPreset(opened.name || fallbackName, text));
      setRigGeneration((value) => value + 1);
      setPreset({ name: opened.name || fallbackName, outputDb: opened.outputDb,
        scenes: opened.scenes, structure: structureKey(opened.items) });
      const wanted = opened.files.map((entry) => {
        const owner = flatItems(opened.items).find((item) => item.instanceId === entry.instanceId);
        return `${entry.name}${owner ? ` (${itemName(owner)})` : ''}`;
      });
      if (phase === 'error') setPhase('idle');
      setMessage([`Preset ${opened.name} aberto${opened.scenes.length ? ` com ${opened.scenes.length} cena${opened.scenes.length > 1 ? 's' : ''}` : ''}.`,
        wanted.length ? `Escolha ${wanted.length > 1 ? 'os arquivos marcados com !' : 'o arquivo marcado com !'}: ${wanted.join(', ')}.` : '',
        ...opened.notes].filter(Boolean).join(' '));
    } catch (error) {
      setMessage(`Não foi possível abrir ${fallbackName}: ${error instanceof Error ? error.message : String(error)}`);
    }
  }

  async function savePreset() {
    try {
      const scenes = session.current ? await session.current.getScenes() : presetScenes;
      const text = (await loadPresetConverter()).save({ name: preset.name, outputDb: preset.outputDb, items, scenes });
      let where = '';
      if (desktop) where = await saveDesktopPreset(presetFileName(preset.name), text);
      else {
        const url = URL.createObjectURL(new Blob([text], { type: 'text/plain' }));
        const link = Object.assign(document.createElement('a'), { href: url, download: presetFileName(preset.name) });
        link.click();
        window.setTimeout(() => URL.revokeObjectURL(url), 1000);
      }
      setPreset((previous) => ({ ...previous, scenes, structure: structureKey(items) }));
      setBaseline(snapshotOf(items));
      setRecent(rememberPreset(preset.name, text));
      const lost = !session.current && preset.scenes.length > 0 && presetScenes.length === 0;
      setMessage(`Preset ${presetFileName(preset.name)} salvo${scenes.length ? ` com ${scenes.length} cena${scenes.length > 1 ? 's' : ''}` : ''}${where ? ` em ${where}` : ''}.`
        + (lost ? ' As cenas anteriores ficaram de fora porque a cadeia mudou.' : ''));
    } catch (error) {
      setMessage(`Não foi possível salvar o preset: ${error instanceof Error ? error.message : String(error)}`);
    }
  }

  async function chooseScene(index: number) {
    const current = session.current;
    if (!current) return;
    if (armed) {
      setArmed(false);
      if (await current.saveScene(index)) {
        setSceneMask((mask) => mask | (1 << index));
        setActiveScene(index);
        setMessage(`Som atual gravado na cena ${index + 1}. Program Change ${index} também chama esta cena.`);
      } else setMessage('Não foi possível gravar a cena agora. Tente de novo.');
    } else if (await current.setScene(index)) { setActiveScene(index); await syncScene(); }
  }

  // MIDI no navegador: Program Change chama a cena com aquele número; sem
  // números nas cenas, 0 a 3 chamam as cenas 1 a 4. No app, o motor cuida disso.
  useWebMidi(midiOn && running && !desktop, (program) => {
    const mapped = presetScenes.find((scene) => scene.midiProgram === program)?.index;
    const index = mapped ?? (presetScenes.some((scene) => scene.midiProgram >= 0) ? undefined : program);
    if (index !== undefined && index < 4 && (sceneMask & (1 << index))) void chooseScene(index);
  }, (error) => { setMidiOn(false); setMessage(error); });

  const savedScenes = running
    ? Array.from({ length: 4 }, (_, index) => (sceneMask & (1 << index))
      ? presetScenes.find((scene) => scene.index === index)?.name ?? '' : null)
    : Array.from({ length: 4 }, (_, index) => presetScenes.find((scene) => scene.index === index)?.name ?? null);

  const updateItem = useCallback((instanceId: string, changes: RigUpdate) => {
    lastEdit.current = performance.now();
    setItems((previous) => updateDeep(previous, instanceId, (item) =>
      ({ ...item, ...changes, values: { ...item.values, ...changes.values }, bypassed: changes.bypassed ?? item.bypassed })));
    for (const [key, value] of Object.entries(changes.values ?? {})) session.current?.setParameter(instanceId, key, value);
    if (changes.bypassed !== undefined) session.current?.setBypassed(instanceId, changes.bypassed);
    if (changes.solo !== undefined) session.current?.setSolo(instanceId, changes.solo);
  }, []);

  async function toggleTake() {
    if (!practice) return;
    const on = !practice.recording.take;
    if (await studio.run({ action: 'record', kind: 'take', on })) {
      if (on) { setLastTake(null); setMessage('Gravando a guitarra seca (DI) e o som processado.'); }
      else {
        const files = (await tools?.practice())?.recording.files ?? [];
        setLastTake(files[files.length - 1] ?? null);
        setMessage(`Gravação salva: ${files.map((file) => file.split(/[\\/]/).pop()).join(' e ')}.`);
      }
    }
  }

  async function toggleMetronome() {
    if (!practice) return;
    const enabled = !practice.metronome;
    await studio.run({ action: 'metronome', enabled, volume: practice.metronomeVolume });
    // Sem faixa, o metrônomo anda sozinho: liga e desliga o relógio junto.
    if (!practice.track) await studio.run({ action: enabled ? 'play' : 'pause' });
  }

  const startStop = () => running ? void stop() : void start();
  const keys = useRef({ toggleTake, practice, tools, chooseScene, sceneMask, armed, running });
  keys.current = { toggleTake, practice, tools, chooseScene, sceneMask, armed, running };
  useEffect(() => {
    const press = (event: KeyboardEvent) => {
      if (typing(event.target) || event.metaKey || event.ctrlKey || event.altKey) return;
      const { practice: state, tools: available } = keys.current;
      const key = event.key.toLowerCase();
      const scene = Number(event.key) - 1;
      // 1 a 4 chamam a cena (com Gravar armado, guardam nela).
      if (scene >= 0 && scene < 4 && keys.current.running) {
        if (keys.current.armed || (keys.current.sceneMask & (1 << scene))) void keys.current.chooseScene(scene);
      } else if (key === 'l') { setBrowsing(false); setLiveMode((on) => !on); }
      else if (key === 't' && available) setPanel((open) => open === 'tuner' ? null : 'tuner');
      else if (hosted) return; // o resto do teclado é do DAW
      else if (key === 'p' && available) setPanel((open) => open === 'practice' ? null : 'practice');
      else if (key === 'r' && available) void keys.current.toggleTake();
      else if (event.key === ' ' && available && state && (state.track || state.diLoop.state !== 'empty')) {
        event.preventDefault();
        void available.run(state.track ? { action: state.playing ? 'pause' : 'play' }
          : { action: 'diLoop', command: state.diLoop.state === 'playing' ? 'stop' : 'play' });
      }
    };
    window.addEventListener('keydown', press);
    return () => window.removeEventListener('keydown', press);
  }, [hosted]);

  const missing = flatItems(items).filter(needsFile);
  const dirty = snapshotOf(items) !== baseline;
  const toolTitle = (label: string, key: string) => !desktop ? `${label}: disponível no app IbiFX Studio`
    : !running ? `${label}: inicie o áudio` : `${label} (${key})`;

  return <div className="app-shell">
    <header className="app-header">
      <a className="brand" href="./" aria-label="IbiFX — início"><img src={logo} alt="IbiFX" /></a>
      <h1 className="sr-only">IbiFX</h1>
      <PresetBar name={preset.name} onRename={(name) => setPreset((previous) => ({ ...previous, name }))}
        onOpen={(file) => void file.text().then((text) => openPresetText(text, file.name.replace(/\.ibifxpreset$/i, ''), true))}
        onSave={() => void savePreset()} canOpen={!busy} busy={busy}
        onBrowse={() => { setLiveMode(false); setBrowsing(!browsing); }} browsing={browsing} dirty={dirty}
        scenes={savedScenes} activeScene={activeScene} live={running} armed={armed} onArm={setArmed}
        onScene={(index) => void chooseScene(index)}
        sceneHint={preset.scenes.length && !presetScenes.length ? 'As cenas do preset não valem mais: a cadeia mudou.' : undefined} />
      {!desktop && <button type="button" className="midi-button" aria-pressed={midiOn} disabled={!running}
        title={running ? 'Trocar cenas por Program Change' : 'Inicie o áudio para usar MIDI'} onClick={() => setMidiOn(!midiOn)}>MIDI</button>}
      <button type="button" className="live-button" aria-pressed={liveMode}
        title="Modo ao vivo: cenas grandes e pedais, sem editar a cadeia (L)"
        onClick={() => { setBrowsing(false); setLiveMode(!liveMode); }}>Ao vivo</button>
      <div className="header-transport">
        <span className={`audio-state ${running ? 'is-live' : ''}`}><i />{running ? `${sampleRate ? sampleRate / 1000 : '—'} kHz · ${hosted ? 'No DAW' : live?.backend === 'native' ? 'Motor nativo' : 'Navegador'}` : busy ? 'Preparando…' : 'Áudio desligado'}</span>
        <DspPanel session={running ? live : null} items={items} />
        {!(hosted && running) && <button className={`power-button ${running ? 'is-active' : ''}`} disabled={busy} onClick={startStop}
          title={missing.length && !running ? `Falta escolher: ${missing.map(itemName).join(', ')}` : undefined}>
          <span aria-hidden="true">⏻</span>{hosted ? 'Reconectar' : phase === 'starting' ? 'Iniciando…' : phase === 'stopping' ? 'Parando…' : running ? 'Parar áudio' : 'Iniciar áudio'}
        </button>}
      </div>
    </header>

    <main>
      <MeterRate.Provider value={sampleRate ?? 48000}>
        <GearBrowser key={rigGeneration} items={items} onItemsChange={setItems} onUpdate={updateItem} locked={busy || liveMode} disabled={busy} />
      </MeterRate.Provider>
      {liveMode && <LivePanel name={preset.name} scenes={savedScenes} activeScene={activeScene} running={running} items={items}
        onScene={(index) => void chooseScene(index)} onBypass={(id, bypassed) => updateItem(id, { bypassed })}
        onStart={() => void start()} onExit={exitLive} />}
      {browsing && <PresetBrowser factory={factory} recent={recent} current={preset.name} dirty={dirty ? preset.name : null}
        onOpen={(entry) => void openPresetText(entry.text, entry.name)} onSave={() => void savePreset()} onClose={() => setBrowsing(false)} />}
      {panel === 'tuner' && tools && <TunerPanel tools={tools} onClose={() => setPanel(null)} />}
      {panel === 'practice' && practice && <PracticePanel studio={studio} onClose={() => setPanel(null)} />}
    </main>

    <footer className="app-dock">
      <div className="io-control"><LevelMeter label="IN" value={levels.input} /><input type="range" aria-label="Ganho de entrada" min={-24} max={12} step={1} value={controls.gain} disabled={busy} onChange={(event) => changeControl('gain', Number(event.target.value))} /><output>{controls.gain} dB</output></div>
      <label className="low-cut-control">HP<input type="range" aria-label="Corte de graves" min={20} max={250} step={5} value={controls.lowCut} disabled={busy} onChange={(event) => changeControl('lowCut', Number(event.target.value))} /><output>{controls.lowCut} Hz</output></label>
      <div className="dock-tools" role="group" aria-label="Ferramentas">
        <button type="button" aria-pressed={panel === 'tuner'} disabled={!tools} title={toolTitle('Afinador', 'T')}
          onClick={() => setPanel(panel === 'tuner' ? null : 'tuner')}>Afinador</button>
        {!hosted && <>
        <button type="button" aria-pressed={!!practice?.metronome} disabled={!practice} title={toolTitle('Metrônomo', 'liga e desliga')}
          onClick={() => void toggleMetronome()}>♩ {Math.round(practice?.bpm ?? 120)}</button>
        <button type="button" aria-pressed={panel === 'practice'} disabled={!practice} title={toolTitle('Prática', 'P')}
          onClick={() => setPanel(panel === 'practice' ? null : 'practice')}>Prática{practice?.playing ? ' ▶' : ''}</button>
        <button type="button" className={practice?.recording.take ? 'dock-record is-recording' : 'dock-record'} disabled={!practice}
          title={toolTitle('Gravar DI e som processado', 'R')} onClick={() => void toggleTake()}>
          ● {practice?.recording.take ? clock(practice.recording.seconds) : 'Gravar'}</button>
        </>}
        {lastTake && tools && <button type="button" className="dock-link" onClick={() => void tools.reveal(lastTake)}>Mostrar</button>}
      </div>
      <span className={phase === 'error' ? 'transport-message has-error' : 'transport-message'} role="status">{studio.error ?? message}</span>
      <LoudnessReadout loudness={levels.loudness} onReset={live ? () => live.resetLoudness() : undefined} />
      <div className="io-control"><LevelMeter label="OUT" value={levels.output} /><input type="range" aria-label="Ganho de saída" min={-24} max={12} step={1} value={controls.output} disabled={busy} onChange={(event) => changeControl('output', Number(event.target.value))} /><output>{controls.output} dB</output></div>
    </footer>
  </div>;
}
