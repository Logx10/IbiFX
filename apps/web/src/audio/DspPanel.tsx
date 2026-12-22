import { useEffect, useState } from 'react';
import type { AudioSession, DspStats } from './contract';
import { flatItems, type RigItem } from './rig';
import { itemName } from '../gear/catalog';

const ms = (value: number | null) => value === null ? 'Indisponível' : value.toFixed(3).replace('.', ',') + ' ms';

export function DspPanel({ session, items }: { session: AudioSession | null; items: RigItem[] }) {
  const [open, setOpen] = useState(false);
  const [profiling, setProfiling] = useState(false);
  // A medição por equipamento custa um pouco; só liga com o painel aberto.
  useEffect(() => {
    const tools = session?.tools;
    if (!tools || !open || !profiling) return;
    void tools.run({ action: 'profile', enabled: true }).catch(() => {});
    return () => { void tools.run({ action: 'profile', enabled: false }).catch(() => {}); };
  }, [session, open, profiling]);
  const names = new Map(flatItems(items).map((item) => [item.instanceId, itemName(item)]));
  const [mode, setMode] = useState(2);
  const [seconds, setSeconds] = useState(10);
  useEffect(() => {
    session?.setBypassPolicy(mode, seconds);
  }, [session, mode, seconds]);
  const [stats, setStats] = useState<DspStats | null>(null);

  useEffect(() => {
    setStats(null);
    if (!open || !session) return;
    let active = true;
    const request = () => session.requestStats((data) => { if (active) setStats(data); });
    request();
    const timer = window.setInterval(request, 500);
    return () => { active = false; window.clearInterval(timer); };
  }, [open, session]);

  return <>
    <button className="dsp-button" popoverTarget="dsp-panel" aria-label="Desempenho DSP">DSP</button>
    <section id="dsp-panel" popover="auto" aria-labelledby="dsp-title"
      onToggle={(event) => setOpen(event.currentTarget.matches(':popover-open'))}>
      <div className="dsp-heading">
        <h2 id="dsp-title">Desempenho DSP</h2>
        <button popoverTarget="dsp-panel" popoverTargetAction="hide" aria-label="Fechar painel DSP">×</button>
      </div>
      {!session ? <p>Inicie o áudio para acompanhar os blocos e as estimativas de latência deste dispositivo.</p>
        : !stats ? <p>Aguardando o motor de áudio…</p>
        : <>
          <dl>
            <dt>Taxa de amostragem</dt><dd>{session.sampleRate.toLocaleString('pt-BR')} Hz</dd>
            <dt>Último bloco</dt><dd>{stats.frames ? stats.frames + ' frames' : 'Aguardando'}</dd>
            <dt>Prazo do bloco</dt><dd>{ms(stats.budgetMs)}</dd>
            <dt>Blocos recebidos</dt><dd>{stats.blocks.toLocaleString('pt-BR')}</dd>
            <dt>Falhas de processamento</dt><dd>{stats.failedBlocks ?? 'Indisponível'}</dd>
            {stats.overBudget !== undefined && <>
              <dt>Acima do prazo</dt><dd>{stats.overBudget}</dd>
              <dt>Tempo médio</dt><dd>{ms(stats.averageMs ?? null)}</dd>
              <dt>P95 / P99</dt><dd>{ms(stats.p95Ms ?? null)} / {ms(stats.p99Ms ?? null)}</dd>
            </>}
          </dl>
          {session.tools && <>
            <label className="dsp-profile"><input type="checkbox" checked={profiling} onChange={(event) => setProfiling(event.target.checked)} />
              Medir o custo de cada equipamento</label>
            {profiling && stats.modules && <ol className="dsp-modules">
              {[...stats.modules].sort((a, b) => b.ms - a.ms).map(({ instanceId, ms: cost }) => <li key={instanceId}>
                <span>{names.get(instanceId) ?? instanceId}</span>
                <meter min={0} max={stats.budgetMs ?? 2.67} value={cost} />
                <output>{ms(cost)}</output>
              </li>)}
            </ol>}
          </>}
          <h3>Latência declarada pelo DSP</h3>
          <p>{stats.latencySamples} amostras · {ms(stats.latencySamples * 1000 / session.sampleRate)}</p>
          <h3>{session.backend === 'native' ? 'Buffers do dispositivo' : 'Estimativas do navegador'}</h3>
          <dl>
            <dt>Entrada</dt><dd>{ms(stats.inputMs)}</dd>
            {session.backend === 'wasm' && <><dt>Base do contexto</dt><dd>{ms(stats.baseMs)}</dd></>}
            <dt>Saída</dt><dd>{ms(stats.outputMs)}</dd>
          </dl>
        </>}
      <fieldset className="dsp-bypass">
        <legend>Bypass</legend>
        <select aria-label="Modo de bypass" value={mode} onChange={(event) => setMode(Number(event.target.value))}>
          <option value={0}>Hard · imediato</option>
          <option value={1}>Smooth · rampa de 5 ms</option>
          <option value={2}>Trails · caudas de delay e reverb</option>
        </select>
        {mode === 2 && <label>Limite da cauda
          <input type="range" min="1" max="30" value={seconds} onChange={(event) => setSeconds(Number(event.target.value))} />
          <output>{seconds} s</output>
        </label>}
      </fieldset>
      {session?.backend !== 'native' && <p className="dsp-note">A versão web não mede o tempo de processamento, a carga por módulo, os prazos perdidos ou as interrupções do driver.</p>}
    </section>
  </>;
}
