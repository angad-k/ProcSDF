// Opens the site in a browser and does what people do with it: look, click, drag and type.
// Chrome is enough for the tests. With FIREFOX_PATH set, the same can also run in Firefox.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const PROJECTS = new URL('../../Assets/TestProcSDFFiles/', import.meta.url);
export const readProject = name => readFileSync(new URL(`${name}.procsdf`, PROJECTS), 'utf8');
export const sleep = milliseconds => new Promise(done => setTimeout(done, milliseconds));
// Build machines have no graphics card, so everything takes longer there.
const PATIENCE = process.env.CI ? 180 : 60;

const chromePath = [
  process.env.CHROME_PATH,
  '/usr/bin/google-chrome',
  '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
  'C:/Program Files/Google/Chrome/Application/chrome.exe',
].find(path => path && existsSync(path));

const MODIFIERS = { Alt: 1, Control: 2, Meta: 4, Shift: 8 };
const BUTTONS = ['left', 'middle', 'right'];

// A key as it is called in the browser, for instance a, 5, Delete, Escape, Tab, Enter or ArrowUp.
function describeKey(key) {
  const codes = { Delete: 46, Escape: 27, Tab: 9, Enter: 13, Backspace: 8, ArrowUp: 38, ArrowDown: 40, ArrowLeft: 37, ArrowRight: 39, Home: 36, End: 35, ' ': 32, '+': 187, '-': 189, '/': 191 };
  const names = { ' ': 'Space', '+': 'Equal', '-': 'Minus', '/': 'Slash' };
  const isLetter = /^[a-z]$/i.test(key);
  // Letters of other scripts are on the same keys as Latin ones.
  if (key.charCodeAt(0) > 0x7F) {
    return { key, code: 'KeyK', number: 75 };
  }
  const code = isLetter ? `Key${key.toUpperCase()}` : /^\d$/.test(key) ? `Digit${key}` : names[key] ?? key;
  return { key, code, number: codes[key] ?? key.toUpperCase().charCodeAt(0) };
}

async function startProcess(path, args, pattern, profile) {
  const browser = spawn(path, args, { stdio: ['ignore', 'pipe', 'pipe'] });
  const address = await new Promise((found, failed) => {
    let output = '';
    const read = data => {
      output += data;
      const match = output.match(pattern);
      if (match) {
        found(match[1]);
      }
    };
    browser.stdout.on('data', read);
    browser.stderr.on('data', read);
    browser.on('exit', () => failed(new Error(`The browser didn't start:\n${output}`)));
  });
  const stop = async () => {
    browser.removeAllListeners('exit');
    const closed = new Promise(done => browser.on('exit', done));
    browser.kill();
    await closed;
    rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  };
  return { address, stop };
}

async function connect(url, onEvent) {
  const socket = new WebSocket(url);
  await new Promise((open, failed) => {
    socket.addEventListener('open', open);
    socket.addEventListener('error', () => failed(new Error(`Couldn't connect to ${url}`)));
  });
  const answers = new Map();
  socket.addEventListener('message', ({ data }) => {
    const message = JSON.parse(data);
    if (message.id) {
      answers.get(message.id)(message);
      answers.delete(message.id);
    } else {
      onEvent(message.method, message.params);
    }
  });
  let last = 0;
  return (method, params = {}) => {
    const id = ++last;
    socket.send(JSON.stringify({ id, method, params }));
    return new Promise(answer => answers.set(id, answer));
  };
}

