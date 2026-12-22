import { useRef } from 'react';
import { presetExtension } from './presets';

type Props = {
  name: string;
  onRename: (name: string) => void;
  onOpen: (file: File) => void;
  onSave: () => void;
  // Abre o navegador de presets; dirty marca alterações não salvas.
  onBrowse: () => void;
  browsing: boolean;
  dirty: boolean;
  canOpen: boolean;
  busy: boolean;
  // Cenas: nomes das salvas (vazio = livre), a ativa e se o áudio está ligado.
  scenes: (string | null)[];
  activeScene: number | null;
  live: boolean;
  armed: boolean;
  onArm: (armed: boolean) => void;
  onScene: (index: number) => void;
  sceneHint?: string;
};

// Preset em uso, abrir e salvar .ibifxpreset, e as quatro cenas. Com o áudio
// ligado, uma cena salva é chamada com um clique; "Gravar" seguido de um
// número guarda o som atual naquela cena.
export function PresetBar({ name, onRename, onOpen, onSave, onBrowse, browsing, dirty, canOpen, busy, scenes, activeScene, live, armed, onArm, onScene, sceneHint }: Props) {
  const input = useRef<HTMLInputElement>(null);
  return <div className="preset-bar">
    <button type="button" className="preset-browse" aria-pressed={browsing} disabled={!canOpen}
      title={canOpen ? 'Procurar presets' : 'Aguarde o áudio…'} onClick={onBrowse}>Presets</button>
    <label className="preset-name" data-dirty={dirty}><span className="sr-only">Nome do preset</span>
      <input value={name} maxLength={80} disabled={busy} onChange={(event) => onRename(event.target.value)} />
      {dirty && <i title="Alterações não salvas" aria-label="Alterações não salvas">●</i>}</label>
    <button type="button" disabled={!canOpen} title={canOpen ? 'Abrir um arquivo .ibifxpreset' : 'Aguarde o áudio…'}
      onClick={() => input.current?.click()}>Abrir…</button>
    <input ref={input} type="file" accept={presetExtension} hidden aria-label="Arquivo de preset"
      onChange={(event) => { const file = event.target.files?.[0]; event.target.value = ''; if (file) onOpen(file); }} />
    <button type="button" disabled={busy} title="Baixar o rig como .ibifxpreset" onClick={onSave}>Salvar</button>
    <div className="scene-strip" role="group" aria-label="Cenas" title={sceneHint}>
      {scenes.map((scene, index) => <button type="button" key={index}
        aria-pressed={activeScene === index} data-saved={scene !== null} data-armed={armed}
        disabled={!live || (!armed && scene === null)}
        aria-label={`${armed ? 'Gravar na cena' : 'Cena'} ${index + 1}${scene ? ` — ${scene}` : scene === null ? ' — livre' : ''}`}
        title={scene || (scene === null ? 'Livre' : `Cena ${index + 1}`)} onClick={() => onScene(index)}>{index + 1}</button>)}
      <button type="button" className="scene-arm" aria-pressed={armed} disabled={!live}
        title="Gravar o som atual numa cena" onClick={() => onArm(!armed)}>Gravar</button>
    </div>
  </div>;
}
