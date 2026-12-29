import { useEffect, useState } from 'react';
import type { GuitarPiece, GuitarState, GuitarTake, ToolCommand } from './contract';
import { clock, offsetKey } from './useStudio';

// Botões da guitarra gravada: gravar, escolher a tomada, atraso e exportar.
export function GuitarControls({ guitar, speed, disabled, selected, run, changeSpeed, reveal }: {
  guitar: GuitarState; speed: number; disabled: boolean; selected: GuitarPiece | null;
  run: (command: ToolCommand) => Promise<unknown>; changeSpeed: (speed: number) => Promise<void>; reveal: (path: string) => void;
}) {
  const { takes, pieces, recording, listen, offsetMs, export: job } = guitar;
  const fits = pieces.length > 0 && Math.abs(guitar.speed - speed) < 1e-6;
  const idle = !recording && !disabled;
  // Descartar vale para uma tomada: a do pedaço escolhido ou a única que toca.
  const playing = new Set(pieces.map((piece) => piece.take));
  const discard = selected?.take ?? (playing.size === 1 ? pieces[0].take : null);
  // O controle anda solto; o motor recebe cada valor e responde depois.
  const [offset, setOffset] = useState(offsetMs);
  useEffect(() => setOffset(offsetMs), [offsetMs]);

  async function choose(next: GuitarTake) {
    if (Math.abs(next.speed - speed) > 1e-6) await changeSpeed(next.speed);
    // Com um pedaço escolhido, a tomada entra só nele.
    const only = selected && next.speed === speed && next.from <= selected.start && next.to >= selected.end;
    await run({ action: 'guitar', command: 'place', take: next.id, ...(only ? { piece: selected.id } : {}) });
  }

  return <div className="practice-guitar" role="group" aria-label="Guitarra gravada">
    <button type="button" className={recording ? 'is-recording' : undefined} disabled={disabled}
      title="Grava a guitarra seca junto com a música. Com um trecho repetindo, cada volta vira uma tomada. (R)"
      onClick={() => void run({ action: 'guitar', command: recording ? 'stop' : 'record' })}>
      {recording ? `■ Parar ${clock(guitar.recorded)}` : '● Gravar guitarra'}</button>
    {takes.length > 0 && <>
      <button type="button" aria-pressed={listen} disabled={!idle} title="Toca a guitarra gravada no lugar da sua, com os pedais e o amp de agora (M)"
        onClick={() => void run({ action: 'guitar', command: 'listen', enabled: !listen })}>Ouvir gravada</button>
      <div className="practice-takes" role="group" aria-label="Tomadas">
        {takes.map((entry) => <button key={entry.id} type="button" aria-pressed={selected ? entry.id === selected.take : playing.has(entry.id)} disabled={!idle}
          aria-label={`Tomada ${entry.id}`}
          title={`Tomada ${entry.id}: ${clock(entry.start)} a ${clock(entry.end)}${entry.speed === 1 ? '' : `, a ${Math.round(entry.speed * 100)}%`}`}
          onClick={() => void choose(entry)}>{entry.id}</button>)}
      </div>
      <div className="practice-edit" role="group" aria-label="Editar a guitarra">
        <button type="button" disabled={!idle || !fits} title="Corta no cursor (C)" onClick={() => void run({ action: 'guitar', command: 'split' })}>Cortar</button>
        <button type="button" disabled={!idle || !selected} title="Apaga o pedaço escolhido (Delete)"
          onClick={() => selected && void run({ action: 'guitar', command: 'erase', piece: selected.id })}>Apagar</button>
        <button type="button" disabled={!idle || !guitar.canUndo} aria-label="Desfazer" title="Desfazer" onClick={() => void run({ action: 'guitar', command: 'undo' })}>↶</button>
        <button type="button" disabled={!idle || !guitar.canRedo} aria-label="Refazer" title="Refazer" onClick={() => void run({ action: 'guitar', command: 'redo' })}>↷</button>
        <button type="button" disabled={!idle || discard === null} title="Tira a tomada inteira da lista. O arquivo gravado continua na pasta."
          onClick={() => discard !== null && void run({ action: 'guitar', command: 'remove', take: discard })}>Descartar{discard === null ? '' : ` ${discard}`}</button>
      </div>
      <label className="practice-offset" title="Se a guitarra soar atrasada em relação à música, aumente. Se soar adiantada, diminua.">Adiantar
        <input type="range" min={-100} max={200} step={1} value={offset} disabled={!idle}
          onChange={(event) => {
            const ms = Number(event.target.value);
            setOffset(ms);
            localStorage.setItem(offsetKey, String(ms));
            void run({ action: 'guitar', command: 'offset', ms });
          }} />
        <output>{offset} ms</output>
      </label>
      <div className="practice-export" role="group" aria-label="Exportar">
        {job?.running
          ? <><span>Exportando {Math.round(job.progress * 100)}%</span>
            <button type="button" onClick={() => void run({ action: 'guitar', command: 'cancelExport' })}>Cancelar</button></>
          : <><span>Exportar</span>
            <button type="button" disabled={!idle || !fits} title="Guitarra, música e bateria num arquivo .wav"
              onClick={() => void run({ action: 'guitar', command: 'export', kind: 'mix' })}>Mistura</button>
            <button type="button" disabled={!idle || !fits} title="Só a guitarra, com o timbre de agora, do tamanho da música"
              onClick={() => void run({ action: 'guitar', command: 'export', kind: 'guitar' })}>Só a guitarra</button>
            {job?.file && <button type="button" onClick={() => reveal(job.file)}>Mostrar arquivo</button>}</>}
      </div>
      {job?.error && <span className="practice-export-error" role="alert">{job.error}</span>}
    </>}
  </div>;
}