// The little that is needed of the DevTools protocol.
async function openChrome(flags, report) {
  assert(chromePath, 'Chrome is missing. CHROME_PATH can say where it is.');
  const profile = mkdtempSync(join(tmpdir(), 'procsdf-'));
  const { address, stop } = await startProcess(chromePath, [
    '--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`, '--no-first-run', '--window-size=1440,900', ...flags, 'about:blank',
  ], /listening on (ws:\/\/\S+)/, profile);
  const pages = await (await fetch(`http://${new URL(address).host}/json/list`)).json();
  const call = await connect(pages.find(page => page.type === 'page').webSocketDebuggerUrl, (method, params) => {
    if (method === 'Runtime.exceptionThrown') {
      const { exception, text } = params.exceptionDetails;
      report(exception?.description ?? text);
    } else if (method === 'Runtime.consoleAPICalled' && ['error', 'warning', 'assert'].includes(params.type)) {
      report(params.args.map(arg => arg.value ?? arg.description).join(' '));
    } else if (method === 'Page.javascriptDialogOpening') {
      call('Page.handleJavaScriptDialog', { accept: true });
    }
  });
  await Promise.all([call('Page.enable'), call('Runtime.enable')]);
  let position = [0, 0];
  let buttons = 0;
  const mouse = (type, button = 0, modifiers = 0, clickCount = 1) => call('Input.dispatchMouseEvent', {
    type, x: position[0], y: position[1], button: type === 'mouseMoved' && !buttons ? 'none' : BUTTONS[button], buttons, modifiers, clickCount,
  });
  return {
    stop,
    navigate: url => call('Page.navigate', { url }),
    async evaluate(expression) {
      const { result: { result, exceptionDetails } } = await call('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
      assert(!exceptionDetails, exceptionDetails?.exception?.description ?? exceptionDetails?.text);
      return result.value;
    },
    resize: (width, height, { scale = 1, isTouch = false } = {}) => Promise.all([
      call('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: scale, mobile: isTouch }),
      call('Emulation.setTouchEmulationEnabled', { enabled: isTouch }),
    ]),
    async takePicture() {
      return Buffer.from((await call('Page.captureScreenshot', { format: 'png' })).result.data, 'base64');
    },
    move(x, y, modifiers) {
      position = [x, y];
      return mouse('mouseMoved', 0, modifiers);
    },
    press(button, modifiers, clickCount) {
      buttons |= [1, 4, 2][button];
      return mouse('mousePressed', button, modifiers, clickCount);
    },
    release(button, modifiers, clickCount) {
      buttons &= ~[1, 4, 2][button];
      return mouse('mouseReleased', button, modifiers, clickCount);
    },
    scroll: (x, y, distance, modifiers) => call('Input.dispatchMouseEvent', { type: 'mouseWheel', x, y, deltaX: 0, deltaY: distance, modifiers }),
    // Where every finger is now. Without any the touch is over.
    touch: (type, places = []) => call('Input.dispatchTouchEvent', { type, touchPoints: places.map(([x, y], id) => ({ x, y, id })) }),
    // Like a Japanese keyboard, which shows what someone means so far and then the finished word.
    async compose(steps) {
      for (const text of steps) {
        await call('Input.imeSetComposition', { text, selectionStart: text.length, selectionEnd: text.length });
      }
      await call('Input.insertText', { text: steps.at(-1) });
    },
    async key(name, modifiers, isDown) {
      const { key, code, number } = describeKey(name);
      const text = (key.length === 1 || key.charCodeAt(0) > 0x7F) && !(modifiers & (MODIFIERS.Control | MODIFIERS.Alt | MODIFIERS.Meta)) ? key : key === 'Enter' ? '\r' : undefined;
      const done = call('Input.dispatchKeyEvent', { type: isDown ? (text ? 'keyDown' : 'rawKeyDown') : 'keyUp', key, code, windowsVirtualKeyCode: number, modifiers, text: isDown ? text : undefined });
      // Keyboards don't wait until a busy page has noticed that a key is down. Otherwise it stays down for so long that it repeats.
      if (!isDown) {
        await done;
      }
    },
  };
}

// The same with WebDriver BiDi.
async function openFirefox(report) {
  const profile = mkdtempSync(join(tmpdir(), 'procsdf-'));
  writeFileSync(join(profile, 'user.js'), ['browser.shell.checkDefaultBrowser', 'datareporting.policy.dataSubmissionEnabled', 'toolkit.telemetry.enabled', 'app.update.enabled', 'browser.aboutwelcome.enabled']
    .map(name => `user_pref("${name}", false);`).join('\n'));
  const { address, stop } = await startProcess(process.env.FIREFOX_PATH, [
    '--headless', '--no-remote', '--profile', profile, '--remote-debugging-port=0',
  ], /WebDriver BiDi listening on (ws:\/\/\S+)/, profile);
  const call = await connect(`${address}/session`, (method, params) => {
    if (method === 'log.entryAdded' && ['error', 'warn'].includes(params.level)) {
      report(params.text);
    }
  });
  await call('session.new', { capabilities: {} });
  await call('session.subscribe', { events: ['log.entryAdded'] });
  const { context } = (await call('browsingContext.getTree')).result.contexts[0];
  let position = { x: 0, y: 0 };
  const act = source => call('input.performActions', { context, actions: [source] });
  const point = action => act({ type: 'pointer', id: 'mouse', parameters: { pointerType: 'mouse' }, actions: [action] });
  // Modifiers have to be held down like other keys.
  const KEYS = { Alt: '\uE00A', Control: '\uE009', Meta: '\uE03D', Shift: '\uE008', Delete: '\uE017', Escape: '\uE00C', Tab: '\uE004', Enter: '\uE007', Backspace: '\uE003', ArrowUp: '\uE013', ArrowDown: '\uE015', ArrowLeft: '\uE012', ArrowRight: '\uE014', Home: '\uE011', End: '\uE010' };
  let held = 0;
  const hold = async modifiers => {
    for (const [name, bit] of Object.entries(MODIFIERS)) {
      if ((held ^ modifiers) & bit) {
        await act({ type: 'key', id: 'keyboard', actions: [{ type: modifiers & bit ? 'keyDown' : 'keyUp', value: KEYS[name] }] });
      }
    }
    held = modifiers;
  };
  return {
    stop,
    navigate: url => call('browsingContext.navigate', { context, url, wait: 'complete' }),
    async evaluate(expression) {
      const { result, message } = await call('script.evaluate', { expression: `(async () => JSON.stringify([await (${expression})]))()`, target: { context }, awaitPromise: true });
      assert(result?.type === 'success', message ?? result?.exceptionDetails?.text);
      return JSON.parse(result.result.value)[0] ?? undefined;
    },
    resize: (width, height) => call('browsingContext.setViewport', { context, viewport: { width, height } }),
    async takePicture() {
      return Buffer.from((await call('browsingContext.captureScreenshot', { context })).result.data, 'base64');
    },
    async move(x, y, modifiers) {
      position = { x: Math.round(x), y: Math.round(y) };
      await hold(modifiers);
      await point({ type: 'pointerMove', ...position });
    },
    press: button => point({ type: 'pointerDown', button }),
    release: button => point({ type: 'pointerUp', button }),
    async scroll(x, y, distance, modifiers) {
      await hold(modifiers);
      await act({ type: 'wheel', id: 'wheel', actions: [{ type: 'scroll', x: Math.round(x), y: Math.round(y), deltaX: 0, deltaY: distance }] });
    },
    async key(name, modifiers, isDown) {
      await hold(isDown ? modifiers : held);
      await act({ type: 'key', id: 'keyboard', actions: [{ type: isDown ? 'keyDown' : 'keyUp', value: KEYS[name] ?? name }] });
      if (!isDown) {
        await hold(0);
      }
    },
  };
}

// Pictures from page.shot end up in pictureFolder.
export async function openPage(site, { flags = [], browserName = 'chrome', pictureFolder } = {}) {
  const page = { site, problems: [], sleep };
  const report = problem => page.problems.push(problem);
  const browser = browserName === 'firefox' ? await openFirefox(report) : await openChrome(flags, report);
  page.close = browser.stop;
  page.resize = browser.resize;

  // Runs a function in the page.
  page.run = (code, ...parameters) => browser.evaluate(`(${code})(...${JSON.stringify(parameters)})`);

  page.waitFor = async (what, check, seconds = PATIENCE) => {
    for (const end = Date.now() + seconds * 1000; Date.now() < end; await sleep(50)) {
      const result = await check();
      if (result) {
        return result;
      }
    }
    assert.fail(`Waited ${seconds} seconds for ${what}. Problems: ${page.problems.join('\n') || 'none'}`);
  };

  // Loads the site, for instance with the hash of a link. It has forgotten everything unless isFresh is false, but the
  // tour for new people only comes when hasTour is true.
  page.open = async (hash = '', { isFresh = true, hasTour = false } = {}) => {
    // From another page of the site, because a new # alone doesn't load anything.
    await browser.navigate(site + 'icon.png');
    await page.waitFor('another page', () => page.run(() => location.pathname.endsWith('/icon.png')));
    if (isFresh) {
      await page.run(() => localStorage.clear());
      if (!hasTour) {
        await page.run(() => localStorage.setItem('tour', 'seen'));
      }
    }
    await browser.navigate(site + hash);
    await page.waitFor('the first picture', () => page.run(() => Boolean(window.procsdf) && document.getElementById('cover').hidden));
  };

  // Gives the app time to deal with what was just done, however long its frames take.
  page.settle = () => page.run(() => new Promise(done => {
    let frames = 3;
    const check = () => {
      const { inputs } = JSON.parse(procsdf.UTF8ToString(procsdf._procsdf_status()));
      frames = inputs ? 3 : frames - 1;
      if (frames) {
        requestAnimationFrame(check);
      } else {
        done();
      }
    };
    procsdf._procsdf_wake_up();
    requestAnimationFrame(check);
  }));

  page.status = async () => JSON.parse(await page.run(() => procsdf.UTF8ToString(procsdf._procsdf_status())));
  // One sample is enough to see that the shaders work. There are none while a scene moves, only quick pictures.
  page.waitForPicture = async (samples = 1) => {
    await page.settle();
    const status = await page.waitFor('the picture', async () => {
      const now = await page.status();
      return (now.error || (!now.isCompiling && (now.isMoving || now.samples >= samples))) && now;
    });
    assert.equal(status.error || status.warning || status.notification, '');
  };

  page.save = () => page.run(() => procsdf.UTF8ToString(procsdf._procsdf_save()));
  page.pack = () => page.run(() => procsdf.UTF8ToString(procsdf._procsdf_pack()));
  page.openFile = (name, text) => page.run((...texts) => {
    const pointers = texts.map(text => procsdf.stringToNewUTF8(text));
    procsdf._procsdf_file_dropped(...pointers);
    pointers.forEach(pointer => procsdf._free(pointer));
  }, name, text);

  // All places where something with this label can be seen. A label is what is written on something, or its ID after ##.
  page.findAll = async label => JSON.parse(await page.run(label => {
    const pointer = procsdf.stringToNewUTF8(label);
    const places = procsdf.UTF8ToString(procsdf._procsdf_find(pointer));
    procsdf._free(pointer);
    return places;
  }, label));
  // One of them, as { x, y, width, height }. Waits until it is there and doesn't move anymore.
  page.findArea = async (label, index = 0) => {
    let last;
    for (let i = 0; i < 100; i++) {
      const area = (await page.findAll(label)).at(index);
      if (area && JSON.stringify(area) === last) {
        return area;
      }
      last = JSON.stringify(area);
      await page.run(() => new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done))));
      await sleep(30);
    }
    return assert.fail(`Can't see ${label}. There is: ${(await page.run(() => procsdf.UTF8ToString(procsdf._procsdf_list_items()))).split('\n').join(' | ')}`);
  };
  // The middle of it.
  page.find = async (label, index) => {
    const { x, y, width, height } = await page.findArea(label, index);
    return [x + width / 2, y + height / 2];
  };
  const locate = async target => (typeof target === 'string' ? page.find(target) : target);

  // Targets are labels or [x, y]. Modifiers are for instance ['Control'].
  const getBits = (modifiers = []) => modifiers.reduce((bits, name) => bits | MODIFIERS[name], 0);
  page.hover = async target => {
    await browser.move(...await locate(target), 0);
    await page.settle();
  };
  page.click = async (target, { button = 0, modifiers, count = 1 } = {}) => {
    const bits = getBits(modifiers);
    await browser.move(...await locate(target), bits);
    await page.settle();
    for (let i = 1; i <= count; i++) {
      await browser.press(button, bits, i);
      await sleep(40);
      await browser.release(button, bits, i);
      await sleep(40);
    }
    await page.settle();
  };
  // Whatever should happen before letting go can be done in meanwhile.
  page.drag = async (from, to, { button = 0, modifiers, steps = 8, meanwhile } = {}) => {
    const bits = getBits(modifiers);
    const [start, end] = [await locate(from), await locate(to)];
    await browser.move(...start, bits);
    await page.settle();
    await browser.press(button, bits, 1);
    await page.settle();
    for (let i = 1; i <= steps; i++) {
      await browser.move(start[0] + (end[0] - start[0]) * i / steps, start[1] + (end[1] - start[1]) * i / steps, bits);
      await sleep(25);
    }
    await page.settle();
    await meanwhile?.();
    await browser.release(button, bits, 1);
    await page.settle();
  };
  page.scroll = async (target, distance, { modifiers } = {}) => {
    const place = await locate(target), bits = getBits(modifiers);
    // The wheel alone doesn't tell the app where the mouse is.
    await browser.move(...place, bits);
    await page.settle();
    await browser.scroll(...place, distance, bits);
    await page.settle();
  };
  // Two fingers that move apart or closer together. Needs a page that was resized with isTouch, and Chrome.
  page.pinch = async ([x, y], from, to, steps = 6) => {
    const getPlaces = distance => [[x - distance / 2, y], [x + distance / 2, y]];
    await browser.touch('touchStart', getPlaces(from));
    for (let i = 1; i <= steps; i++) {
      await browser.touch('touchMove', getPlaces(from + (to - from) * i / steps));
      await sleep(25);
    }
    await browser.touch('touchEnd');
    await sleep(80);
  };
  // For instance 'Control+z', 'Delete' or 'Tab'.
  page.press = async combination => {
    const parts = combination.split(/(?<=.)\+/);
    const key = parts.pop();
    const bits = getBits(parts);
    await browser.key(key, bits, true);
    await sleep(40);
    await browser.key(key, bits, false);
    await page.settle();
  };
  page.type = async text => {
    for (const character of text) {
      await browser.key(character, 0, true);
      await browser.key(character, 0, false);
    }
    await page.settle();
  };

  // Only in Chrome.
  page.compose = async (...steps) => {
    await browser.compose(steps);
    await page.settle();
  };

  page.shot = async name => {
    writeFileSync(join(pictureFolder, `${name}.png`), await browser.takePicture());
  };
  // Red, green and blue of what is on the screen at some places.
  page.getColors = async (...places) => {
    const data = (await browser.takePicture()).toString('base64');
    return page.run(async (data, places) => {
      const image = await createImageBitmap(await (await fetch(`data:image/png;base64,${data}`)).blob());
      const context = new OffscreenCanvas(image.width, image.height).getContext('2d');
      context.drawImage(image, 0, 0);
      return places.map(([x, y]) => [...context.getImageData(x, y, 1, 1).data].slice(0, 3));
    }, data, places);
  };
  return page;
}
