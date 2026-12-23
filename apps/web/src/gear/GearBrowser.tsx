import { memo, useRef, useState } from 'react';
import { createPortal } from 'react-dom';
import { createRigItem, gearCatalog, gearCategories, gearThumbnail, loopRules, plainCatalog, rigRules } from './catalog';
import { PlainEditor } from './PlainEditor';
import { GearPreview } from './GearPreview';
import { ChainCanvas } from './ChainCanvas';
import { countItems, findItem, flatItems, maxRigItems, parentOf, type RigItem, type RigUpdate } from '../audio/rig';
import { insertGear, isRoute, type Target } from '../audio/routes';
import { replaceGear, replaceTargets } from '../audio/routing';
import { RouteEditor } from './RouteEditor';
import { useElementSize } from '../useElementSize';
import { copyForRig, locationOf, matchesModel, pageFor } from './workspace';
import './gear.css';

type Props = { items: RigItem[]; onItemsChange: (items: RigItem[]) => void;
  onUpdate: (instanceId: string, changes: RigUpdate) => void; locked: boolean; disabled: boolean };
const categoryLabels: Record<string, string> = { Todos: 'Todos', Amplificadores: 'Amps', Gabinetes: 'Caixas', Pedais: 'Pedais', Rack: 'Rack' };
// A biblioteca mostra os equipamentos com arte e, depois deles, os efeitos
// do motor que ainda não têm (cards de texto).
type Card = { id: string; name: string; family: string; category: string; plain: boolean; description?: string; stereo?: boolean };
const cardIds = new Map(gearCatalog.map((gear) => [gear.id, gear.legacyOf ?? gear.id]));
const libraryCards: Card[] = [
  ...gearCatalog.filter((gear) => !gear.legacyOf)
    .map((gear) => ({ id: gear.id, name: gear.name, family: gear.family, category: gear.category, plain: false, stereo: gear.stereo })),
  // Capturas .nam da pasta do usuário entram pelo NAM Model, não como card.
  ...plainCatalog.filter((plain) => !plain.id.startsWith('cab.') && !plain.id.startsWith('amp.nam-file.'))
    .map((plain) => ({ id: plain.id, name: plain.name, family: plain.family, category: plain.category, plain: true, description: plain.description, stereo: plain.stereo })),
];
const plainGlyph = (card: Card) => card.family === 'Transposição' ? '♯♭' : card.family === 'Delay' ? '◦◦◦'
  : card.family === 'Reverb' ? '≋' : card.family === 'EQ' ? '⫶' : card.family === 'Modulação' ? '∿'
  : card.name.slice(0, 2).toUpperCase();

