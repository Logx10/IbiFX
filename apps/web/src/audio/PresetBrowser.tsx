import { useEffect, useMemo, useRef, useState } from 'react';
import { gearCatalog, plainCatalog } from '../gear/catalog';
import { characters, describePreset, loadFavorites, matchesPreset, toggleFavorite,
  type Character, type GearLookup, type PresetEntry } from './presetLibrary';

type Props = {
  factory: PresetEntry[];
  recent: PresetEntry[];
  current: string;
  // Nome do preset com alterações ainda não salvas, ou null.
  dirty: string | null;
  onOpen: (entry: PresetEntry) => void;
  onSave: () => void;
  onClose: () => void;
};
type Source = 'all' | 'favorites' | 'factory' | 'recent';
const sources: [Source, string][] = [['all', 'Todos'], ['favorites', 'Favoritos'], ['factory', 'Fábrica'], ['recent', 'Recentes']];
// Equipamentos sem arte (cards de texto) também contam: o Chime 30 é um deles.
const lookup: GearLookup = (id) => gearCatalog.find((gear) => gear.id === id) ?? plainCatalog.find((gear) => gear.id === id);

// Navegador de presets: buscar por nome, amp, cena ou timbre, marcar
// favoritos e abrir. Olhar a lista não muda o rig; trocar um rig com
// alterações pede um segundo clique.
export function PresetBrowser({ factory, recent, current, dirty, onOpen, onSave, onClose }: Props) {
  const [query, setQuery] = useState('');
  const [source, setSource] = useState<Source>('all');
  const [character, setCharacter] = useState<Character | null>(null);
  const [favorites, setFavorites] = useState(loadFavorites);
  const [cursor, setCursor] = useState(0);
  const [confirm, setConfirm] = useState<string | null>(null);
  const list = useRef<HTMLUListElement>(null);
  const described = useMemo(() => [...recent, ...factory]
    .map((entry) => ({ entry, info: describePreset(entry.name, entry.text, lookup) })), [factory, recent]);
  const shown = described.filter(({ entry, info }) =>
    (source === 'all' || (source === 'favorites' ? favorites.includes(entry.id) : entry.source === source))
    && matchesPreset(entry, info, query, character));
  const active = Math.min(cursor, Math.max(0, shown.length - 1));

  useEffect(() => { setCursor(0); setConfirm(null); }, [query, source, character]);
  useEffect(() => {
    list.current?.querySelector(`[data-index="${active}"]`)?.scrollIntoView({ block: 'nearest' });
  }, [active]);

  function choose(entry: PresetEntry) {
    if (dirty && confirm !== entry.id) { setConfirm(entry.id); return; }
    onOpen(entry);
    onClose();
  }

  return <aside className="preset-browser" aria-label="Presets" onKeyDown={(event) => {
    if (event.key === 'Escape') { event.stopPropagation(); onClose(); }
    else if (event.key === 'ArrowDown') { event.preventDefault(); setCursor(Math.min(active + 1, shown.length - 1)); }
    else if (event.key === 'ArrowUp') { event.preventDefault(); setCursor(Math.max(active - 1, 0)); }
    else if (event.key === 'Enter' && shown[active] && !(event.target instanceof HTMLButtonElement)) {
      event.preventDefault(); choose(shown[active].entry);
    }
  }}>
    <header><h2>Presets</h2><button type="button" aria-label="Fechar presets" onClick={onClose}>×</button></header>
    {dirty && <p className="preset-dirty">{dirty} tem alterações não salvas. <button type="button" onClick={onSave}>Salvar agora</button></p>}
    <input type="search" autoFocus placeholder="Buscar nome, amp, cena ou timbre…" aria-label="Buscar presets"
      value={query} onChange={(event) => setQuery(event.target.value)} />
    <div className="preset-sources" role="group" aria-label="Origem">
      {sources.map(([id, label]) => <button type="button" key={id} aria-pressed={source === id} onClick={() => setSource(id)}>
        {label}{id === 'favorites' && favorites.length ? ` ${favorites.length}` : ''}</button>)}
    </div>
    <div className="preset-characters" role="group" aria-label="Timbre">
      {characters.map((name) => <button type="button" key={name} aria-pressed={character === name}
        onClick={() => setCharacter(character === name ? null : name)}>{name}</button>)}
    </div>
    <ul ref={list} className="preset-list" aria-label="Resultados">
      {shown.map(({ entry, info }, index) => <li key={entry.id} data-index={index} data-active={index === active}
        data-current={entry.name === current}>
        <button type="button" className="preset-star" aria-pressed={favorites.includes(entry.id)}
          aria-label={`${favorites.includes(entry.id) ? 'Tirar' : 'Marcar'} ${entry.name} ${favorites.includes(entry.id) ? 'dos' : 'como'} favoritos`}
          onClick={() => setFavorites(toggleFavorite(entry.id))}>{favorites.includes(entry.id) ? '★' : '☆'}</button>
        <button type="button" className="preset-open" onClick={() => { setCursor(index); choose(entry); }}
          onMouseEnter={() => setCursor(index)}>
          <strong>{entry.name}{entry.name === current && <em>em uso</em>}</strong>
          <span>{[info.amp, `${info.items} equipamento${info.items === 1 ? '' : 's'}`,
            info.scenes.length ? `${info.scenes.length} cena${info.scenes.length === 1 ? '' : 's'}` : '',
            entry.source === 'recent' ? 'aberto antes' : ''].filter(Boolean).join(' · ')}</span>
          {info.characters.length > 0 && <small>{info.characters.join(' · ')}</small>}
          {confirm === entry.id && <b className="preset-confirm">Clique de novo para trocar. As alterações em {dirty} se perdem.</b>}
        </button>
      </li>)}
      {!shown.length && <li className="preset-empty">{source === 'favorites' && !favorites.length
        ? 'Marque presets com ☆ para vê-los aqui.' : source === 'recent' && !recent.length
          ? 'Os presets que você abrir ou salvar aparecem aqui.' : 'Nenhum preset com esses filtros.'}</li>}
    </ul>
  </aside>;
}
