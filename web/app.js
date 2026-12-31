// Everything around the app that a browser does better than ImGui: loading, links, files, touch and messages.
// The functions with procsdf in their names are in ProcSDF/Common/WebInterface.cpp.
import createProcSDF from './procsdf.js';
import * as music from './music.js';
import * as video from './video.js';

// Longer links get cut off by some chat and mail apps.
const LINK_LIMIT = 2000;

const element = id => document.getElementById(id);
const canvas = element('canvas');
const cover = element('cover');
let app;

// For when something went wrong. While it loads, the cover is there by itself.
function showCover(title, message, button, onClick) {
  element('cover-title').textContent = title;
  element('cover-message').textContent = message;
  element('cover-button').textContent = button ?? '';
  element('cover-button').hidden = !button;
  element('cover-button').onclick = onClick;
  cover.classList.add('still');
  cover.classList.remove('leaving');
  cover.hidden = false;
}

function hideCover() {
  cover.classList.add('leaving');
  // Long enough for it to fade out. It can be back by then, for instance after a crash.
  setTimeout(() => {
    cover.hidden = cover.classList.contains('leaving');
  }, 400);
  canvas.focus();
}

// The app wants text as pointers into its own memory.
function withTexts(texts, call) {
  const pointers = texts.map(text => app.stringToNewUTF8(text));
  try {
    return call(...pointers);
  } finally {
    pointers.forEach(pointer => app._free(pointer));
  }
}

function getStatus() {
  return JSON.parse(app.UTF8ToString(app._procsdf_status()));
}

// Keys

// Languages like Japanese and Hindi can need several keys for a letter, and browsers only put those together in a text field.
// So this one has the focus while people type into a field of the app. It is where the cursor is, and shows while a word
// isn't finished.
const writing = element('writing');
let isWriting = false;
// The app takes most keys itself. What they write doesn't have to go through here as well.
let keyForApp = '';

function setWriting(isNow, x, y, height) {
  if (isNow) {
    writing.style.left = `${x}px`;
    writing.style.top = `${y}px`;
    writing.style.fontSize = `${height * 0.8}px`;
    writing.style.lineHeight = `${height}px`;
  }
  isWriting = isNow;
  if (isWriting && document.activeElement === canvas) {
    writing.focus({ preventScroll: true });
  } else if (!isWriting && document.activeElement === writing) {
    canvas.focus();
  }
}

function finishWriting() {
  const text = writing.value;
  writing.value = '';
  writing.classList.remove('shown');
  if (text) {
    withTexts([text], app._procsdf_type);
  }
}
writing.addEventListener('beforeinput', event => {
  if (!event.isComposing && event.data === keyForApp) {
    event.preventDefault();
  }
});
writing.addEventListener('compositionstart', () => writing.classList.add('shown'));
writing.addEventListener('compositionend', finishWriting);
writing.addEventListener('input', event => {
  if (event.isComposing) {
    writing.style.width = `${writing.value.length * 1.1 + 1}em`;
  } else {
    finishWriting();
  }
});
// The app gets it from the document.
writing.addEventListener('paste', event => event.preventDefault());

// To the app it is a part of the canvas, so going from one to the other doesn't count.
for (const type of ['focus', 'blur']) {
  canvas.addEventListener(type, event => {
    if (event.relatedTarget === writing) {
      event.stopImmediatePropagation();
    }
    if (type === 'focus' && isWriting) {
      writing.focus({ preventScroll: true });
    }
  });
  writing.addEventListener(type, event => {
    if (event.relatedTarget !== canvas) {
      canvas.dispatchEvent(new FocusEvent(type));
    }
  });
}