export const GearBrowser = memo(function GearBrowser({ items, onItemsChange, onUpdate, locked, disabled }: Props) {
  // Ao abrir um rig, o amp dele já vem selecionado (ou o primeiro bloco).
  const [initial] = useState(() => items.find((item) => item.gearId.startsWith('amp.')) ?? items[0]);
  const [selectedId, setSelectedId] = useState(() =>
    gearCatalog.some((gear) => gear.id === initial?.gearId) ? initial!.gearId : 'amp.brit-800');
  const [selectedInstance, setSelectedInstance] = useState<string | null>(initial?.instanceId ?? null);
  const [drafts, setDrafts] = useState<Record<string, RigItem>>({});
  const [query, setQuery] = useState('');
  const [category, setCategory] = useState<string>('Amplificadores');
  const [family, setFamily] = useState('Todas');
  const [libraryPage, setLibraryPage] = useState<number | null>(null);
  const [returnId, setReturnId] = useState<string | null>(null);
  const returnItem = returnId ? findItem(items, returnId) : undefined;
  const [libraryOpen, setLibraryOpen] = useState(false);
  const [dragging, setDragging] = useState<{ gearId: string; x: number; y: number } | null>(null);
  const [dropRequest, setDropRequest] = useState<{ token: number; gearId: string; x: number; y: number }>();
  const pointerDrag = useRef<{ gearId: string; x: number; y: number; moved: boolean } | null>(null);
  const dropToken = useRef(0);
  const skipClick = useRef(false);
  const [cardsRef, cardsSize] = useElementSize<HTMLDivElement>();
  const chosen = selectedInstance ? findItem(items, selectedInstance) : undefined;
  const count = countItems(items);
  const selectedRoute = chosen && isRoute(chosen.gearId) ? chosen : undefined;
  const selectedPlain = chosen && plainCatalog.find((entry) => entry.id === chosen.gearId);
  // Com uma rota ou um equipamento sem arte, a prévia guarda o último visto.
  const selectedItem = selectedRoute || selectedPlain ? undefined : chosen;
  const selected = gearCatalog.find((gear) => gear.id === (selectedItem?.gearId ?? selectedId))!;
  const cardId = selected.legacyOf ?? selected.id;
  const editorItem = selectedItem ?? drafts[selected.id] ?? createRigItem(selected.id, `preview-${selected.id}`);
  const categoryItems = libraryCards.filter((card) => category === 'Todos' || card.category === category);
  const families = [...new Set(categoryItems.map((gear) => gear.family))];
  const visible = categoryItems.filter((gear) => (family === 'Todas' || gear.family === family)
    && matchesModel(gear, query));
  const cardRows = Math.max(1, Math.floor(cardsSize.height / 108));
  const cardsPerPage = cardRows * 2;
  const libraryPages = Math.max(1, Math.ceil(visible.length / cardsPerPage));
  const currentLibraryPage = pageFor(visible, cardId, cardsPerPage, libraryPage);
  const shownCards = visible.slice(currentLibraryPage * cardsPerPage, (currentLibraryPage + 1) * cardsPerPage);
  // Equipamentos com arte, na ordem da cadeia: a pedaleira 2D e o rig 3D.
  const rig = flatItems(items).flatMap((item) => {
    const gear = gearCatalog.find((entry) => entry.id === item.gearId);
    return gear ? [{ item, gear, position: locationOf(items, item.instanceId) }] : [];
  });

  function selectInstance(instanceId: string, rig = items) {
    const item = findItem(rig, instanceId);
    if (!item) return;
    setSelectedInstance(instanceId);
    setReturnId(null);
    const gear = gearCatalog.find((entry) => entry.id === item.gearId);
    if (!gear) return;
    setSelectedId(gear.id);
    setCategory(gear.category);
    setFamily('Todas');
    setQuery('');
    setLibraryPage(null);
  }

  function replace(next: RigItem[], select?: string) {
    if (next === items) return;
    onItemsChange(next);
    if (select) selectInstance(select, next);
    else if (chosen && !findItem(next, chosen.instanceId)) {
      // Saiu do loop: o amp fica selecionado. Saiu do topo: o vizinho.
      const parent = parentOf(items, chosen.instanceId);
      const neighbor = parent && findItem(next, parent.instanceId) ? parent
        : next[Math.min(items.indexOf(parent ?? chosen), next.length - 1)];
      if (neighbor) selectInstance(neighbor.instanceId, next);
      else setSelectedInstance(null);
    }
  }
  function insert(gearId: string, place: Target, source = drafts[gearId]) {
    if (locked || count >= maxRigItems) return;
    const item = source ? copyForRig(source) : createRigItem(gearId);
    const next = insertGear(items, item, place, loopRules);
    if (next === items) return;
    onItemsChange(next);
    selectInstance(item.instanceId, next); setLibraryOpen(false);
  }
  // Troca o modelo no mesmo lugar. Os ajustes da prévia vão junto.
  function swap(instanceId: string, gearId: string) {
    if (locked) return;
    const make = (id: string) => id === gearId && drafts[id] ? copyForRig(drafts[id]) : createRigItem(id);
    const result = replaceGear(items, instanceId, gearId, rigRules, make);
    if (result.items === items || !result.id) return;
    onItemsChange(result.items);
    selectInstance(result.id, result.items); setLibraryOpen(false);
  }
  // ▲▼ ao lado do nome: o modelo anterior ou o seguinte da mesma categoria.
  function stepModel(step: -1 | 1) {
    if (!chosen) return;
    const gear = gearCatalog.find((entry) => entry.id === chosen.gearId);
    if (!gear) return;
    const models = libraryCards.filter((card) => !card.plain && card.category === gear.category).map((card) => card.id);
    const from = models.indexOf(gear.legacyOf ?? gear.id);
    for (let k = 1; k < models.length; ++k) {
      const next = models[(from + step * k + models.length * k) % models.length];
      if (replaceGear(items, chosen.instanceId, next, rigRules, createRigItem).items !== items) { swap(chosen.instanceId, next); return; }
    }
  }
  // Amp e caixa já existem na cadeia: o botão troca o do mesmo tipo, de
  // preferência o que estava selecionado antes de abrir a prévia.
  const swapTargets = replaceTargets(items, selected.id, rigRules);
  function add() {
    if (!swapTargets.length) { insert(selected.id, { index: items.length }, editorItem); return; }
    swap((swapTargets.find((item) => item.instanceId === returnId) ?? swapTargets[0]).instanceId, selected.id);
  }
  // Um card de texto não tem prévia: o clique põe o efeito no rig, logo
  // depois do bloco selecionado (ou no fim), e abre o editor dele. Um pedal
  // com o amp selecionado entra antes do amp, como numa pedaleira.
  function addPlain(card: Card) {
    // Um amp sem arte troca o amp do rig, como os cards com arte.
    const targets = replaceTargets(items, card.id, rigRules);
    if (targets.length) { swap((targets.find((item) => item.instanceId === chosen?.instanceId) ?? targets[0]).instanceId, card.id); return; }
    const parent = chosen ? (parentOf(items, chosen.instanceId) ?? chosen) : undefined;
    const index = parent ? items.indexOf(parent) : items.length;
    const beforeAmp = parent !== undefined && card.category === 'Pedais' && parent.gearId.startsWith('amp.');
    insert(card.id, { index: parent && !beforeAmp ? index + 1 : index });
  }
  function update(instanceId: string, changes: RigUpdate) {
    if (findItem(items, instanceId)) { onUpdate(instanceId, changes); return; }
    setDrafts((previous) => {
      const current = previous[selected.id] ?? editorItem;
      return { ...previous, [selected.id]: { ...current, ...changes, values: { ...current.values, ...changes.values } } };
    });
  }
  function changeCategory(next: string) {
    setCategory(next); setFamily('Todas'); setQuery(''); setLibraryPage(0);
  }

  return <section className="gear-browser" aria-label="Estúdio do rig" data-library-open={libraryOpen}>
    <section className="gear-main" aria-label="Editor de equipamento">
      {selectedPlain && chosen ? <PlainEditor gear={selectedPlain} item={chosen} position={locationOf(items, chosen.instanceId)}
        disabled={disabled} locked={locked} onUpdate={onUpdate} onLibrary={() => setLibraryOpen(!libraryOpen)} />
      : selectedRoute ? <RouteEditor items={items} item={selectedRoute} disabled={disabled} locked={locked}
        onUpdate={onUpdate} onChange={replace} onSelect={selectInstance} onLibrary={() => setLibraryOpen(!libraryOpen)} /> : <GearPreview gear={selected} item={editorItem} inRig={Boolean(selectedItem)} rig={rig}
        onUpdate={update} onSelect={selectInstance} disabled={disabled} locked={locked}
        position={chosen ? locationOf(items, chosen.instanceId) : 'Prévia'}
        onReturn={!chosen && returnItem ? () => selectInstance(returnItem.instanceId) : undefined}
        canAdd={!locked && (swapTargets.length ? !selectedItem : count < maxRigItems)} swaps={swapTargets.length > 0} onAdd={add}
        onStep={selectedItem && !locked ? stepModel : undefined} onLibrary={() => setLibraryOpen(!libraryOpen)} />}
    </section>
    <ChainCanvas items={items} selectedId={chosen?.instanceId ?? null} locked={locked} onSelect={selectInstance} onChange={replace} onInsert={insert} onReplace={swap} dropRequest={dropRequest} libraryDrag={dragging} />
    <aside className="gear-library" aria-label="Biblioteca de equipamentos">
      <div className="library-heading"><h2>BIBLIOTECA <span>{libraryCards.length}</span></h2><button className="library-close" type="button" aria-label="Fechar biblioteca" onClick={() => setLibraryOpen(false)}>×</button></div>
      <label className="gear-search"><span className="sr-only">Buscar equipamento</span><input type="search" placeholder="Buscar nome ou família…" value={query} onChange={(event) => {
        setQuery(event.target.value); setCategory('Todos'); setFamily('Todas'); setLibraryPage(0);
      }} /></label>
      <div className="gear-categories" role="group" aria-label="Tipos de equipamento">{gearCategories.map((name) => <button type="button" key={name} aria-label={name} aria-pressed={category === name} onClick={() => changeCategory(name)}>{categoryLabels[name]}</button>)}</div>
      <label className="gear-family"><span className="sr-only">Família</span><select value={family} onChange={(event) => { setFamily(event.target.value); setLibraryPage(0); }}>{['Todas', ...families].map((name) => <option key={name}>{name}</option>)}</select><span aria-live="polite" aria-label="Resultados">{visible.length}</span></label>
      <div className="gear-cards" ref={cardsRef} style={{ gridTemplateRows: `repeat(${cardRows}, minmax(0, 1fr))` }} aria-label="Equipamentos da coleção">
        {shownCards.map((gear) => {
          const positions = flatItems(items).flatMap((item) => (cardIds.get(item.gearId) ?? item.gearId) === gear.id ? [locationOf(items, item.instanceId).split(' ')[0]] : []);
          const usage = positions.length ? ' · No rig em ' + positions.join(', ') : '';
          const art = gear.plain ? undefined : gearCatalog.find((entry) => entry.id === gear.id);
          return <button type="button" key={gear.id} className={gear.plain ? 'gear-card is-plain' : 'gear-card'}
          title={gear.name + ' · ' + gear.family + usage + (gear.plain ? `\n${gear.description ? gear.description + '\n' : ''}Clique para pôr no rig ou arraste para a cadeia.` : '')}
          aria-label={gear.name} aria-description={gear.family + usage}
          draggable={false} aria-pressed={!selectedRoute && gear.id === cardId}
          onPointerDown={(event) => {
            skipClick.current = false;
            if (locked || count >= maxRigItems || event.button !== 0) return;
            pointerDrag.current = { gearId: gear.id, x: event.clientX, y: event.clientY, moved: false };
            event.currentTarget.setPointerCapture(event.pointerId);
          }}
          onPointerMove={(event) => {
            const drag = pointerDrag.current;
            if (!drag || drag.gearId !== gear.id) return;
            if (Math.hypot(event.clientX - drag.x, event.clientY - drag.y) > 6) drag.moved = true;
            if (drag.moved) setDragging({ gearId: gear.id, x: event.clientX, y: event.clientY });
          }}
          onPointerUp={(event) => {
            const drag = pointerDrag.current;
            pointerDrag.current = null; setDragging(null);
            if (!drag?.moved) return;
            skipClick.current = true;
            setDropRequest({ token: ++dropToken.current, gearId: gear.id, x: event.clientX, y: event.clientY });
          }}
          onPointerCancel={() => { pointerDrag.current = null; setDragging(null); }}
          onLostPointerCapture={() => { pointerDrag.current = null; setDragging(null); }}
          onClick={() => {
            if (skipClick.current) { skipClick.current = false; return; }
            if (gear.plain) { addPlain(gear); return; }
            if (chosen) setReturnId(chosen.instanceId);
            setSelectedId(gear.id); setSelectedInstance(null); setLibraryOpen(false);
          }}>
          {gear.plain ? <i className="gear-card-glyph" aria-hidden="true">{plainGlyph(gear)}</i>
            : art && <img src={gearThumbnail(art)} alt="" loading="lazy" draggable={false} />}
          <span>{gear.name}</span><small>{gear.family}</small>
          {gear.stereo && <em className="gear-card-stereo" title="Efeito estéreo: L e R diferentes">L·R</em>}
          {positions.length > 0 && <b>{positions.length === 1 ? 'No rig' : positions.length + ' no rig'}</b>}
        </button>;
        })}
        {visible.length === 0 && <p className="gear-empty">Nenhum equipamento encontrado.</p>}
      </div>
      <div className="library-pagination pagination"><button type="button" aria-label="Página anterior da biblioteca" disabled={currentLibraryPage === 0} onClick={() => setLibraryPage(currentLibraryPage - 1)}>‹</button><span aria-live="polite">{currentLibraryPage + 1} / {libraryPages}</span><button type="button" aria-label="Próxima página da biblioteca" disabled={currentLibraryPage === libraryPages - 1} onClick={() => setLibraryPage(currentLibraryPage + 1)}>›</button></div>
    </aside>
    {dragging && createPortal(<div className="gear-drag-ghost" style={{ left: dragging.x, top: dragging.y }} aria-hidden="true">
      {gearCatalog.some((gear) => gear.id === dragging.gearId)
        ? <img src={gearThumbnail(gearCatalog.find((gear) => gear.id === dragging.gearId)!)} alt="" />
        : <span className="gear-drag-text">{plainCatalog.find((plain) => plain.id === dragging.gearId)?.name}</span>}
    </div>, document.body)}
  </section>;
});
