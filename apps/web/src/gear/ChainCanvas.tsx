import { memo, useEffect, useMemo, useRef, useState, type DragEvent } from 'react';
import { Handle, Position, ReactFlow, ReactFlowProvider, useNodesState, useReactFlow, type Node, type NodeProps } from '@xyflow/react';
import '@xyflow/react/dist/style.css';
import { gearCatalog, gearImage, type GearAsset } from './catalog';
import { maxRigItems, moveRigItem, type RigItem } from '../audio/rig';
import { useElementSize } from '../useElementSize';

export const gearDragType = 'application/x-ibifx-gear';
const STEP = 126;
const FIRST = 80;
const Y = 12;
type ChainNode = Node<{ gear?: GearAsset; label: string; bypassed?: boolean }, 'gear'>;
type Props = {
  items: RigItem[];
  selectedId: string | null;
  locked: boolean;
  onSelect: (instanceId: string) => void;
  onChange: (items: RigItem[]) => void;
  onInsert: (gearId: string, index: number) => void;
  dropRequest?: { token: number; gearId: string; x: number; y: number };
  externalDragging?: boolean;
};

const GearNode = memo(function GearNode({ data }: NodeProps<ChainNode>) {
  return <div className={data.gear ? 'chain-asset' : 'chain-endpoint'} data-bypassed={data.bypassed} title={data.label}>
    <Handle type="target" position={Position.Left} isConnectable={false} />
    {data.gear ? <img src={gearImage(data.gear, data.gear.series === 'serie-01' ? 'thumb' : 'preview')} alt={data.label} draggable={false} /> : <span>{data.label}</span>}
    <Handle type="source" position={Position.Right} isConnectable={false} />
  </div>;
});
const nodeTypes = { gear: GearNode };

function makeNodes(items: RigItem[], selectedId: string | null, locked: boolean): ChainNode[] {
  return [
    { id: 'input', type: 'gear', position: { x: 0, y: Y }, data: { label: 'IN' }, draggable: false, selectable: false, width: 38, height: 80 },
    ...items.map((item, index): ChainNode => {
      const gear = gearCatalog.find((entry) => entry.id === item.gearId)!;
      return { id: item.instanceId, type: 'gear', position: { x: FIRST + index * STEP, y: Y },
        data: { gear, label: `${index + 1}. ${gear.name}${item.bypassed ? ' — bypass' : ''}`, bypassed: item.bypassed },
        selected: item.instanceId === selectedId, draggable: !locked, width: 94, height: 80,
        ariaLabel: `${index + 1}. ${gear.name}` };
    }),
    { id: 'output', type: 'gear', position: { x: FIRST + items.length * STEP, y: Y }, data: { label: 'OUT' }, draggable: false, selectable: false, width: 38, height: 80 },
  ];
}