// The app listens to the whole document. While a dialog is open, what people press is meant for that, even if the browser
// says that the canvas still has the focus. This has to listen before the app does, and leaves the rest to the browser.
const keysOfApp = new Set();
function keepFromApp(event) {
  if (event.type === 'keydown') {
    // Browsers use this number while a word isn't finished. Some keys on Hindi keyboards write several characters at once.
    const isUnfinished = event.isComposing || event.keyCode === 229;
    if (isUnfinished || (isWriting && (['', 'Dead', 'Unidentified'].includes(event.key) || /^[^\0-\x7F]{2,}$/.test(event.key)))) {
      keyForApp = '';
      event.stopImmediatePropagation();
      return;
    }
    keyForApp = event.key;
  }
  // The app still has to hear when someone lets go of a key that it knows about.
  const isEnd = event.type === 'keyup' && keysOfApp.delete(event.code);
  // Whoever closes a dialog with a key may hold it a bit longer.
  const isOld = event.type === 'keydown' && event.repeat && !keysOfApp.has(event.code);
  if (!isEnd && (isOld || document.querySelector('dialog[open]'))) {
    event.stopImmediatePropagation();
  } else if (event.type === 'keydown') {
    keysOfApp.add(event.code);
  }
}
for (const type of ['keydown', 'keyup', 'cut', 'copy', 'paste']) {
  document.addEventListener(type, keepFromApp);
}
// Nobody hears when a key is let go in another window.
addEventListener('blur', () => keysOfApp.clear());

// Files

function askForFile(extension) {
  const input = document.createElement('input');
  input.type = 'file';
  // iPhones and iPads don't know what .procsdf is and would grey out every file.
  if (!/iPhone|iPad/.test(navigator.userAgent)) {
    input.accept = extension;
  }
  input.onchange = async () => {
    const file = input.files[0];
    if (file) {
      const content = await file.text();
      withTexts([file.name, content], app._procsdf_file_picked);
    }
  };
  input.click();
}

function downloadFile(name, content) {
  const link = document.createElement('a');
  link.href = URL.createObjectURL(new Blob([content]));
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 60000);
}

addEventListener('dragover', event => {
  event.preventDefault();
  element('drop-hint').hidden = !event.dataTransfer.types.includes('Files');
});
addEventListener('dragleave', event => {
  // It is also called between the parts of the page. Only outside of it there is nothing that the mouse goes to.
  element('drop-hint').hidden ||= !event.relatedTarget;
});
addEventListener('drop', async event => {
  event.preventDefault();
  element('drop-hint').hidden = true;
  const file = event.dataTransfer.files[0];
  if (file && app) {
    const content = await file.text();
    withTexts([file.name, content], app._procsdf_file_dropped);
  }
});

// Pictures. The app asks for one in every frame until it gets it, so that the page doesn't load what nobody looks at.

const pictures = new Map();
const getPictureAddress = path => new URL(path, import.meta.url).href;

async function loadPicture(path) {
  const response = await fetch(getPictureAddress(path));
  pictures.set(path, await createImageBitmap(await response.blob()));
  app._procsdf_wake_up();
}

function getPicture(path) {
  if (!pictures.has(path)) {
    pictures.set(path, null);
    loadPicture(path).catch(error => console.info(`${path} didn't load:`, error.message));
  }
  return pictures.get(path);
}

// Inside another page there is only the picture to play with.
const isEmbedded = window.parent !== window;

// What the app keeps for the next time. Browsers can be out of room for it or not allow it. Inside another page it stays
// away from the scene that people have in the app itself.

function storeText(name, text) {
  if (isEmbedded) {
    return;
  }
  try {
    localStorage.setItem(name, text);
  } catch (error) {
    console.info('This browser didn\'t keep the scene:', error.message);
  }
}

function loadText(name) {
  if (isEmbedded) {
    return '';
  }
  try {
    return localStorage.getItem(name) ?? '';
  } catch {
    return '';
  }
}

// Links

const hasLink = () => location.hash.startsWith('#s=');
const makeLink = packedScene => `${location.origin}${location.pathname}#s=${packedScene}`;

function showShareDialog(packedScene) {
  const link = makeLink(packedScene);
  const isLong = link.length > LINK_LIMIT;
  element('share-message').textContent = isLong
    ? `This is a big scene, so its link has ${link.length.toLocaleString()} characters. Some apps cut off links that long. A file always works: people can drag it onto this page to open it.`
    : 'Anyone who opens this link gets their own copy of the scene.';
  element('share-link').value = link;
  setCopyButton('copy', 'Copy link');
  element('share-copy').classList.toggle('primary', !isLong);
  element('share-download').classList.toggle('primary', isLong);
  element('share').showModal();
  element(isLong ? 'share-download' : 'share-copy').focus();
}

function setIcon(button, name) {
  const use = button.querySelector('use');
  if (use.getAttribute('href') !== `#icon-${name}`) {
    use.setAttribute('href', `#icon-${name}`);
  }
}

function setCopyButton(icon, text) {
  setIcon(element('share-copy'), icon);
  element('share-copy').lastChild.textContent = text;
}

