import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';
import { gearModelUrl, parameterKey, type GearAsset, type GearParameter } from '../catalog';
import { dragValue } from '../workspace';
import { attachDisplays, disposeDisplays, drawDisplays, type Displays, type Live } from './displays';

// Bancada 3D do rig. Sem React: a cena é imperativa e o componente Rig3D só
// repassa o estado. Cada GLB traz pivôs com parameterId e moduleOffset; os
// valores continuam vindo do motor, como no painel 2D.

export type Unit = { id: string; gear: GearAsset; values: Record<string, number>; powered: boolean };
export type View = 'all' | 'board' | 'stack' | 'focus';
export type Hover = { unit: Unit; control?: GearParameter; power?: boolean; x: number; y: number; dragging?: boolean };
type Callbacks = {
  onParameter: (unit: Unit, control: GearParameter, value: number) => void;
  onPower: (unit: Unit) => void;
  onSelect: (unit: Unit) => void;
  onHover: (hover: Hover | null) => void;
  onFocus: (unit: Unit) => void;
  onStatus: (status: 'loading' | 'ready' | 'error' | 'empty') => void;
};

const V = (x = 0, y = 0, z = 0) => new THREE.Vector3(x, y, z);
const isPedal = (gear: GearAsset) => gear.category === 'Pedais';

// Um GLB por modelo, baixado uma vez. Cada instância do rig é um clone.
const models = new Map<string, Promise<THREE.Group>>();
async function loadModel(gear: GearAsset) {
  const url = gearModelUrl(gear);
  if (!models.has(url)) {
    const promise = (async () => {
      const response = await fetch(url);
      if (!response.ok) throw new Error(`Modelo 3D ausente: ${gear.name}`);
      let bytes = new Uint8Array(await response.arrayBuffer());
      // O servidor pode ou não ter descomprimido: o gzip começa com 1f 8b.
      if (bytes[0] === 0x1f && bytes[1] === 0x8b) {
        const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
        bytes = new Uint8Array(await new Response(stream).arrayBuffer());
      }
      const gltf = await new GLTFLoader().parseAsync(bytes.buffer, '');
      gltf.scene.traverse((object) => {
        if (!(object instanceof THREE.Mesh)) return;
        const material = object.material as THREE.MeshStandardMaterial;
        // Recortes com alfa: teste de alfa evita a ordenação de transparências.
        if (material.transparent) { material.alphaTest = 0.45; material.transparent = false; material.depthWrite = true; }
        if (material.map) material.map.anisotropy = 8;
        material.envMapIntensity = 0.55;
        object.castShadow = !material.alphaTest;
        object.receiveShadow = true;
      });
      return gltf.scene;
    })();
    models.set(url, promise);
    promise.catch(() => models.delete(url));
  }
  return models.get(url)!;
}

type Light = { material: THREE.MeshStandardMaterial; color: THREE.Color; intensity: number };
type Lever = { node: THREE.Object3D; axis: 'x' | 'z'; angle: number };
type Record3D = {
  unit: Unit; root: THREE.Group; model: THREE.Object3D; nodes: Map<string, THREE.Object3D>;
  levers: Map<string, Lever>; rest: Map<THREE.Object3D, number>; lights: Light[]; owned: THREE.Material[];
  rocker?: THREE.Object3D; plunger?: THREE.Object3D; marker: THREE.Mesh; pedal: boolean;
  // Caixa do modelo no espaço do próprio equipamento, medida antes de entrar na cena.
  bounds: THREE.Box3;
  // Só nas caixas: a alça de cima e a altura da tampa sem ela.
  straps: THREE.Object3D[]; lid: number;
  // Telas e ponteiro ligados ao motor (Série 04).
  displays?: Displays;
};

function visualKey(control: GearParameter) { return control.visualKey ?? parameterKey(control); }

