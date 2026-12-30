// Plays the music that numbers follow, and listens to how loud its parts are. The app calls this through
// ProcSDF/Common/Music.cpp. Files and the microphone are only used right here. Nothing of them gets kept or sent anywhere.

// Music.h has the same list.
const Source = { BEAT: 0, FILE: 1, MICROPHONE: 2 };

// From where to where the bass, the middle and the treble go, in Hertz. Anything quieter than the limit counts as silence.
const BANDS = [
  { from: 40, to: 160, limit: 2e-3 },
  { from: 300, to: 2500, limit: 2e-4 },
  { from: 5000, to: 14000, limit: 4e-5 },
];

let context;
let analyser;
let speaker;
let spectrum;
let bands;
let lastReading;

let source = Source.BEAT;
let isPlaying = false;
// What plays a file, or what comes from the microphone.
let player;
let stream;
let input;
// Counts what people chose, because they can choose something else while a file loads or the browser asks them.
let choice = 0;

let beat;
let beatNode;
let beatStart = 0;
let wantsBeat = false;

let tell = () => {};

// The function gets a message for people, or nothing when the app should just have a look at what is new.
export const setUp = callback => {
  tell = callback;
};

export const isAvailable = () => Boolean(globalThis.AudioContext);
export const getSource = () => source;

// Browsers only allow sound after a click, so this has to wait for one.
export function allowSound() {
  if (!context) {
    context = new AudioContext();
    analyser = new AnalyserNode(context, { fftSize: 2048, smoothingTimeConstant: 0 });
    speaker = new GainNode(context);
    speaker.connect(context.destination);
    spectrum = new Float32Array(analyser.frequencyBinCount);
  }
  update();
}

// Nothing plays while nobody can see the page, or while it isn't needed.
function update() {
  const isNeeded = !document.hidden && (wantsBeat || isPlaying);
  if (isNeeded && player?.paused) {
    player.play().catch(error => console.info('The music didn\'t start:', error.message));
  } else if (!isNeeded) {
    player?.pause();
  }
  if (context && isNeeded !== (context.state === 'running')) {
    (isNeeded ? context.resume() : context.suspend()).catch(error => console.info('The sound didn\'t change:', error.message));
  }
}
document.addEventListener('visibilitychange', update);

// Files and the microphone

function letGo() {
  input?.disconnect();
  player?.pause();
  if (player) {
    URL.revokeObjectURL(player.src);
  }
  stream?.getTracks().forEach(track => track.stop());
  input = player = stream = undefined;
}

function use(newSource, node) {
  source = newSource;
  input = node;
  input?.connect(analyser);
  bands = BANDS.map(() => ({ smooth: 0, peak: 0, floor: 0 }));
  lastReading = performance.now();
  update();
  tell('');
}

export async function openFile(file) {
  const mine = ++choice;
  allowSound();
  const next = new Audio(URL.createObjectURL(file));
  next.loop = true;
  const canPlay = await new Promise(done => {
    next.onloadeddata = () => done(true);
    next.onerror = () => done(false);
  });
  if (mine !== choice || !canPlay) {
    URL.revokeObjectURL(next.src);
    if (mine === choice) {
      tell('This browser can\'t play that file. Most of them know MP3, M4A and WAV.');
    }
    return;
  }
  letGo();
  player = next;
  const node = new MediaElementAudioSourceNode(context, { mediaElement: next });
  node.connect(speaker);
  use(Source.FILE, node);
}

function askForFile() {
  const picker = document.createElement('input');
  picker.type = 'file';
  picker.accept = 'audio/*';
  picker.onchange = () => {
    if (picker.files[0]) {
      openFile(picker.files[0]);
    }
  };
  picker.click();
}

const PROBLEMS = {
  NotAllowedError: 'No problem, it stays off. If you change your mind, allow the microphone next to the address of this page.',
  NotFoundError: 'There is no microphone. A music file works too.',
};

