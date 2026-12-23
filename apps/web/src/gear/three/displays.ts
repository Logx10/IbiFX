import * as THREE from 'three';
import type { Levels } from '../../audio/contract';
import { spectrumBandHz } from '../../audio/analysis';
import { studioEqResponse } from '../../audio/eqResponse';
import { parameterKey, type GearAsset } from '../catalog';

// Visores ao vivo da Série 04 no 3D. Os GLBs trazem as telas apagadas como
// malhas com `displayField` (screen, meter, display) e o ponteiro do
// compressor como um pivô com part "Needle". Cada tela vira um canvas com a
// imagem original de fundo, redesenhado quando chegam novas leituras do
// motor: o mesmo que os visores 2D (StudioDisplays.tsx) mostram por cima da
// arte.

export type Screen = { field: string; canvas: HTMLCanvasElement; context: CanvasRenderingContext2D; base: CanvasImageSource;
  texture: THREE.CanvasTexture; material: THREE.MeshStandardMaterial; drawn: string };
export type Displays = { screens: Screen[]; needle?: THREE.Object3D };
export type Live = { levels: Levels; spectrum: number[] | null };

const empty = (displays: Displays) => !displays.screens.length && !displays.needle;

// Troca o material das telas por cópias com textura de canvas. As cópias
// entram em `owned` para serem descartadas com o equipamento.
export function attachDisplays(model: THREE.Object3D, owned: THREE.Material[]): Displays | undefined {
  const displays: Displays = { screens: [] };
  model.traverse((object) => {
    if (object.userData.part === 'Needle') displays.needle = object;
    const field = object.userData.displayField;
    if (typeof field !== 'string' || !(object instanceof THREE.Mesh)) return;
    const original = object.material as THREE.MeshStandardMaterial;
    const image = original.map?.image as (CanvasImageSource & { width: number; height: number }) | undefined;
    // Telas com luz própria na arte (o VU do compressor) ficam como estão.
    if (!original.map || !image?.width || original.emissiveMap) return;
    const canvas = document.createElement('canvas');
    canvas.width = image.width;
    canvas.height = image.height;
    const context = canvas.getContext('2d');
    if (!context) return;
    context.drawImage(image, 0, 0);
    const texture = new THREE.CanvasTexture(canvas);
    for (const key of ['flipY', 'colorSpace', 'channel', 'wrapS', 'wrapT'] as const) (texture as unknown as Record<string, unknown>)[key] = original.map[key];
    texture.offset.copy(original.map.offset);
    texture.repeat.copy(original.map.repeat);
    texture.anisotropy = 8;
    const material = original.clone();
    material.map = texture;
    // A tela tem luz própria: o que se desenha nela não depende da luz da sala.
    material.emissive = new THREE.Color(0xffffff);
    material.emissiveMap = texture;
    material.emissiveIntensity = 0;
    object.material = material;
    owned.push(material);
    displays.screens.push({ field, canvas, context, base: image, texture, material, drawn: '' });
  });
  return empty(displays) ? undefined : displays;
}

export function disposeDisplays(displays: Displays | undefined) {
  displays?.screens.forEach((screen) => screen.texture.dispose());
}

// Redesenha as telas e gira o ponteiro. Devolve true se algo mudou, para a
// cena só renderizar de novo quando precisa.
export function drawDisplays(displays: Displays, gear: GearAsset, instanceId: string, values: Record<string, number>,
  powered: boolean, live: Live): boolean {
  const reduction = powered ? Math.max(0, live.levels.reduction?.[instanceId] ?? 0) : 0;
  let changed = false;
  if (displays.needle) {
    // Pivô do GLB: −54° em repouso (0 dB) até +54° no fim da escala.
    const limit = -(gear.meterRangeDb?.[0] ?? -20), needle = gear.needle;
    const rest = needle?.restDeg ?? 54, end = needle?.minDeg ?? -54;
    const degrees = rest - (rest - end) * Math.min(reduction, limit) / limit;
    const angle = THREE.MathUtils.degToRad(-degrees);
    if (Math.abs(displays.needle.rotation.y - angle) > 1e-4) { displays.needle.rotation.set(0, angle, 0); changed = true; }
  }
  for (const screen of displays.screens) {
    screen.material.emissiveIntensity = powered ? 0.55 : 0;
    const key = screen.field === 'screen' ? eqKey(gear, values, powered, live.spectrum)
      : screen.field === 'meter' ? `${powered}:${reduction.toFixed(1)}`
        : `${powered}:${live.levels.loudness?.shortTerm.toFixed(1)}:${live.levels.loudness?.truePeak.toFixed(1)}`;
    if (key === screen.drawn) continue;
    screen.drawn = key;
    const { context, canvas, base } = screen;
    context.drawImage(base, 0, 0, canvas.width, canvas.height);
    if (powered) {
      if (screen.field === 'screen') drawEq(context, canvas, gear, values, live.spectrum);
      else if (screen.field === 'meter' && !displays.needle) drawReduction(context, canvas, reduction / -(gear.meterRangeDb?.[0] ?? -12));
      else if (screen.field === 'display') drawLoudness(context, canvas, live.levels.loudness);
    }
    screen.texture.needsUpdate = true;
    changed = true;
  }
  return changed;
}