export class Stage {
  private renderer: THREE.WebGLRenderer;
  private scene = new THREE.Scene();
  private camera = new THREE.PerspectiveCamera(32, 1, 0.01, 40);
  private controls: OrbitControls;
  private key = new THREE.DirectionalLight(0xffefd8, 2.1);
  private world = new THREE.Group();
  private board = new THREE.Group();
  private stack = new THREE.Group();
  private wires = new THREE.Group();
  private records = new Map<string, Record3D>();
  private built: THREE.Object3D[] = [];
  private structure = '';
  private version = 0;
  private frameRequest = 0;
  private hoverRequest = 0;
  private view: View = 'all';
  private selected?: string;
  private disabled = false;
  private ready = false;
  private live: Live = { levels: { input: 0, output: 0 }, spectrum: null };
  private gesture?: { pointer: number; x: number; y: number; record: Record3D; control?: GearParameter; power?: boolean;
    value: number; moved: boolean };
  private raycaster = new THREE.Raycaster();
  private markerGeometry = new THREE.BoxGeometry(1, 1, 1);
  private resizeObserver: ResizeObserver;
  private materials = {
    chassis: new THREE.MeshStandardMaterial({ color: 0x1b1c1f, metalness: 0.35, roughness: 0.55 }),
    felt: new THREE.MeshStandardMaterial({ color: 0x2a2a2d, metalness: 0, roughness: 0.95 }),
    trim: new THREE.MeshStandardMaterial({ color: 0xc7b08a, metalness: 0.75, roughness: 0.32 }),
    cable: new THREE.MeshStandardMaterial({ color: 0x151517, metalness: 0.05, roughness: 0.7 }),
    lead: new THREE.MeshStandardMaterial({ color: 0x7c6a4f, metalness: 0.1, roughness: 0.6 }),
    marker: new THREE.MeshBasicMaterial({ color: 0xd9bd86 }),
  };

