import { useEffect, useRef } from 'react';

type MidiInput = { onmidimessage: ((event: { data: Uint8Array }) => void) | null };
type MidiAccess = { inputs: Map<string, MidiInput>; onstatechange: (() => void) | null };

// Program Change pela Web MIDI (Chrome e Edge). Só pede permissão quando a
// pessoa liga o MIDI; no app, o motor nativo recebe o MIDI sozinho.
export function useWebMidi(enabled: boolean, onProgram: (program: number) => void, onError: (message: string) => void) {
  const handlers = useRef({ onProgram, onError });
  handlers.current = { onProgram, onError };

  useEffect(() => {
    if (!enabled) return;
    const request = (navigator as Navigator & { requestMIDIAccess?: () => Promise<MidiAccess> }).requestMIDIAccess;
    if (!request) {
      handlers.current.onError('Este navegador não oferece MIDI. Use o Chrome, o Edge ou o app IbiFX Studio.');
      return;
    }
    let access: MidiAccess | null = null;
    let active = true;
    const listen = () => {
      for (const input of access?.inputs.values() ?? []) input.onmidimessage = ({ data }) => {
        // Program Change: 0xC0 a 0xCF, seguido do número do programa.
        if (data.length >= 2 && (data[0] & 0xf0) === 0xc0) handlers.current.onProgram(data[1]);
      };
    };
    request.call(navigator).then((granted) => {
      if (!active) return;
      access = granted;
      listen();
      access.onstatechange = listen;
    }, () => handlers.current.onError('O navegador recusou o acesso ao MIDI.'));
    return () => {
      active = false;
      if (!access) return;
      access.onstatechange = null;
      for (const input of access.inputs.values()) input.onmidimessage = null;
    };
  }, [enabled]);
}
