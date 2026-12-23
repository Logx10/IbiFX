import { useEffect, useLayoutEffect, useRef, useState, type PointerEvent as ReactPointerEvent, type RefObject } from 'react';

export const minZoom = 1;
export const maxZoom = 4;
const interactive = '.gear-control, .gear-footswitch, button, input, select, a, .ibifx-screen';

// Zoom do palco 2D. Em 1 a arte cabe inteira; acima disso o palco rola e
// o gesto mantém fixo o ponto sob o cursor (ou o centro do painel de
// controles, nos botões). Ctrl/⌘ + roda e a pinça do trackpad também ampliam.
export function useStageZoom(stage: RefObject<HTMLDivElement | null>, target: RefObject<HTMLElement | null>, resetKey: string) {
  const [zoom, setZoom] = useState(1);
  const anchor = useRef<{ fx: number; fy: number; px: number; py: number } | null>(null);
  const pan = useRef<{ pointer: number; x: number; y: number } | null>(null);
  const current = useRef(zoom);
  current.current = zoom;

  useEffect(() => { anchor.current = null; setZoom(1); }, [resetKey]);

  function zoomTo(next: number, at?: { clientX: number; clientY: number } | { fx: number; fy: number }) {
    const box = stage.current, art = target.current;
    const value = Math.min(maxZoom, Math.max(minZoom, next));
    if (box && art && value !== current.current) {
      const frame = box.getBoundingClientRect(), rect = art.getBoundingClientRect();
      if (at && 'clientX' in at) anchor.current = { fx: (at.clientX - rect.left) / rect.width, fy: (at.clientY - rect.top) / rect.height,
        px: at.clientX - frame.left, py: at.clientY - frame.top };
      else anchor.current = { fx: at?.fx ?? 0.5, fy: at?.fy ?? 0.5, px: box.clientWidth / 2, py: box.clientHeight / 2 };
    }
    setZoom(value);
  }

  useLayoutEffect(() => {
    const box = stage.current, art = target.current, point = anchor.current;
    anchor.current = null;
    if (!box || !art || !point) return;
    const frame = box.getBoundingClientRect(), rect = art.getBoundingClientRect();
    box.scrollLeft += rect.left + point.fx * rect.width - (frame.left + point.px);
    box.scrollTop += rect.top + point.fy * rect.height - (frame.top + point.py);
  }, [zoom, stage, target]);

  useEffect(() => {
    const box = stage.current;
    if (!box) return;
    const wheel = (event: WheelEvent) => {
      if (!event.ctrlKey && !event.metaKey) return;
      event.preventDefault();
      zoomTo(current.current * Math.exp(-event.deltaY * (event.deltaMode === 1 ? 0.05 : 0.0035)), event);
    };
    box.addEventListener('wheel', wheel, { passive: false });
    return () => box.removeEventListener('wheel', wheel);
  });

  // Com zoom, arrastar o fundo (ou a carcaça) move a vista.
  const panHandlers = {
    onPointerDown(event: ReactPointerEvent<HTMLDivElement>) {
      if (current.current <= 1 || event.button !== 0 || (event.target as Element).closest(interactive)) return;
      pan.current = { pointer: event.pointerId, x: event.clientX, y: event.clientY };
      event.currentTarget.setPointerCapture(event.pointerId);
    },
    onPointerMove(event: ReactPointerEvent<HTMLDivElement>) {
      const gesture = pan.current;
      if (!gesture || gesture.pointer !== event.pointerId) return;
      event.currentTarget.scrollLeft -= event.clientX - gesture.x;
      event.currentTarget.scrollTop -= event.clientY - gesture.y;
      gesture.x = event.clientX; gesture.y = event.clientY;
    },
    onPointerUp(event: ReactPointerEvent<HTMLDivElement>) {
      if (pan.current?.pointer === event.pointerId) pan.current = null;
    },
    onLostPointerCapture() { pan.current = null; },
  };
  return { zoom, zoomTo, panHandlers };
}
