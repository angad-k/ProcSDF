// Turns the frames of a loop into an MP4 file with the video encoder of the browser. The app calls this through
// ProcSDF/Common/VideoFile.cpp.

// What getState answers. VideoFile.h has the same list.
const State = { NOTHING: 0, WORKING: 1, DONE: 2, FAILED: 3 };

// The app hands over its colors like this, and the file says so too, or players would have to guess.
const COLOR_SPACE = { primaries: 'bt709', transfer: 'bt709', matrix: 'bt709', fullRange: false };
const COLOR_CODES = [1, 1, 1];

// Frames that wait for the encoder take a few megabytes each.
const QUEUE_LIMIT = 2;
// People can jump to key frames, and players start there. They take a lot more room than other frames.
const SECONDS_PER_KEY_FRAME = 3;
const ATTEMPT_LIMIT = 3;

// How many frames per second this browser can do.
const rates = new Set();
let video;

function getConfig(width, height, framesPerSecond) {
  return {
    // H.264 in its high profile. The end is the level: 4.0 is enough for 30 frames per second at our sizes, and 4.2 for
    // 60.
    codec: framesPerSecond > 30 ? 'avc1.64002a' : 'avc1.640028',
    width,
    height,
    framerate: framesPerSecond,
    // Twice as many frames don't need twice as much, because they are more alike.
    bitrate: Math.max(Math.round(width * height * 6 * (framesPerSecond / 30) ** 0.6), 500000),
    avc: { format: 'avc' },
  };
}

async function checkRate(framesPerSecond) {
  const sizes = [[1080, 1080], [1080, 1920], [1920, 1080]];
  const answers = await Promise.all(sizes.map(([width, height]) => VideoEncoder.isConfigSupported(getConfig(width, height, framesPerSecond))));
  if (answers.every(answer => answer.supported)) {
    rates.add(framesPerSecond);
  }
}
if (globalThis.VideoEncoder) {
  Promise.all([30, 60].map(checkRate)).catch(error => console.info('This browser can\'t make videos:', error.message));
}

export const isAvailable = framesPerSecond => rates.has(framesPerSecond);

export function getState() {
  keepGoing();
  return video?.state ?? State.NOTHING;
}

// Whether there is room for another frame.
export function isReady() {
  keepGoing();
  return video?.state === State.WORKING && video.encoder?.encodeQueueSize < QUEUE_LIMIT;
}

export function start(width, height, framesPerSecond, frameCount, repeats) {
  cancel();
  video = {
    width, height, framesPerSecond, frameCount, repeats,
    state: State.WORKING,
    encoder: null,
    failures: 0,
    // The first frame that this encoder got, and by how many frames its time stamps are late.
    firstIndex: 0,
    lateness: undefined,
    addedFrames: 0,
    // Frames that aren't finished yet, and what became of the others.
    waiting: [],
    samples: [],
    description: null,
    file: null,
  };
  keepScreenOn();
}

// Takes the brightness of every pixel, and then two smaller planes for the colors (I420).
export function addFrame(planes) {
  const frame = { index: video.addedFrames++, planes, isDone: false };
  video.waiting.push(frame);
  if (video.encoder) {
    encode(frame);
  }
}

// The finished video.
export const getFile = () => video.file;

export function cancel() {
  if (video) {
    close(video.encoder);
    video.wakeLock?.release();
    video = undefined;
  }
}

function close(encoder) {
  if (encoder && encoder.state !== 'closed') {
    encoder.close();
  }
}

function encode({ index, planes }, isFirst = false) {
  const current = video;
  const { encoder, width, height, framesPerSecond, frameCount } = current;
  try {
    const frame = new VideoFrame(planes, {
      format: 'I420',
      codedWidth: width,
      codedHeight: height,
      timestamp: Math.round(index * 1e6 / framesPerSecond),
      duration: Math.round(1e6 / framesPerSecond),
      colorSpace: COLOR_SPACE,
    });
    // Repeated loops start with a key frame each time. Two of them in a row aren't allowed, so the last frame isn't one.
    const isDue = index % (framesPerSecond * SECONDS_PER_KEY_FRAME) === 0 && index < frameCount - 1;
    encoder.encode(frame, { keyFrame: isFirst || isDue });
    frame.close();
  } catch (error) {
    giveUp(current, encoder, error);
    return;
  }
  if (index === frameCount - 1) {
    // The encoder keeps some frames until it knows that there are no more.
    encoder.flush().then(() => finish(current), () => {});
  }
}