element('share-copy').onclick = async () => {
  try {
    await navigator.clipboard.writeText(element('share-link').value);
    setCopyButton('check', 'Copied');
  } catch {
    element('share-link').select();
    setCopyButton('copy', `Press ${/Mac/.test(navigator.platform) ? 'Cmd' : 'Ctrl'}+C to copy`);
  }
};
element('share-link').onfocus = event => event.target.select();
element('share-download').onclick = () => downloadFile('scene.procsdf', app.UTF8ToString(app._procsdf_save()));
element('share-close').onclick = () => element('share').close();
element('share').onclick = event => {
  // Next to the card it is the dialog itself that gets the click.
  const { left, right, top, bottom } = element('share').getBoundingClientRect();
  if (event.target === element('share') && (event.clientX < left || event.clientX > right || event.clientY < top || event.clientY > bottom)) {
    element('share').close();
  }
};
element('viewer-share').onclick = async () => {
  const packedScene = app.UTF8ToString(app._procsdf_pack());
  const url = makeLink(packedScene);
  if (!navigator.share || url.length > LINK_LIMIT) {
    showShareDialog(packedScene);
    return;
  }
  try {
    await navigator.share({ title: 'ProcSDF', url });
  } catch {
    // They closed it without sharing.
  }
};

function askForConsent() {
  const dialog = element('consent');
  dialog.returnValue = '';
  element('consent-yes').onclick = () => dialog.close('yes');
  element('consent-no').onclick = () => dialog.close();
  dialog.showModal();
  return new Promise(resolve => {
    dialog.addEventListener('close', () => resolve(dialog.returnValue === 'yes'), { once: true });
  });
}

