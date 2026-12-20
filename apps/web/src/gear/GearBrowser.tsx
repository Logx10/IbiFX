import { memo, useRef, useState } from 'react';
import { createPortal } from 'react-dom';
import { createRigItem, gearCatalog, gearCategories, gearImage } from './catalog';
import { GearPreview } from './GearPreview';
import { ChainCanvas } from './ChainCanvas';
import { insertRigItem, maxRigItems, type RigItem, type RigUpdate } from '../audio/rig';
import { useElementSize } from '../useElementSize';
import './gear.css';

type Props = { items: RigItem[]; onItemsChange: (items: RigItem[]) => void;
  onUpdate: (instanceId: string, changes: RigUpdate) => void; locked: boolean; disabled: boolean };
const categoryLabels: Record<string, string> = { Todos: 'Todos', Amplificadores: 'Amps', Gabinetes: 'Caixas', Pedais: 'Pedais', Rack: 'Rack' };

export const GearBrowser = memo(function GearBrowser({ items, onItemsChange, onUpdate, locked, disabled }: Props) {
  const [selectedId, setSelectedId] = useState('amp.brit-800');
  const [selectedInstance, setSelectedInstance] = useState<string | null>('main-amp');
  const [drafts, setDrafts] = useState<Record<string, RigItem>>({});
  const [query, setQuery] = useState('');
  const [category, setCategory] = useState<string>('Amplificadores');
  const [family, setFamily] = useState('Todas');
  const [libraryPage, setLibraryPage] = useState(0);
  const [libraryOpen, setLibraryOpen] = useState(false);
  const [dragging, setDragging] = useState<{ gearId: string; x: number; y: number } | null>(null);
  const [dropRequest, setDropRequest] = useState<{ token: number; gearId: string; x: number; y: number }>();
  const pointerDrag = useRef<{ gearId: string; x: number; y: number; moved: boolean } | null>(null);
  const dropToken = useRef(0);
  const skipClick = useRef(false);
  const [cardsRef, cardsSize] = useElementSize<HTMLDivElement>();
  const selectedItem = items.find((item) => item.instanceId === selectedInstance);
  const selected = gearCatalog.find((gear) => gear.id === (selectedItem?.gearId ?? selectedId))!;
  const editorItem = selectedItem ?? drafts[selected.id] ?? createRigItem(selected.id, `preview-${selected.id}`);
  const categoryItems = gearCatalog.filter((gear) => category === 'Todos' || gear.category === category);
  const families = [...new Set(categoryItems.map((gear) => gear.family))];
  const visible = categoryItems.filter((gear) => (family === 'Todas' || gear.family === family)
    && gear.name.toLocaleLowerCase('pt-BR').includes(query.toLocaleLowerCase('pt-BR').trim()));
  const cardRows = Math.max(1, Math.floor(cardsSize.height / 108));
  const cardsPerPage = cardRows * 2;
  const libraryPages = Math.max(1, Math.ceil(visible.length / cardsPerPage));
  const currentLibraryPage = Math.min(libraryPage, libraryPages - 1);
  const shownCards = visible.slice(currentLibraryPage * cardsPerPage, (currentLibraryPage + 1) * cardsPerPage);
  const pedals = items.filter((item) => gearCatalog.find((gear) => gear.id === item.gearId)?.category === 'Pedais');

  function selectInstance(instanceId: string) {
    const item = items.find((entry) => entry.instanceId === instanceId);
    if (!item) return;
    setSelectedInstance(instanceId); setSelectedId(item.gearId);
  }
  function insert(gearId: string, index: number) {
    if (locked || items.length >= maxRigItems) return;
    const source = drafts[gearId];
    const item = source ? { ...source, instanceId: crypto.randomUUID(), values: { ...source.values } } : createRigItem(gearId);
    onItemsChange(insertRigItem(items, item, index));
    setSelectedInstance(item.instanceId); setSelectedId(gearId); setLibraryOpen(false);
  }
  function update(instanceId: string, changes: RigUpdate) {
    if (items.some((item) => item.instanceId === instanceId)) { onUpdate(instanceId, changes); return; }
    setDrafts((previous) => {
      const current = previous[selected.id] ?? editorItem;
      return { ...previous, [selected.id]: { ...current, ...changes, values: { ...current.values, ...changes.values } } };
    });
  }
  function changeCategory(next: string) {
    setCategory(next); setFamily('Todas'); setQuery(''); setLibraryPage(0);
    if (next !== 'Todos' && selected.category !== next) {
      setSelectedId(gearCatalog.find((gear) => gear.category === next)!.id); setSelectedInstance(null);
    }
  }

  return <section className="gear-browser" aria-label="Estúdio do rig" data-library-open={libraryOpen}>
    <section className="gear-main" aria-label="Editor de equipamento">
      <GearPreview gear={selected} item={editorItem} inRig={Boolean(selectedItem)} pedals={pedals}
        onUpdate={update} onSelect={selectInstance} disabled={disabled} locked={locked}
        canAdd={!locked && items.length < maxRigItems} onAdd={() => insert(selected.id, items.length)} onLibrary={() => setLibraryOpen(!libraryOpen)} />
    </section>
    <ChainCanvas items={items} selectedId={selectedItem?.instanceId ?? null} locked={locked} onSelect={selectInstance} onChange={onItemsChange} onInsert={insert} dropRequest={dropRequest} externalDragging={Boolean(dragging)} />
    <aside className="gear-library" aria-label="Biblioteca de equipamentos">
      <div className="library-heading"><h2>BIBLIOTECA <span>{gearCatalog.length}</span></h2><button className="library-close" type="button" aria-label="Fechar biblioteca" onClick={() => setLibraryOpen(false)}>×</button></div>
      <label className="gear-search"><span className="sr-only">Buscar equipamento</span><input type="search" placeholder="Buscar…" value={query} onChange={(event) => { setQuery(event.target.value); setLibraryPage(0); }} /></label>
      <div className="gear-categories" role="group" aria-label="Tipos de equipamento">{gearCategories.map((name) => <button type="button" key={name} aria-label={name} aria-pressed={category === name} onClick={() => changeCategory(name)}>{categoryLabels[name]}</button>)}</div>
      <label className="gear-family"><span className="sr-only">Família</span><select value={family} onChange={(event) => { setFamily(event.target.value); setLibraryPage(0); }}>{['Todas', ...families].map((name) => <option key={name}>{name}</option>)}</select><span>{visible.length}</span></label>
      <div className="gear-cards" ref={cardsRef} style={{ gridTemplateRows: `repeat(${cardRows}, minmax(0, 1fr))` }} aria-label="Equipamentos da coleção">
        {shownCards.map((gear) => <button type="button" key={gear.id} className="gear-card" title={gear.name} aria-label={gear.name}
          draggable={false} aria-pressed={!selectedItem && gear.id === selectedId}
          onPointerDown={(event) => {
            skipClick.current = false;
            if (locked || items.length >= maxRigItems || event.button !== 0) return;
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
            setSelectedId(gear.id); setSelectedInstance(null); setLibraryOpen(false);
          }}>
          <img src={gearImage(gear, gear.series === 'serie-01' ? 'thumb' : 'preview')} alt="" loading="lazy" draggable={false} /><span>{gear.name}</span>
        </button>)}
        {visible.length === 0 && <p className="gear-empty">Nenhum equipamento encontrado.</p>}
      </div>
      <div className="library-pagination pagination"><button type="button" aria-label="Página anterior da biblioteca" disabled={currentLibraryPage === 0} onClick={() => setLibraryPage(currentLibraryPage - 1)}>‹</button><span aria-live="polite">{currentLibraryPage + 1} / {libraryPages}</span><button type="button" aria-label="Próxima página da biblioteca" disabled={currentLibraryPage === libraryPages - 1} onClick={() => setLibraryPage(currentLibraryPage + 1)}>›</button></div>
    </aside>
    {dragging && createPortal(<div className="gear-drag-ghost" style={{ left: dragging.x, top: dragging.y }} aria-hidden="true">
      <img src={gearImage(gearCatalog.find((gear) => gear.id === dragging.gearId)!, dragging.gearId.startsWith('stomp.') ? 'thumb' : 'preview')} alt="" />
    </div>, document.body)}
  </section>;
});
