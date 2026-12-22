import { acceptsOversampling, defaultOversampling, oversamplingFactors } from './catalog';
import type { RigItem, RigUpdate } from '../audio/rig';

type Props = {
  item: RigItem; name: string; locked: boolean;
  onUpdate: (instanceId: string, changes: RigUpdate) => void;
};

const labels: Record<number, string> = { 1: '1× · sem', 2: '2×', 4: '4× · padrão', 8: '8×' };

// O modo vale para todos os módulos do equipamento que distorcem. Mudar a
// taxa interna reconstrói o rig, então a escolha espera o áudio parar.
export function OversamplingSelect({ item, name, locked, onUpdate }: Props) {
  if (!acceptsOversampling(item.gearId)) return null;
  const value = item.oversampling ?? defaultOversampling;
  return <label className="oversampling-select" title={locked ? 'Aguarde o áudio…'
    : 'Oversampling: mais vezes reduz o aliasing da distorção e custa mais CPU. 1× e 2× deixam passar mais aliasing; 8× custa cerca do dobro de 4× e, em amps pesados, pode passar do prazo do bloco.'}>
    <span>OS</span>
    <select aria-label={`Oversampling de ${name}`} value={value} disabled={locked}
      onChange={(event) => onUpdate(item.instanceId, { oversampling: Number(event.target.value) })}>
      {oversamplingFactors.map((factor) => <option key={factor} value={factor}>{labels[factor]}</option>)}
    </select>
  </label>;
}