// Resolves to whether there is a new scene now.
async function openSceneInLink() {
  const packedScene = location.hash.match(/^#s=(.+)$/)?.[1];
  if (!packedScene) {
    return false;
  }
  const NEEDS_CONSENT = 2;
  const result = withTexts([packedScene], text => app._procsdf_open_link(text, 0));
  if (result !== NEEDS_CONSENT) {
    return result !== 0;
  }
  return await askForConsent() && withTexts([packedScene], text => app._procsdf_open_link(text, 1)) !== 0;
}

// Phones get the picture without the editor, which needs a mouse and a big screen.

const hasFinger = matchMedia('(pointer: coarse)');
const smallScreen = matchMedia('(pointer: coarse), (max-width: 700px)');
// Everything else goes by this, because Chrome doesn't report a change when something has asked smallScreen just before.
let isViewing = false;
let knowsGestures = false;

// This also changes how much space the app gets, so the first time is before it starts.
function updateViewer() {
  isViewing = isEmbedded || smallScreen.matches;
  document.body.classList.toggle('embedded', isEmbedded);
  document.body.classList.toggle('viewing', isViewing);
  app?._procsdf_set_scene_only(isViewing);
}

function updateViewerStatus() {
  if (!isViewing || document.hidden) {
    return;
  }
  const status = getStatus();
  const text = status.notification || status.error || (status.isCompiling ? 'Getting it ready' : knowsGestures ? '' : `Drag to turn, ${hasFinger.matches ? 'pinch' : 'scroll'} to zoom`);
  const message = element('viewer-status');
  message.classList.toggle('shown', text !== '');
  message.classList.toggle('error', status.notification ? status.isNotificationError : status.error !== '');
  // The old text stays while it fades out.
  if (text && message.textContent !== text) {
    message.textContent = text;
  }

  const play = element('viewer-play');
  play.hidden = !status.hasMotion;
  play.setAttribute('aria-label', status.isPlaying ? 'Pause' : 'Play');
  setIcon(play, status.isPlaying ? 'pause' : 'play');

  [...element('viewer-scenes').children].forEach((button, i) => {
    if (i === status.example) {
      button.setAttribute('aria-current', 'true');
    } else {
      button.removeAttribute('aria-current');
    }
  });
}

element('viewer-play').onclick = () => {
  app._procsdf_set_playing(!getStatus().isPlaying);
  updateViewerStatus();
};

function addViewerScenes() {
  for (let i = 0; i < app._procsdf_example_count(); i++) {
    const button = document.createElement('button');
    const picture = document.createElement('img');
    // Hidden ones don't load, so computers leave these out.
    picture.loading = 'lazy';
    picture.alt = '';
    picture.src = getPictureAddress(`examples/${app.UTF8ToString(app._procsdf_example_file(i))}.jpg`);
    const name = document.createElement('span');
    name.textContent = app.UTF8ToString(app._procsdf_example_name(i));
    button.append(picture, name);
    button.onclick = () => {
      app._procsdf_open_example(i);
      updateViewerStatus();
    };
    element('viewer-scenes').append(button);
  }
}

element('viewer-surprise').onclick = () => {
  app._procsdf_surprise();
  updateViewerStatus();
};

const fingers = new Map();

function moveFinger(event) {
  const before = fingers.get(event.pointerId);
  if (!before) {
    return;
  }
  const after = { x: event.clientX, y: event.clientY };
  const side = Math.min(innerWidth, innerHeight);
  const x = (after.x - before.x) / side;
  const y = (after.y - before.y) / side;
  if (fingers.size === 1) {
    app._procsdf_move_camera(x, y, 0, 0, 1);
  } else {
    // Each of two fingers does half of the movement. The distance between them zooms.
    const other = [...fingers].find(([id]) => id !== event.pointerId)[1];
    const getDistance = finger => Math.max(Math.hypot(finger.x - other.x, finger.y - other.y), 10);
    app._procsdf_move_camera(0, 0, x / 2, y / 2, getDistance(before) / getDistance(after));
  }
  fingers.set(event.pointerId, after);
}

const gestures = element('gestures');
gestures.onpointerdown = event => {
  gestures.setPointerCapture(event.pointerId);
  fingers.set(event.pointerId, { x: event.clientX, y: event.clientY });
  knowsGestures = true;
};
gestures.onpointermove = moveFinger;
gestures.onpointerup = event => fingers.delete(event.pointerId);
gestures.onpointercancel = event => fingers.delete(event.pointerId);
gestures.addEventListener('wheel', event => {
  // Otherwise the page around it scrolls too.
  event.preventDefault();
  app?._procsdf_move_camera(0, 0, 0, 0, 1.001 ** event.deltaY);
}, { passive: false });

// Start

// People can tell their computer that they don't want things to move by themselves.
const lessMotion = matchMedia('(prefers-reduced-motion: reduce)');

async function start() {
  // The app asks for the context again and gets this one, with settings that it can't choose itself.
  const context = canvas.getContext('webgl2', {
    alpha: false,
    antialias: false,
    depth: false,
    stencil: false,
    powerPreference: 'high-performance',
  });
  if (!context) {
    showCover('This browser can\'t draw 3D here', 'ProcSDF needs WebGL 2, which the newest versions of all big browsers have. If yours is up to date, turn on hardware acceleration in its settings.');
    return;
  }
  canvas.oncontextmenu = event => event.preventDefault();
  canvas.addEventListener('webglcontextlost', () => {
    showCover('The graphics card stopped', 'This scene may be too much for it. Reloading the page usually helps.', 'Reload', () => location.reload());
  });

  updateViewer();
  app = await createProcSDF({
    canvas, askForFile, downloadFile, showShareDialog, getPicture, storeText, loadText, hasLink, music, video, setWriting, hideLoadingScreen: hideCover,
  });

  music.setUp(message => (message ? withTexts([message], app._procsdf_music_failed) : app._procsdf_wake_up()));
  addViewerScenes();
  updateViewer();
  smallScreen.addEventListener('change', updateViewer);
  const updateAnimated = () => app._procsdf_set_animated(!lessMotion.matches);
  updateAnimated();
  lessMotion.addEventListener('change', updateAnimated);
  setInterval(updateViewerStatus, 250);
  document.addEventListener('visibilitychange', () => {
    app._procsdf_autosave();
    app._procsdf_wake_up();
  });
  addEventListener('hashchange', openSceneInLink);
  addEventListener('pagehide', () => app._procsdf_autosave());

  // For the tests, and for anyone who likes to look around in the console.
  window.procsdf = app;
  if (hasLink() && !await openSceneInLink()) {
    app._procsdf_open_start_scene();
  }
}

start().catch(async error => {
  console.error(error);
  // From the page itself, which deals with files that aren't there.
  if (await askForMissingFiles()) {
    return;
  }
  showCover('ProcSDF couldn\'t start', 'Reloading the page might help.', 'Reload', () => location.reload());
});