function giveUp(current, encoder, error) {
  if (current.encoder === encoder) {
    console.info('The video encoder stopped:', error.message);
    close(encoder);
    current.encoder = null;
    current.failures++;
  }
}

// Starts the encoder. Browsers take it away from pages that nobody looks at for a while, and then this gets another one
// and goes on with the first frame that got lost.
function keepGoing() {
  if (video?.state !== State.WORKING || video.encoder) {
    return;
  }
  const current = video;
  if (current.failures === ATTEMPT_LIMIT) {
    current.state = State.FAILED;
    return;
  }
  const encoder = new VideoEncoder({
    output(chunk, { decoderConfig } = {}) {
      if (current.encoder === encoder) {
        keep(current, chunk, decoderConfig?.description);
      }
    },
    error: error => giveUp(current, encoder, error),
  });
  current.encoder = encoder;
  try {
    encoder.configure(getConfig(current.width, current.height, current.framesPerSecond));
  } catch (error) {
    giveUp(current, encoder, error);
    return;
  }
  const lost = [...current.waiting];
  current.firstIndex = lost.length ? lost[0].index : current.addedFrames;
  current.lateness = undefined;
  current.samples = current.samples.filter(sample => sample.index < current.firstIndex);
  for (const frame of lost) {
    frame.isDone = false;
    if (current.encoder === encoder) {
      encode(frame, frame === lost[0]);
    }
  }
}

function keep(current, chunk, description) {
  if (description) {
    // It can be a part of something bigger.
    const bytes = ArrayBuffer.isView(description)
      ? new Uint8Array(description.buffer, description.byteOffset, description.byteLength).slice()
      : new Uint8Array(description).slice();
    // Unused bits that have to be 1. Firefox leaves them out.
    bytes[4] |= 0xfc;
    bytes[5] |= 0xe0;
    if (current.description && String(current.description) !== String(bytes)) {
      // Another encoder that works in another way. A file can't change that in the middle.
      current.state = State.FAILED;
      return;
    }
    current.description = bytes;
  }
  // The time stamps of Firefox are late by one frame. The first that comes out is always the first that went in.
  const stamp = Math.round(chunk.timestamp * current.framesPerSecond / 1e6);
  current.lateness ??= stamp - current.firstIndex;
  const index = stamp - current.lateness;
  const frame = current.waiting.find(other => other.index === index && !other.isDone);
  if (!frame) {
    console.info(`The video encoder made frame ${index}, which nobody waits for.`);
    current.state = State.FAILED;
    return;
  }
  const data = new Uint8Array(chunk.byteLength);
  chunk.copyTo(data);
  current.samples.push({ index, data, isKey: chunk.type === 'key' });
  frame.isDone = true;
  // Later frames can be done earlier.
  while (current.waiting[0]?.isDone) {
    current.waiting.shift();
  }
  current.failures = 0;
}

function finish(current) {
  if (video !== current || current.state !== State.WORKING) {
    return;
  }
  close(current.encoder);
  current.wakeLock?.release();
  if (current.samples.length === current.frameCount) {
    current.file = writeFile(current);
    current.state = State.DONE;
  } else {
    console.info(`The video encoder left out ${current.frameCount - current.samples.length} frames.`);
    current.state = State.FAILED;
  }
}

// Nobody touches the mouse while they wait, and a computer that falls asleep doesn't get anything done.
async function keepScreenOn() {
  if (video?.state !== State.WORKING || document.hidden) {
    return;
  }
  const current = video;
  current.wakeLock = await navigator.wakeLock?.request('screen').catch(() => undefined);
  if (video !== current || current.state !== State.WORKING) {
    current.wakeLock?.release();
  }
}
document.addEventListener('visibilitychange', keepScreenOn);

addEventListener('beforeunload', event => {
  if (video?.state === State.WORKING) {
    event.preventDefault();
  }
});

// The file. MP4 consists of boxes inside of boxes, and each of them has a size and a name.

function join(parts) {
  const all = new Uint8Array(parts.reduce((size, part) => size + part.length, 0));
  let position = 0;
  for (const part of parts) {
    all.set(part, position);
    position += part.length;
  }
  return all;
}

const letters = text => Uint8Array.from(text, letter => letter.charCodeAt(0));

