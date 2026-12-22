import { useEffect } from 'react';
import { itemName } from '../gear/catalog';
import { flatItems, type RigItem } from './rig';
import { isRoute } from './routes';

type Props = {
  name: string;
  // Nome de cada cena salva ('' sem nome) ou null quando livre.
  scenes: (string | null)[];
  activeScene: number | null;
  running: boolean;
  items: RigItem[];
  onScene: (index: number) => void;
  onBypass: (instanceId: string, bypassed: boolean) => void;
  onStart: () => void;
  onExit: () => void;
};

// Modo ao vivo: só tocar. Cenas grandes por posição (também teclas 1 a 4 e
// Program Change) e um pedal por efeito para ligar e desligar. A cadeia não
// se arrasta nem se remove daqui.
export function LivePanel({ name, scenes, activeScene, running, items, onScene, onBypass, onStart, onExit }: Props) {
  const switches = flatItems(items).filter((item) => !isRoute(item.gearId)
    && !item.gearId.startsWith('amp.') && !item.gearId.startsWith('cab.'));
  useEffect(() => {
    const press = (event: KeyboardEvent) => { if (event.key === 'Escape') onExit(); };
    window.addEventListener('keydown', press);
    return () => window.removeEventListener('keydown', press);
  }, [onExit]);
  const saved = scenes.some((scene) => scene !== null);
  return <section className="live-panel" aria-label="Modo ao vivo">
    <header>
      <div><small>AO VIVO</small><h2>{name}</h2></div>
      <button type="button" onClick={onExit} title="Voltar à edição (Esc)">Editar rig</button>
    </header>
    {!running ? <div className="live-idle"><p>Ligue o áudio para tocar.</p>
      <button type="button" className="power-button" onClick={onStart}>Iniciar áudio</button></div> : <>
      <div className="live-scenes" role="group" aria-label="Cenas">
        {scenes.map((scene, index) => <button type="button" key={index} aria-pressed={activeScene === index}
          disabled={scene === null} onClick={() => onScene(index)}
          aria-label={`Cena ${index + 1}${scene ? ` — ${scene}` : scene === null ? ' — livre' : ''}`}>
          <b>{index + 1}</b><span>{scene === null ? 'Livre' : scene || `Cena ${index + 1}`}</span></button>)}
      </div>
      {!saved && <p className="live-hint">Sem cenas ainda: na edição, ajuste o som e use Gravar + número para guardar até quatro.</p>}
      {switches.length > 0 && <div className="live-switches" role="group" aria-label="Efeitos">
        {switches.map((item) => <button type="button" key={item.instanceId} aria-pressed={!item.bypassed}
          onClick={() => onBypass(item.instanceId, !item.bypassed)}>
          <i aria-hidden="true" /><span>{itemName(item)}</span><small>{item.bypassed ? 'desligado' : 'ligado'}</small></button>)}
      </div>}
    </>}
  </section>;
}