  constructor(private host: HTMLElement, private callbacks: Callbacks) {
    this.renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true, powerPreference: 'high-performance' });
    this.renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
    this.renderer.shadowMap.enabled = true;
    this.renderer.shadowMap.type = THREE.PCFSoftShadowMap;
    this.renderer.toneMapping = THREE.NeutralToneMapping;
    this.renderer.toneMappingExposure = 1.05;
    const canvas = this.renderer.domElement;
    canvas.className = 'stage3d-canvas';
    host.appendChild(canvas);

    const environment = new THREE.PMREMGenerator(this.renderer);
    this.scene.environment = environment.fromScene(new RoomEnvironment(), 0.04).texture;
    this.scene.environmentIntensity = 0.55;
    environment.dispose();
    this.scene.add(new THREE.HemisphereLight(0xfff4e2, 0x1c1b1a, 0.9));
    this.key.position.set(-1.2, 2.8, 1.6);
    this.key.castShadow = true;
    this.key.shadow.mapSize.set(2048, 2048);
    this.key.shadow.bias = -0.0002;
    this.key.shadow.normalBias = 0.0008;
    this.scene.add(this.key, this.key.target);
    for (const [x, y, z, color, strength] of [[1.4, 1.1, 1.2, 0xdbe7ff, 0.7], [0.8, 1.2, -1.6, 0xe2eaff, 0.8]] as const) {
      const fill = new THREE.DirectionalLight(color, strength); fill.position.set(x, y, z); this.scene.add(fill);
    }
    this.scene.add(this.floor(), this.world);
    this.world.add(this.board, this.stack, this.wires);

    this.controls = new OrbitControls(this.camera, canvas);
    this.controls.minDistance = 0.08;
    this.controls.maxDistance = 9;
    this.controls.maxPolarAngle = Math.PI / 2 - 0.02;
    this.controls.screenSpacePanning = true;
    this.controls.zoomSpeed = 1.1;
    // A roda amplia na direção do cursor: dá para mirar um knob.
    this.controls.zoomToCursor = true;
    this.controls.addEventListener('change', () => this.invalidate());
    // Antes dos ouvintes da órbita: um knob agarrado não gira a câmera.
    for (const type of ['pointerdown', 'pointermove', 'pointerup', 'pointercancel'] as const)
      canvas.addEventListener(type, this.pointer, { capture: true });
    canvas.addEventListener('pointerleave', this.leave);
    canvas.addEventListener('dblclick', this.doubleClick);
    this.resizeObserver = new ResizeObserver(() => this.resize());
    this.resizeObserver.observe(host);
    this.resize();
  }

  // Piso com borda que some no fundo da página.
  private floor() {
    const size = 256, canvas = document.createElement('canvas');
    canvas.width = canvas.height = size;
    const context = canvas.getContext('2d')!;
    const gradient = context.createRadialGradient(size / 2, size / 2, 0, size / 2, size / 2, size / 2);
    gradient.addColorStop(0, '#fff'); gradient.addColorStop(0.55, '#888'); gradient.addColorStop(1, '#000');
    context.fillStyle = gradient; context.fillRect(0, 0, size, size);
    const fade = new THREE.CanvasTexture(canvas);
    const material = new THREE.MeshStandardMaterial({ color: 0x3a3733, roughness: 0.92, metalness: 0, alphaMap: fade, transparent: true, depthWrite: false });
    const floor = new THREE.Mesh(new THREE.PlaneGeometry(7, 7), material);
    floor.rotation.x = -Math.PI / 2;
    floor.receiveShadow = true;
    floor.userData.omit = true;
    return floor;
  }

  private invalidate() {
    if (this.frameRequest) return;
    this.frameRequest = requestAnimationFrame(() => { this.frameRequest = 0; this.renderer.render(this.scene, this.camera); });
  }

  private resize() {
    const width = this.host.clientWidth, height = this.host.clientHeight;
    if (!width || !height) return;
    this.camera.aspect = width / height;
    this.camera.updateProjectionMatrix();
    this.renderer.setSize(width, height, false);
    this.invalidate();
  }

  setDisabled(disabled: boolean) { this.disabled = disabled; }

  setView(view: View) { this.view = view; this.frame(); }

  setSelected(id: string | undefined) {
    if (this.selected === id) return;
    this.selected = id;
    for (const record of this.records.values()) record.marker.visible = record.unit.id === id;
    if (this.view === 'focus') this.frame();
    this.invalidate();
  }

  zoom(factor: number) {
    const offset = this.camera.position.clone().sub(this.controls.target);
    const distance = THREE.MathUtils.clamp(offset.length() / factor, this.controls.minDistance, this.controls.maxDistance);
    this.camera.position.copy(this.controls.target).add(offset.setLength(distance));
    this.controls.update();
  }

  // Recria a cena só quando muda a lista de equipamentos; knobs e bypass
  // só giram pivôs e acendem LEDs.
  async setUnits(units: Unit[]) {
    const structure = units.map((unit) => `${unit.id}:${unit.gear.id}`).join('|');
    if (structure === this.structure) {
      for (const unit of units) { const record = this.records.get(unit.id); if (record) { record.unit = unit; this.apply(record); } }
      this.invalidate();
      return;
    }
    this.structure = structure;
    const version = ++this.version;
    if (!units.length) { this.clear(); this.ready = true; this.callbacks.onStatus('empty'); this.invalidate(); return; }
    this.callbacks.onStatus('loading');
    try {
      const prototypes = await Promise.all(units.map((unit) => loadModel(unit.gear)));
      if (version !== this.version) return;
      this.clear();
      units.forEach((unit, index) => this.add(unit, prototypes[index]));
      this.layout(units);
      for (const record of this.records.values()) this.apply(record);
      this.ready = true;
      this.frame();
      this.callbacks.onStatus('ready');
    } catch (error) {
      if (version !== this.version) return;
      console.error(error);
      this.structure = '';
      this.callbacks.onStatus('error');
    }
  }

  private clear() {
    this.ready = false;
    for (const record of this.records.values()) {
      record.root.removeFromParent();
      disposeDisplays(record.displays);
      record.owned.forEach((material) => material.dispose());
    }
    this.records.clear();
    for (const object of this.built) {
      object.removeFromParent();
      object.traverse((child) => { if (child instanceof THREE.Mesh) child.geometry.dispose(); });
    }
    this.built = [];
  }

  private add(unit: Unit, prototype: THREE.Group) {
    const model = prototype.clone(true);
    const root = new THREE.Group();
    root.add(model);
    root.userData.unit = unit.id;
    const record: Record3D = { unit, root, model, nodes: new Map(), levers: new Map(), rest: new Map(), lights: [], owned: [],
      marker: new THREE.Mesh(this.markerGeometry, this.materials.marker), pedal: isPedal(unit.gear), bounds: new THREE.Box3(), straps: [], lid: -Infinity };
    const cabinet = unit.gear.category === 'Gabinetes';
    root.updateMatrixWorld(true);
    // O microfone fica na frente da caixa: fora da medida, senão o amp
    // alinha pela ponta dele e sai da caixa.
    model.traverse((object) => {
      if (!(object instanceof THREE.Mesh)) return;
      let strap: THREE.Object3D | undefined;
      for (let parent: THREE.Object3D | null = object; parent; parent = parent.parent) {
        if (parent.userData.isMicrophone) return;
        // Alça de cima; as embutidas nas laterais não atrapalham o amp. O
        // GLTFLoader troca os espaços do nome por "_".
        if (cabinet && /^(Handle|Carry_strap)/.test(parent.name)) strap = parent;
        else if (parent.name.startsWith('Recessed_handle')) strap = undefined;
      }
      if (!object.geometry.boundingBox) object.geometry.computeBoundingBox();
      const box = object.geometry.boundingBox!.clone().applyMatrix4(object.matrixWorld);
      record.bounds.union(box);
      if (!strap) record.lid = Math.max(record.lid, box.max.y);
      else if (!record.straps.includes(strap)) record.straps.push(strap);
    });
    model.traverse((object) => {
      const data = object.userData;
      if (data.parameterId != null) {
        const key = typeof data.controlKey === 'string' ? data.controlKey.replace('/', ':') : `${data.moduleOffset ?? 0}:${data.parameterId}`;
        record.nodes.set(key, object);
        object.userData.control = key;
        record.rest.set(object, object.position.z);
        const lever = object.children.find((child) => child.userData.lever || child.userData.part === 'Lever');
        if (lever) {
          const axis = Math.abs(lever.rotation.z) > Math.abs(lever.rotation.x) ? 'z' : 'x';
          record.levers.set(key, { node: lever, axis, angle: Math.abs(lever.rotation[axis]) || 0.54 });
        }
      }
      if (data.part === 'Plunger') record.plunger = object;
      if (data.isRocker) record.rocker = object.children.find((child) => child.name.startsWith('Power'));
      if (data.part === 'Power') record.rocker = object;
      if (object instanceof THREE.Mesh) {
        const material = object.material as THREE.MeshStandardMaterial;
        if (!material.emissive || material.emissive.getHex() === 0) return;
        let status = false;
        for (let parent: THREE.Object3D | null = object; parent && parent !== model; parent = parent.parent) {
          const part = parent.userData;
          if (part.isStatus || part.isRocker || ['Status', 'Lens', 'Core', 'Power'].includes(part.part)) status = true;
        }
        if (!status) return;
        const copy = material.clone();
        object.material = copy;
        record.owned.push(copy);
        record.lights.push({ material: copy, color: copy.color.clone(), intensity: copy.emissiveIntensity });
      }
    });
    if (record.plunger) record.plunger.userData.rest = record.plunger.position.y;
    record.displays = attachDisplays(model, record.owned);
    record.marker.visible = unit.id === this.selected;
    record.marker.userData.omit = true;
    root.add(record.marker);
    this.records.set(unit.id, record);
    (record.pedal ? this.board : this.stack).add(root);
  }

  // Pedais numa pedaleira na frente, em ordem da cadeia, da esquerda para a
  // direita. Amps, caixas e racks atrás: cada amp com a caixa que o segue
  // numa coluna, e os racks empilhados numa coluna própria.
  private layout(units: Unit[]) {
    const bounds = (record: Record3D) => record.bounds.clone();
    const pedals = units.map((unit) => this.records.get(unit.id)!).filter((record) => record.pedal);
    const gear = units.map((unit) => this.records.get(unit.id)!).filter((record) => !record.pedal);

    type Column = { amp?: Record3D; cab?: Record3D; racks: Record3D[] };
    const columns: Column[] = [];
    const racks: Column = { racks: [] };
    for (const record of gear) {
      const category = record.unit.gear.category;
      const last = columns.at(-1);
      if (category === 'Amplificadores') columns.push({ amp: record, racks: [] });
      else if (category === 'Gabinetes') { if (last?.amp && !last.cab) last.cab = record; else columns.push({ cab: record, racks: [] }); }
      else racks.racks.push(record);
    }
    if (racks.racks.length) columns.push(racks);
    const sizes = columns.map((column) => [column.cab, column.amp, ...column.racks].filter(Boolean)
      .map((record) => bounds(record!).getSize(V())));
    const widths = sizes.map((list) => Math.max(...list.map((size) => size.x)));
    const gap = 0.07;
    let x = -(widths.reduce((sum, width) => sum + width, 0) + gap * Math.max(0, columns.length - 1)) / 2;
    const front = -0.12;
    columns.forEach((column, index) => {
      let y = 0;
      const center = x + widths[index] / 2;
      for (const record of [column.cab, column.amp, ...column.racks]) {
        if (!record) continue;
        const box = bounds(record);
        record.root.position.set(center - (box.min.x + box.max.x) / 2, y - box.min.y + 0.002, front - box.max.z);
        // Com o amp em cima, ele apoia na tampa e a alça da caixa fica dobrada
        // embaixo dele; sem isso o cabeçote flutuava na altura da alça.
        const covered = record === column.cab && !!(column.amp || column.racks.length);
        for (const strap of record.straps) strap.visible = !covered;
        y += (covered ? record.lid : box.max.y) - box.min.y + 0.004;
        const size = box.getSize(V());
        record.marker.scale.set(size.x * 0.6, 0.003, 0.004);
        record.marker.position.set((box.min.x + box.max.x) / 2, box.min.y + 0.0015, box.max.z + 0.006);
      }
      x += widths[index] + gap;
    });

    if (!pedals.length) { this.board.visible = false; this.world.updateMatrixWorld(true); return; }
    this.board.visible = true;
    const pedalGap = 0.032, limit = 1.05;
    const rows: { record: Record3D; size: THREE.Vector3; box: THREE.Box3 }[][] = [[]];
    let rowWidth = 0;
    for (const record of pedals) {
      const box = bounds(record), size = box.getSize(V());
      if (rows.at(-1)!.length && rowWidth + size.x > limit) { rows.push([]); rowWidth = 0; }
      rows.at(-1)!.push({ record, size, box });
      rowWidth += size.x + pedalGap;
    }
    const rowWidths = rows.map((row) => row.reduce((sum, entry) => sum + entry.size.x, 0) + pedalGap * (row.length - 1));
    const rowDepths = rows.map((row) => Math.max(...row.map((entry) => entry.size.z)) + 0.05);
    const width = Math.max(0.42, ...rowWidths) + 0.07, depth = rowDepths.reduce((sum, value) => sum + value, 0) + 0.03;
    const chassis = this.box(this.board, this.materials.chassis, 0, -0.016, 0, width, 0.03, depth);
    this.box(chassis, this.materials.felt, 0, 0.0155, 0, width - 0.03, 0.002, depth - 0.02);
    this.box(chassis, this.materials.trim, 0, -0.004, depth / 2 + 0.0008, width - 0.03, 0.004, 0.0015);
    // A pedaleira inclina na direção de quem toca, como no chão do palco.
    // Ao lado dos amps, a pedaleira cresce um pouco para os knobs aparecerem.
    const scale = columns.length ? 1.3 : 1;
    this.board.scale.setScalar(scale);
    this.board.rotation.x = 0.1;
    this.board.position.set(0, (0.04 + depth * 0.05) * scale, 0.16 + depth * scale / 2);
    let z = depth / 2 - 0.02;
    let previous: { output: THREE.Vector3; row: number; z: number } | undefined;
    rows.forEach((row, rowIndex) => {
      const rowCenter = z - rowDepths[rowIndex] / 2;
      let cursor = -rowWidths[rowIndex] / 2;
      for (const { record, size, box } of row) {
        const cx = cursor + size.x / 2;
        record.root.position.set(cx - (box.min.x + box.max.x) / 2, 0.0005 - box.min.y, rowCenter - (box.min.z + box.max.z) / 2);
        record.marker.scale.set(Math.min(0.045, size.x * 0.6), 0.003, 0.004);
        record.marker.position.set((box.min.x + box.max.x) / 2, box.min.y + 0.0015, box.max.z + 0.012);
        const jackZ = rowCenter - size.z * 0.22, jackY = 0.016;
        const input = V(cx - size.x / 2 - 0.004, jackY, jackZ), output = V(cx + size.x / 2 + 0.004, jackY, jackZ);
        if (previous) {
          const points = previous.row === rowIndex
            // Pedais vizinhos: um laço curto por trás, entre os dois.
            ? [previous.output, V(previous.output.x + 0.006, jackY + 0.002, jackZ - 0.016), V((previous.output.x + input.x) / 2, jackY + 0.005, jackZ - 0.042),
              V(input.x - 0.006, jackY + 0.002, jackZ - 0.016), input]
            : [previous.output, V(width / 2 - 0.012, jackY + 0.01, previous.z), V(width / 2 - 0.02, jackY + 0.01, z + 0.012),
              V(-width / 2 + 0.02, jackY + 0.01, z + 0.012), V(-width / 2 + 0.012, jackY + 0.01, jackZ), input];
          this.cable(this.board, points, 0.0032, this.materials.cable);
        }
        previous = { output, row: rowIndex, z: jackZ };
        cursor += size.x + pedalGap;
      }
      z -= rowDepths[rowIndex];
    });
    // Saída da pedaleira até o primeiro amp, pelo chão.
    const amp = columns.find((column) => column.amp)?.amp;
    this.world.updateMatrixWorld(true);
    if (previous && amp) {
      const start = this.board.localToWorld(previous.output.clone());
      const box = new THREE.Box3().setFromObject(amp.root);
      const end = V(box.min.x + 0.05, box.min.y + (box.max.y - box.min.y) * 0.45, box.max.z + 0.004);
      this.cable(this.wires, [start, V(start.x + 0.06, 0.01, start.z - 0.03), V(start.x + 0.1, 0.006, (start.z + end.z) / 2),
        V(end.x - 0.06, 0.006, end.z + 0.12), V(end.x, end.y - 0.12, end.z + 0.07), V(end.x, end.y, end.z + 0.03), end], 0.0045, this.materials.lead);
    }
  }

  private box(parent: THREE.Object3D, material: THREE.Material, x: number, y: number, z: number, width: number, height: number, depth: number) {
    const mesh = new THREE.Mesh(new THREE.BoxGeometry(width, height, depth), material);
    mesh.position.set(x, y, z);
    mesh.castShadow = mesh.receiveShadow = true;
    parent.add(mesh);
    if (parent === this.board || parent === this.stack || parent === this.wires) this.built.push(mesh);
    return mesh;
  }

  private cable(parent: THREE.Object3D, points: THREE.Vector3[], radius: number, material: THREE.Material) {
    const curve = new THREE.CatmullRomCurve3(points);
    const mesh = new THREE.Mesh(new THREE.TubeGeometry(curve, Math.max(40, points.length * 12), radius, 8, false), material);
    mesh.castShadow = true;
    mesh.userData.omit = true;
    parent.add(mesh);
    this.built.push(mesh);
  }

  private apply(record: Record3D) {
    const { unit, nodes } = record;
    for (const control of unit.gear.controls) {
      const key = visualKey(control);
      const node = nodes.get(key);
      const value = unit.values[parameterKey(control)];
      if (!node || value === undefined) continue;
      const ratio = THREE.MathUtils.clamp((value - control.min) / ((control.max - control.min) || 1), 0, 1);
      const lever = record.levers.get(key);
      if (lever) lever.node.rotation[lever.axis] = lever.angle * (1 - 2 * ratio);
      else if (control.type === 'slider') node.position.z = record.rest.get(node)! - (ratio - 0.5) * (control.travel ?? 0) * 0.001;
      else if (control.type === 'treadle') node.rotation.set((0.5 - ratio) * 0.384, 0, 0);
      else node.rotation.set(0, (0.5 - ratio) * Math.PI * 1.5, 0);
    }
    for (const light of record.lights) {
      light.material.emissiveIntensity = unit.powered ? light.intensity : 0;
      light.material.color.copy(light.color).multiplyScalar(unit.powered ? 1 : 0.12);
    }
    if (record.rocker) record.rocker.rotation.x = unit.powered ? -0.17 : 0.17;
    if (record.displays) drawDisplays(record.displays, unit.gear, unit.id, unit.values, unit.powered, this.live);
  }

  // Leituras do motor para os visores: só renderiza de novo se algo mudou.
  setLive(live: Live) {
    this.live = live;
    let changed = false;
    for (const record of this.records.values()) {
      const { displays, unit } = record;
      if (displays && drawDisplays(displays, unit.gear, unit.id, unit.values, unit.powered, live)) changed = true;
    }
    if (changed) this.invalidate();
  }

  // Enquadra a vista pedida com folga para os botões flutuantes.
  private frame() {
    if (!this.ready) return;
    const focus = this.view === 'focus' ? this.records.get(this.selected ?? '') : undefined;
    const targets = [...this.records.values()].filter((record) => focus ? record === focus
      : this.view === 'board' ? record.pedal : this.view === 'stack' ? !record.pedal : true);
    this.world.updateMatrixWorld(true);
    const box = new THREE.Box3();
    for (const record of targets.length ? targets : [...this.records.values()]) box.expandByObject(record.model);
    if (box.isEmpty()) box.set(V(-0.4, 0, -0.3), V(0.4, 0.6, 0.3));
    const pedalOnly = focus ? focus.pedal : this.view === 'board';
    const direction = (pedalOnly ? V(0, 1, 0.42) : this.view === 'stack' || focus ? V(0.18, 0.16, 1) : V(0.14, 0.5, 1)).normalize();
    // Distância mínima para os oito cantos caberem, com folga para os botões.
    const center = box.getCenter(V());
    const right = V().crossVectors(V(0, 1, 0), direction).normalize(), up = V().crossVectors(direction, right);
    const tanV = Math.tan(THREE.MathUtils.degToRad(this.camera.fov) / 2) * 0.84, tanH = tanV * this.camera.aspect * 0.98;
    let distance = 0.1;
    for (const x of [box.min.x, box.max.x]) for (const y of [box.min.y, box.max.y]) for (const z of [box.min.z, box.max.z]) {
      const corner = V(x, y, z).sub(center);
      const depth = corner.dot(direction);
      distance = Math.max(distance, depth + Math.abs(corner.dot(right)) / tanH, depth + Math.abs(corner.dot(up)) / tanV);
    }
    this.controls.target.copy(center);
    this.camera.position.copy(center).addScaledVector(direction, distance);
    this.camera.near = Math.max(0.005, distance / 100);
    this.camera.updateProjectionMatrix();
    // Sombra só onde há equipamento: mais nitidez com o mesmo mapa.
    const all = new THREE.Box3().setFromObject(this.world);
    const span = Math.max(0.6, all.getSize(V()).length() * 0.62);
    Object.assign(this.key.shadow.camera, { left: -span, right: span, top: span, bottom: -span, near: 0.1, far: 8 });
    this.key.target.position.copy(all.getCenter(V()));
    this.key.position.copy(this.key.target.position).add(V(-1.2, 2.8, 1.6));
    this.key.shadow.camera.updateProjectionMatrix();
    this.controls.update();
    this.invalidate();
  }

  reframe() { this.frame(); }

  private hit(event: PointerEvent | MouseEvent) {
    const rect = this.renderer.domElement.getBoundingClientRect();
    this.raycaster.setFromCamera(new THREE.Vector2((event.clientX - rect.left) / rect.width * 2 - 1,
      1 - (event.clientY - rect.top) / rect.height * 2), this.camera);
    const found = this.raycaster.intersectObject(this.world, true).find((intersection) => {
      for (let object: THREE.Object3D | null = intersection.object; object; object = object.parent)
        if (!object.visible || object.userData.omit) return false;
      return true;
    });
    if (!found) return undefined;
    let control: string | undefined, unit: string | undefined, power = false;
    for (let object: THREE.Object3D | null = found.object; object; object = object.parent) {
      const data = object.userData;
      if (data.control && !control) control = data.control;
      if (data.unit) unit = data.unit;
      if (data.part === 'Plunger' || data.part === 'Bypass' || data.part === 'Power' || data.isRocker) power = true;
    }
    const record = unit ? this.records.get(unit) : undefined;
    if (!record) return undefined;
    const parameter = control ? record.unit.gear.controls.find((entry) => visualKey(entry) === control) : undefined;
    return { record, control: parameter, power: power && !parameter };
  }

  private report(event: PointerEvent, target: ReturnType<Stage['hit']>, dragging = false) {
    const rect = this.renderer.domElement.getBoundingClientRect();
    this.renderer.domElement.style.cursor = !target ? '' : dragging ? 'ns-resize'
      : target.control ? (target.control.type === 'switch' ? 'pointer' : 'ns-resize') : 'pointer';
    this.callbacks.onHover(target && (target.control || target.power)
      ? { unit: target.record.unit, control: target.control, power: target.power, x: event.clientX - rect.left, y: event.clientY - rect.top, dragging }
      : null);
  }

  private pointer = (event: PointerEvent) => {
    if (!this.ready) return;
    const gesture = this.gesture;
    if (event.type === 'pointerdown') {
      if (gesture || event.button !== 0 || !event.isPrimary) return;
      const target = this.hit(event);
      if (!target) return;
      const value = target.control ? target.record.unit.values[parameterKey(target.control)] : 0;
      this.gesture = { pointer: event.pointerId, x: event.clientX, y: event.clientY, record: target.record,
        control: target.control, power: target.power, value, moved: false };
      // Knob agarrado: a câmera fica parada até soltar.
      if (target.control && !this.disabled) {
        this.controls.enabled = false;
        this.renderer.domElement.setPointerCapture(event.pointerId);
        event.stopImmediatePropagation();
      }
      return;
    }
    if (event.type === 'pointermove' && !gesture) {
      if (this.hoverRequest) return;
      this.hoverRequest = requestAnimationFrame(() => { this.hoverRequest = 0; this.report(event, this.hit(event)); });
      return;
    }
    if (!gesture || gesture.pointer !== event.pointerId) return;
    const dx = event.clientX - gesture.x, dy = gesture.y - event.clientY;
    if (event.type === 'pointermove') {
      if (!gesture.moved && Math.hypot(dx, dy) > 3) gesture.moved = true;
      const control = gesture.control;
      if (!control || this.disabled || control.type === 'switch' || !gesture.moved) return;
      gesture.x = event.clientX; gesture.y = event.clientY;
      gesture.value = dragValue(gesture.value, control.min, control.max, Math.abs(dy) >= Math.abs(dx) ? dy : dx, event.shiftKey);
      const value = control.id === 'semitones' ? Math.round(gesture.value) : gesture.value;
      this.callbacks.onParameter(gesture.record.unit, control, value);
      this.report(event, { record: gesture.record, control, power: false }, true);
      return;
    }
    // pointerup ou pointercancel
    this.gesture = undefined;
    this.controls.enabled = true;
    if (event.type !== 'pointerup' || gesture.moved) { this.report(event, this.hit(event)); return; }
    const { record, control } = gesture;
    this.callbacks.onSelect(record.unit);
    if (this.disabled) return;
    if (gesture.power) {
      const plunger = record.plunger;
      if (plunger) {
        plunger.position.y = plunger.userData.rest - 0.0025; this.invalidate();
        setTimeout(() => { plunger.position.y = plunger.userData.rest; this.invalidate(); }, 140);
      }
      this.callbacks.onPower(record.unit);
    } else if (control?.type === 'switch') {
      const value = record.unit.values[parameterKey(control)];
      this.callbacks.onParameter(record.unit, control, value + 1 > control.max ? control.min : value + 1);
    }
    this.report(event, this.hit(event));
  };

  private leave = () => { if (!this.gesture) this.callbacks.onHover(null); };

  private doubleClick = (event: MouseEvent) => {
    if (!this.ready) return;
    const target = this.hit(event);
    if (!target) return;
    if (target.control && target.control.type !== 'switch' && !this.disabled)
      this.callbacks.onParameter(target.record.unit, target.control, target.control.value);
    else if (!target.control && !target.power) this.callbacks.onFocus(target.record.unit);
  };

  dispose() {
    this.version++;
    cancelAnimationFrame(this.frameRequest);
    cancelAnimationFrame(this.hoverRequest);
    this.resizeObserver.disconnect();
    this.controls.dispose();
    this.clear();
    this.markerGeometry.dispose();
    Object.values(this.materials).forEach((material) => material.dispose());
    this.scene.environment?.dispose();
    this.renderer.dispose();
    this.renderer.domElement.remove();
  }
}
