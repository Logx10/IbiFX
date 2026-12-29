// Teclas da aba Prática. Onde os programas de gravação concordam, a tecla é a
// de costume: espaço toca, R grava, C corta no cursor, Delete apaga, I e O
// marcam o trecho, ⌘Z desfaz. As demais seguem o GarageBand e o Logic.
export type PracticeAction = 'play' | 'record' | 'start' | 'back' | 'forward' | 'barBack' | 'barForward'
  | 'split' | 'trimStart' | 'trimEnd' | 'erase' | 'undo' | 'redo' | 'takeUp' | 'takeDown' | 'listen'
  | 'markIn' | 'markOut' | 'loop' | 'metronome' | 'zoomIn' | 'zoomOut' | 'zoomFit' | 'help' | 'escape';

type KeyPress = Pick<KeyboardEvent, 'key' | 'metaKey' | 'ctrlKey' | 'altKey' | 'shiftKey'>;

const plain: Record<string, PracticeAction> = {
  ' ': 'play', r: 'record', enter: 'start', home: 'start', arrowleft: 'back', arrowright: 'forward',
  c: 'split', '[': 'trimStart', ']': 'trimEnd', delete: 'erase', backspace: 'erase', arrowup: 'takeUp', arrowdown: 'takeDown',
  m: 'listen', i: 'markIn', o: 'markOut', l: 'loop', k: 'metronome', '+': 'zoomIn', '=': 'zoomIn', '-': 'zoomOut', z: 'zoomFit',
  '?': 'help', escape: 'escape',
};

export function practiceAction(event: KeyPress): PracticeAction | null {
  const key = event.key.toLowerCase();
  if (event.altKey) return null;
  // ⌘ no Mac, Ctrl no Windows. O resto com ⌘ continua do sistema.
  if (event.metaKey || event.ctrlKey) return key === 'z' ? (event.shiftKey ? 'redo' : 'undo') : key === 'y' ? 'redo' : null;
  if (event.shiftKey && key === 'arrowleft') return 'barBack';
  if (event.shiftKey && key === 'arrowright') return 'barForward';
  return Object.hasOwn(plain, key) ? plain[key] : null;
}

export const practiceHelp = (mac: boolean): { title: string; keys: [string, string][] }[] => [
  { title: 'Tocar', keys: [['Espaço', 'Tocar e pausar'], ['R', 'Gravar a guitarra e parar'], ['Enter', 'Voltar ao início'],
    ['← →', 'Uma batida para trás ou para a frente'], ['Shift ← →', 'Um compasso']] },
  { title: 'Editar a guitarra', keys: [['C', 'Cortar no cursor'], ['[ ]', 'Aparar o começo ou o fim até o cursor'],
    ['Delete', 'Apagar o pedaço escolhido'], ['↑ ↓', 'Trocar a tomada do pedaço'], ['M', 'Ouvir ou calar a guitarra gravada'],
    [mac ? '⌘Z' : 'Ctrl+Z', 'Desfazer'], [mac ? '⇧⌘Z' : 'Ctrl+Shift+Z', 'Refazer']] },
  { title: 'Trecho e tela', keys: [['I O', 'Marcar começo e fim do trecho'], ['L', 'Repetir o trecho'], ['K', 'Metrônomo'],
    ['+ −', 'Aproximar e afastar'], ['Z', 'Ver o trecho ou a música toda'], ['?', 'Mostrar estes atalhos']] },
];