function eqKey(gear: GearAsset, values: Record<string, number>, powered: boolean, spectrum: number[] | null) {
  return `${powered}:${gear.controls.map((control) => values[parameterKey(control)]).join(',')}:${spectrum?.map((db) => Math.round(db)).join(',')}`;
}

// Mesma escala do gráfico 2D (EqGraph.tsx): 20 Hz a 20 kHz em log, ±18 dB.
const minHz = 20, maxHz = 20000, rangeDb = 18, spectrumFloor = -90;
const plot = Array.from({ length: 240 }, (_, i) => minHz * (maxHz / minHz) ** (i / 239));

function drawEq(context: CanvasRenderingContext2D, canvas: HTMLCanvasElement, gear: GearAsset, values: Record<string, number>,
  spectrum: number[] | null) {
  const { width, height } = canvas;
  const pad = height * 0.04;
  const xOf = (hz: number) => width * Math.log(hz / minHz) / Math.log(maxHz / minHz);
  const yOf = (db: number) => height / 2 - Math.max(-rangeDb * 1.3, Math.min(rangeDb * 1.3, db)) / rangeDb * (height / 2 - pad);
  if (spectrum) {
    context.beginPath();
    context.moveTo(0, height);
    spectrum.forEach((db, band) => {
      const hz = spectrumBandHz(band);
      if (hz <= maxHz) context.lineTo(xOf(hz), height * Math.min(Math.max(db / spectrumFloor, 0), 1));
    });
    context.lineTo(xOf(Math.min(spectrumBandHz(spectrum.length - 1), maxHz)), height);
    context.closePath();
    context.fillStyle = 'rgba(127, 199, 212, 0.22)';
    context.fill();
    context.strokeStyle = 'rgba(143, 211, 223, 0.6)';
    context.lineWidth = Math.max(1, height / 280);
    context.stroke();
  }
  const named = Object.fromEntries(gear.controls.map((control) => [control.id, values[parameterKey(control)] ?? control.value]));
  const response = studioEqResponse({ ...named, level: 0 }, plot, 48000);
  context.beginPath();
  plot.forEach((hz, i) => (i ? context.lineTo(xOf(hz), yOf(response[i])) : context.moveTo(xOf(hz), yOf(response[i]))));
  context.strokeStyle = '#f2c879';
  context.lineWidth = Math.max(2, height / 110);
  context.shadowColor = 'rgba(242, 200, 121, 0.55)';
  context.shadowBlur = height / 60;
  context.stroke();
  context.shadowBlur = 0;
}

// A barra de redução acende os segmentos da direita (0 dB) para a esquerda.
// Os 24 segmentos são os da arte apagada.
function drawReduction(context: CanvasRenderingContext2D, canvas: HTMLCanvasElement, fraction: number) {
  const { width, height } = canvas;
  const segments = 24, left = width * 0.019, right = width * 0.981, pitch = (right - left) / segments;
  const lit = Math.round(Math.min(1, Math.max(0, fraction)) * segments);
  context.fillStyle = '#ffb357';
  context.shadowColor = 'rgba(255, 157, 58, 0.6)';
  context.shadowBlur = height / 20;
  for (let segment = segments - lit; segment < segments; ++segment)
    context.fillRect(left + segment * pitch + pitch * 0.12, height * 0.15, pitch * 0.7, height * 0.7);
  context.shadowBlur = 0;
}

const lufsText = (value?: number) => value === undefined || value < -70 ? '—' : value.toFixed(1).replace('-', '−');

function drawLoudness(context: CanvasRenderingContext2D, canvas: HTMLCanvasElement, loudness: Levels['loudness']) {
  const { width, height } = canvas;
  context.textAlign = 'center';
  context.textBaseline = 'middle';
  context.shadowColor = 'rgba(255, 179, 87, 0.6)';
  context.shadowBlur = height / 25;
  context.fillStyle = '#ffcf7d';
  context.font = `600 ${Math.round(height * 0.3)}px system-ui, sans-serif`;
  context.fillText(`${lufsText(loudness?.shortTerm)} LUFS`, width / 2, height * 0.3);
  const hot = loudness !== undefined && loudness.truePeak > -1;
  context.fillStyle = hot ? '#ff7a59' : '#e0b46a';
  context.font = `${Math.round(height * 0.18)}px system-ui, sans-serif`;
  context.fillText(`${lufsText(loudness?.truePeak)} dBTP`, width / 2, height * 0.75);
  context.shadowBlur = 0;
}