function ChainFlow({ items, selectedId, locked, onSelect, onChange, onInsert, dropRequest, externalDragging }: Props) {
  const [containerRef, size] = useElementSize<HTMLDivElement>();
  const [nodes, setNodes] = useNodesState<ChainNode>(makeNodes(items, selectedId, locked));
  const [dragOver, setDragOver] = useState(false);
  const handledDrop = useRef<number | null>(null);
  const { screenToFlowPosition, fitView, zoomIn, zoomOut } = useReactFlow<ChainNode>();
  const orderKey = items.map((item) => item.instanceId).join('|');
  const selectedIndex = items.findIndex((item) => item.instanceId === selectedId);
  const edges = useMemo(() => {
    const ids = ['input', ...items.map((item) => item.instanceId), 'output'];
    return ids.slice(1).map((id, index) => ({ id: `${ids[index]}:${id}`, source: ids[index], target: id,
      type: 'smoothstep', selectable: false, deletable: false, style: { stroke: '#b3975d', strokeWidth: 2 } }));
  }, [orderKey]);

  useEffect(() => { setNodes(makeNodes(items, selectedId, locked)); }, [items, selectedId, locked, setNodes]);
  useEffect(() => { void fitView({ padding: 0.14, minZoom: 0.1, maxZoom: 1.2 }); }, [orderKey, size.width, size.height, fitView]);
  useEffect(() => {
    if (!dropRequest || handledDrop.current === dropRequest.token) return;
    handledDrop.current = dropRequest.token;
    const bounds = containerRef.current?.getBoundingClientRect();
    if (locked || !bounds || dropRequest.x < bounds.left || dropRequest.x > bounds.right || dropRequest.y < bounds.top || dropRequest.y > bounds.bottom) return;
    // A biblioteca pode cobrir parte da cadeia em telas estreitas.
    const target = document.elementFromPoint(dropRequest.x, dropRequest.y);
    if (!target || !containerRef.current?.contains(target)) return;
    const point = screenToFlowPosition({ x: dropRequest.x, y: dropRequest.y });
    onInsert(dropRequest.gearId, Math.max(0, Math.min(items.length, Math.round((point.x - FIRST) / STEP))));
  }, [dropRequest, locked, items.length, screenToFlowPosition, onInsert, containerRef]);

  function drop(event: DragEvent) {
    event.preventDefault(); setDragOver(false);
    if (locked || items.length >= maxRigItems) return;
    const id = event.dataTransfer.getData(gearDragType);
    if (!gearCatalog.some((gear) => gear.id === id)) return;
    const point = screenToFlowPosition({ x: event.clientX, y: event.clientY });
    onInsert(id, Math.max(0, Math.min(items.length, Math.round((point.x - FIRST) / STEP))));
  }

  return <section className="chain-panel" aria-label="Cadeia de sinal">
    <div className="chain-heading"><span>CADEIA <small>{items.length}/{maxRigItems}</small></span>
      <span className="chain-hint">{locked ? 'Pare o áudio para reorganizar' : 'Arraste equipamentos para cá'}</span>
      <div className="chain-tools">
        <button type="button" aria-label="Mover selecionado para antes" disabled={locked || selectedIndex <= 0} onClick={() => onChange(moveRigItem(items, selectedId!, selectedIndex - 1))}>←</button>
        <button type="button" aria-label="Mover selecionado para depois" disabled={locked || selectedIndex < 0 || selectedIndex === items.length - 1} onClick={() => onChange(moveRigItem(items, selectedId!, selectedIndex + 1))}>→</button>
        <button type="button" aria-label="Remover equipamento selecionado" disabled={locked || selectedIndex < 0} onClick={() => onChange(items.filter((item) => item.instanceId !== selectedId))}>×</button>
        <span />
        <button type="button" aria-label="Diminuir cadeia" onClick={() => void zoomOut()}>−</button>
        <button type="button" aria-label="Ampliar cadeia" onClick={() => void zoomIn()}>+</button>
        <button type="button" aria-label="Enquadrar cadeia" onClick={() => void fitView({ padding: 0.14, maxZoom: 1.2 })}>↔</button>
      </div>
    </div>
    <div className="chain-canvas" ref={containerRef} data-drag-over={dragOver || externalDragging}
      onKeyDownCapture={(event) => {
        const id = (event.target as HTMLElement).closest<HTMLElement>('.react-flow__node')?.dataset.id;
        const index = items.findIndex((item) => item.instanceId === id);
        if (index < 0) return;
        if (event.key === 'Enter' || event.key === ' ') {
          event.preventDefault(); event.stopPropagation(); onSelect(id!);
        } else if (['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown'].includes(event.key)) {
          event.preventDefault(); event.stopPropagation();
          if (!locked && (event.key === 'ArrowLeft' || event.key === 'ArrowRight')) {
            onSelect(id!); onChange(moveRigItem(items, id!, index + (event.key === 'ArrowLeft' ? -1 : 1)));
          }
        }
      }}>
      <ReactFlow<ChainNode> nodes={nodes} edges={edges} nodeTypes={nodeTypes}
        onNodesChange={(changes) => setNodes((previous) => changes.applyTo(previous).map((node) => ({ ...node, position: { ...node.position, y: Y } })))}
        onNodeClick={(_event, node) => { if (node.data.gear) onSelect(node.id); }}
        onNodeDragStart={(_event, node) => onSelect(node.id)}
        onNodeDragStop={(_event, node) => {
          if (locked) return;
          const index = Math.round((node.position.x - FIRST) / STEP);
          onChange(moveRigItem(items, node.id, index));
        }}
        onDragOver={(event) => { if (!locked && items.length < maxRigItems && event.dataTransfer.types.includes(gearDragType)) { event.preventDefault(); event.dataTransfer.dropEffect = 'copy'; setDragOver(true); } }}
        onDragLeave={(event) => { if (!event.currentTarget.contains(event.relatedTarget as globalThis.Node | null)) setDragOver(false); }}
        onDrop={drop} fitView fitViewOptions={{ padding: 0.14, maxZoom: 1.2 }} minZoom={0.1} maxZoom={1.8}
        nodesConnectable={false} edgesReconnectable={false} nodesDraggable={!locked} deleteKeyCode={null}
        selectionOnDrag={false} panOnScroll={false} zoomOnScroll={false} zoomOnDoubleClick={false}
        proOptions={{ hideAttribution: true }} ariaLabelConfig={{ 'node.a11yDescription.default': 'Pressione Enter para selecionar. Use as setas esquerda e direita para mudar a ordem do áudio.' }} aria-label="Arraste os modelos para mudar a ordem do áudio" />
    </div>
  </section>;
}

export function ChainCanvas(props: Props) {
  return <ReactFlowProvider><ChainFlow {...props} /></ReactFlowProvider>;
}
