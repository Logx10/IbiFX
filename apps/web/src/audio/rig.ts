// A identidade é da ocorrência na cadeia: dois pedais iguais têm IDs distintos.
export type RigItem = {
  instanceId: string;
  gearId: string;
  values: Record<string, number>;
  bypassed: boolean;
  file?: File | null;
};

export type RigUpdate = { values?: Record<string, number>; bypassed?: boolean; file?: File | null };
export const maxRigItems = 16;

export function insertRigItem(items: RigItem[], item: RigItem, index: number): RigItem[] {
  if (items.length >= maxRigItems || items.some((entry) => entry.instanceId === item.instanceId)) return items;
  const next = [...items];
  next.splice(Math.max(0, Math.min(items.length, index)), 0, item);
  return next;
}

export function moveRigItem(items: RigItem[], instanceId: string, index: number): RigItem[] {
  const from = items.findIndex((item) => item.instanceId === instanceId);
  if (from < 0) return items;
  const next = [...items];
  const [item] = next.splice(from, 1);
  next.splice(Math.max(0, Math.min(next.length, index)), 0, item);
  return next;
}