function pack(size, values) {
  const view = new DataView(new ArrayBuffer(size * values.length));
  values.forEach((value, i) => (size === 2 ? view.setUint16(i * size, value) : view.setUint32(i * size, value)));
  return new Uint8Array(view.buffer);
}
const shorts = (...values) => pack(2, values);
const longs = (...values) => pack(4, values);

function box(name, ...parts) {
  const content = join(parts);
  return join([longs(content.length + 8), letters(name), content]);
}
// Some boxes start with a version and flags.
const fullBox = (name, flags, ...parts) => box(name, longs(flags), ...parts);
// Some of those are lists, with one or more numbers for each entry.
const listBox = (name, entries) => fullBox(name, 0, longs(entries.length), pack(4, entries.flat()));

const NO_ROTATION = longs(0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000);
const FRAME_DURATION = 512;

function writeFile({ width, height, framesPerSecond, repeats, samples: loop, description }) {
  const timescale = framesPerSecond * FRAME_DURATION;
  const samples = Array.from({ length: repeats }, (_, i) => loop.map(sample => ({ ...sample, index: sample.index + i * loop.length }))).flat();
  const duration = samples.length * FRAME_DURATION;
  // Seconds since 1904.
  const now = Math.floor(Date.now() / 1000) + 2082844800;

  // Encoders can put frames into another order, and then each needs to say how much later it is shown. That can't be
  // negative, so everything is late by the same time, and the edit list takes that back.
  const delays = samples.map((sample, i) => sample.index - i);
  const latest = -Math.min(...delays.slice(0, loop.length));
  const isInOrder = delays.every(delay => delay === 0);

  const sampleEntry = box('avc1',
    shorts(0, 0, 0, 1), longs(0, 0, 0, 0), shorts(width, height), longs(0x480000, 0x480000, 0), shorts(1),
    new Uint8Array(32), shorts(24, 0xffff),
    box('avcC', description),
    box('colr', letters('nclx'), shorts(...COLOR_CODES), Uint8Array.of(COLOR_SPACE.fullRange ? 0x80 : 0)),
    box('pasp', longs(1, 1)));

  const makeHeader = start => {
    let position = start;
    const positions = samples.map(({ data }) => {
      position += data.length;
      return position - data.length;
    });
    const table = box('stbl',
      fullBox('stsd', 0, longs(1), sampleEntry),
      listBox('stts', [[samples.length, FRAME_DURATION]]),
      ...(isInOrder ? [] : [listBox('ctts', delays.map(delay => [1, (delay + latest) * FRAME_DURATION]))]),
      listBox('stss', samples.flatMap(({ isKey }, i) => (isKey ? [i + 1] : []))),
      listBox('stsc', [[1, 1, 1]]),
      fullBox('stsz', 0, longs(0, samples.length), pack(4, samples.map(({ data }) => data.length))),
      listBox('stco', positions));
    const media = box('mdia',
      fullBox('mdhd', 0, longs(now, now, timescale, duration), shorts(0x55c4, 0)),
      fullBox('hdlr', 0, longs(0), letters('vide'), longs(0, 0, 0), letters('ProcSDF\0')),
      box('minf',
        fullBox('vmhd', 1, shorts(0, 0, 0, 0)),
        box('dinf', fullBox('dref', 0, longs(1), fullBox('url ', 1))),
        table));
    return box('moov',
      fullBox('mvhd', 0, longs(now, now, timescale, duration, 0x10000), shorts(0x100, 0), longs(0, 0), NO_ROTATION, longs(0, 0, 0, 0, 0, 0, 2)),
      box('trak',
        fullBox('tkhd', 3, longs(now, now, 1, 0, duration, 0, 0), shorts(0, 0, 0, 0), NO_ROTATION, longs(width * 0x10000, height * 0x10000)),
        ...(isInOrder ? [] : [box('edts', listBox('elst', [[duration, latest * FRAME_DURATION, 0x10000]]))]),
        media));
  };

  const start = box('ftyp', letters('isom'), longs(0x200), letters('isomiso2avc1mp41'));
  // The list of positions comes before the frames, so that a video can start before all of it is there. How long that
  // list is doesn't depend on the positions.
  const header = makeHeader(start.length + makeHeader(0).length + 8);
  const size = samples.reduce((sum, { data }) => sum + data.length, 0);
  return new Blob([start, header, longs(size + 8), letters('mdat'), ...samples.map(({ data }) => data)], { type: 'video/mp4' });
}
