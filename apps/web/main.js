const startButton = document.querySelector('#start');
const stopButton = document.querySelector('#stop');
const gainSlider = document.querySelector('#gain');
const gainValue = document.querySelector('#gain-value');
const driveSlider = document.querySelector('#drive');
const driveValue = document.querySelector('#drive-value');
const lowCutSlider = document.querySelector('#low-cut');
const lowCutValue = document.querySelector('#low-cut-value');
const outputSlider = document.querySelector('#output-gain');
const outputValue = document.querySelector('#output-value');
const cabinetInput = document.querySelector('#cabinet');
const modelInput = document.querySelector('#model');
const status = document.querySelector('#status');
const inputMeter = document.querySelector('#input-meter');
const outputMeter = document.querySelector('#output-meter');

let session = null;

function updateDriveAvailability() {
  driveSlider.disabled = Boolean(modelInput.files?.length);
}

const controls = [
  { id: 'gain', slider: gainSlider, display: gainValue, suffix: ' dB' },
  { id: 'drive', slider: driveSlider, display: driveValue, suffix: '' },
  { id: 'lowCut', slider: lowCutSlider, display: lowCutValue, suffix: ' Hz' },
  { id: 'output', slider: outputSlider, display: outputValue, suffix: ' dB' },
];

function showControl(control) {
  const value = Number(control.slider.value);
  control.display.textContent = `${value.toFixed(0)}${control.suffix}`;
  session?.node.port.postMessage({ type: 'control', id: control.id, value });
}

function peak(analyser, samples) {
  analyser.getFloatTimeDomainData(samples);
  let value = 0;
  for (let i = 0; i < samples.length; i++) value = Math.max(value, Math.abs(samples[i]));
  return Math.min(100, Math.round(value * 100));
}

function drawMeters() {
  if (!session) return;
  inputMeter.value = peak(session.inputAnalyser, session.inputSamples);
  outputMeter.value = peak(session.outputAnalyser, session.outputSamples);
  session.frame = requestAnimationFrame(drawMeters);
}

async function stop() {
  if (!session) return;
  const current = session;
  session = null;
  cancelAnimationFrame(current.frame);
  current.node.port.postMessage({ type: 'dispose' });
  current.source.disconnect();
  current.node.disconnect();
  current.stream.getTracks().forEach((track) => track.stop());
  await current.context.close();
  inputMeter.value = 0;
  outputMeter.value = 0;
  startButton.disabled = false;
  stopButton.disabled = true;
  cabinetInput.disabled = false;
  modelInput.disabled = false;
  updateDriveAvailability();
  status.textContent = 'Parado';
}

async function start() {
  startButton.disabled = true;
  cabinetInput.disabled = true;
  modelInput.disabled = true;
  status.textContent = 'Preparando áudio…';
  let context = null;
  let stream = null;
  try {
    const selected = cabinetInput.files?.[0];
    const selectedModel = modelInput.files?.[0];
    if (selected && selected.size > 4 * 1024 * 1024) throw new Error('A IR deve ter até 4 MB');
    if (selectedModel && selectedModel.size > 32 * 1024 * 1024) throw new Error('O modelo NAM deve ter até 32 MB');
    const modelBytes = selectedModel ? await selectedModel.arrayBuffer() : undefined;
    let cabinetBytes;
    if (selected) {
      cabinetBytes = await selected.arrayBuffer();
    } else {
      const response = await fetch('./default-cabinet.wav');
      if (!response.ok) throw new Error('A IR de fábrica não foi encontrada');
      cabinetBytes = await response.arrayBuffer();
    }
    stream = await navigator.mediaDevices.getUserMedia({
      audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false },
      video: false,
    });
    context = new AudioContext({ latencyHint: 'interactive', ...(selectedModel ? { sampleRate: 48000 } : {}) });
    await context.audioWorklet.addModule('./processor.js');
    const node = new AudioWorkletNode(context, 'ibifx-core', {
      numberOfInputs: 1,
      numberOfOutputs: 1,
      outputChannelCount: [2],
      processorOptions: { cabinetBytes, modelBytes },
    });
    await new Promise((resolve, reject) => {
      node.port.onmessage = ({ data }) => {
        if (data?.type === 'ready') resolve();
        if (data?.type === 'error') {
          status.textContent = `Erro: ${data.message}`;
          reject(new Error(data.message));
        }
      };
      node.onprocessorerror = () => {
        status.textContent = 'Erro: o AudioWorklet parou de processar';
        reject(new Error('O AudioWorklet parou de processar'));
      };
    });

    const source = context.createMediaStreamSource(stream);
    const inputAnalyser = context.createAnalyser();
    const outputAnalyser = context.createAnalyser();
    inputAnalyser.fftSize = 256;
    outputAnalyser.fftSize = 256;
    source.connect(inputAnalyser).connect(node).connect(outputAnalyser).connect(context.destination);
    for (const control of controls) {
      node.port.postMessage({ type: 'control', id: control.id, value: Number(control.slider.value) });
    }
    await context.resume();
    session = {
      context, stream, node, source, inputAnalyser, outputAnalyser,
      inputSamples: new Float32Array(256), outputSamples: new Float32Array(256), frame: 0,
    };
    stopButton.disabled = false;
    status.textContent = `Ativo • ${selectedModel ? selectedModel.name : 'drive interno'} • ${context.sampleRate} Hz`;
    drawMeters();
  } catch (error) {
    stream?.getTracks().forEach((track) => track.stop());
    if (context && context.state !== 'closed') await context.close();
    startButton.disabled = false;
    cabinetInput.disabled = false;
    modelInput.disabled = false;
    updateDriveAvailability();
    status.textContent = `Erro: ${error.message}`;
  }
}

for (const control of controls) {
  control.slider.addEventListener('input', () => showControl(control));
  showControl(control);
}
startButton.addEventListener('click', start);
stopButton.addEventListener('click', stop);
modelInput.addEventListener('change', updateDriveAvailability);