async function askForMicrophone() {
  const mine = ++choice;
  allowSound();
  let next;
  try {
    // What makes voices easier to understand would take the music away.
    next = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
  } catch (error) {
    if (mine === choice) {
      tell(PROBLEMS[error.name] ?? 'The microphone didn\'t start. Maybe another program is using it.');
    }
    return;
  }
  if (mine !== choice) {
    next.getTracks().forEach(track => track.stop());
    return;
  }
  letGo();
  stream = next;
  // It doesn't go to the speaker, or it would hear itself.
  use(Source.MICROPHONE, new MediaStreamAudioSourceNode(context, { mediaStream: next }));
  next.getAudioTracks()[0].onended = () => {
    if (stream === next) {
      chooseSource(Source.BEAT);
      tell('The microphone is gone, so this moves to the demo beat now.');
    }
  };
}

export function chooseSource(newSource) {
  if (newSource === Source.FILE) {
    askForFile();
  } else if (newSource === Source.MICROPHONE) {
    askForMicrophone();
  } else {
    choice++;
    if (source !== Source.BEAT) {
      letGo();
      use(Source.BEAT);
    }
  }
}

export function setPlaying(shouldPlay, isAudible) {
  if (speaker && speaker.gain.value !== Number(isAudible) && source === Source.FILE) {
    speaker.gain.value = Number(isAudible);
  }
  if (isPlaying !== shouldPlay) {
    isPlaying = shouldPlay;
    lastReading = performance.now();
    update();
  }
}

// Every band goes from 0 to 1, whatever the volume is: from the quietest to the loudest that there was lately.
export function readLevels() {
  const now = performance.now();
  const seconds = Math.min((now - lastReading) / 1000, 0.2);
  const getPart = duration => 1 - Math.exp(-seconds / duration);
  lastReading = now;
  analyser.getFloatFrequencyData(spectrum);
  return BANDS.map(({ from, to, limit }, i) => {
    const band = bands[i];
    const width = context.sampleRate / analyser.fftSize;
    const bins = spectrum.subarray(Math.floor(from / width), Math.ceil(to / width) + 1);
    const loudness = bins.reduce((sum, decibels) => sum + 10 ** (decibels / 20), 0) / bins.length;
    // Quickly up and slowly down looks like dancing. The other way around it would flicker.
    band.smooth += (loudness - band.smooth) * getPart(loudness > band.smooth ? 0.03 : 0.18);
    band.peak = Math.max(band.smooth, band.peak * (1 - getPart(6)), limit);
    band.floor = Math.min(band.smooth, band.floor + (band.smooth - band.floor) * getPart(4), 0.6 * band.peak);
    return (band.smooth - band.floor) / (band.peak - band.floor);
  });
}

// The demo beat. It is exactly as long as the loop.

export function setBeat(samples, samplesPerSecond) {
  stopBeat();
  beat = new AudioBuffer({ length: samples.length, sampleRate: samplesPerSecond });
  beat.copyToChannel(samples, 0);
}

function stopBeatNode() {
  beatNode?.stop();
  beatNode?.disconnect();
  beatNode = undefined;
}

// Returns whether it plays now. The app asks again in the next frame if not.
export function startBeat(moment) {
  stopBeatNode();
  wantsBeat = true;
  update();
  if (context?.state !== 'running') {
    return false;
  }
  speaker.gain.value = 1;
  beatNode = new AudioBufferSourceNode(context, { buffer: beat, loop: true });
  beatNode.connect(speaker);
  beatNode.start(0, moment * beat.duration);
  beatStart = { time: context.currentTime, moment };
  return true;
}

export function stopBeat() {
  stopBeatNode();
  wantsBeat = false;
  update();
}

// The part of the loop that people hear right now, which is a bit behind of what the browser works on.
export function getBeatMoment() {
  const heard = Math.max(context.currentTime - beatStart.time - (context.outputLatency || 0), 0);
  return (beatStart.moment + heard / beat.duration) % 1;
}
