// Opens a built site in Chrome and checks that it works: node web/smoke-test.mjs [folder] [Chrome flags]
// Build machines have no graphics card, so without flags Chrome draws on the processor.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { serve } from './serve.mjs';

const [folder = 'build-web/site', ...flags] = process.argv.slice(2);
const projects = new URL('../Assets/TestProcSDFFiles/', import.meta.url);
const allNodes = readFileSync(new URL('all_nodes.procsdf', projects), 'utf8');
const sleep = milliseconds => new Promise(done => setTimeout(done, milliseconds));

const chromePath = [
  process.env.CHROME_PATH,
  '/usr/bin/google-chrome',
  '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
  'C:/Program Files/Google/Chrome/Application/chrome.exe',
].find(path => path && existsSync(path));
assert(chromePath, 'Chrome is missing. CHROME_PATH can say where it is.');

const server = await serve(folder, 0);
const site = `http://127.0.0.1:${server.address().port}/`;
const profile = mkdtempSync(join(tmpdir(), 'procsdf-'));
const chrome = spawn(chromePath, [
  '--headless=new',
  '--remote-debugging-port=0',
  `--user-data-dir=${profile}`,
  '--no-first-run',
  '--window-size=1000,700',
  ...(flags.length ? flags : ['--use-angle=swiftshader', '--enable-unsafe-swiftshader']),
  'about:blank',
], { stdio: ['ignore', 'ignore', 'pipe'] });

// The little that is needed of the DevTools protocol.
const debuggerUrl = await new Promise((found, failed) => {
  let output = '';
  chrome.stderr.on('data', data => {
    output += data;
    const url = output.match(/ws:\/\/\S+/);
    if (url) {
      found(url[0]);
    }
  });
  chrome.on('exit', () => failed(new Error(`Chrome didn't start:\n${output}`)));
});
const pages = await (await fetch(`http://${new URL(debuggerUrl).host}/json/list`)).json();
const socket = new WebSocket(pages.find(page => page.type === 'page').webSocketDebuggerUrl);
await new Promise(open => socket.addEventListener('open', open));
const answers = new Map();
let problems = [];

socket.addEventListener('message', ({ data }) => {
  const { id, method, params, result, error } = JSON.parse(data);
  if (id) {
    answers.get(id)(error ?? result);
    answers.delete(id);
  } else if (method === 'Runtime.exceptionThrown') {
    const { exception, text } = params.exceptionDetails;
    problems.push(exception?.description ?? text);
  } else if (method === 'Runtime.consoleAPICalled' && ['error', 'warning', 'assert'].includes(params.type)) {
    problems.push(params.args.map(arg => arg.value ?? arg.description).join(' '));
  }
});

function send(method, params = {}) {
  const id = send.next = (send.next ?? 0) + 1;
  socket.send(JSON.stringify({ id, method, params }));
  return new Promise(answer => answers.set(id, answer));
}

// Runs a function in the page.
async function run(code, ...parameters) {
  const expression = `(${code})(...${JSON.stringify(parameters)})`;
  const { result, exceptionDetails } = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
  assert(!exceptionDetails, exceptionDetails?.exception?.description);
  return result.value;
}

async function waitFor(what, check) {
  for (const end = Date.now() + 60000; Date.now() < end; await sleep(100)) {
    const result = await check();
    if (result) {
      return result;
    }
  }
  assert.fail(`Waited a minute for ${what}. Problems: ${problems.join('\n') || 'none'}`);
}

const save = () => run(() => procsdf.UTF8ToString(procsdf._procsdf_save()));
const openFile = (name, text) => run((...texts) => {
  procsdf._procsdf_file_dropped(...texts.map(text => procsdf.stringToNewUTF8(text)));
}, name, text);

async function openPage(url) {
  // From another page, because a new # alone doesn't load anything.
  await send('Page.navigate', { url: 'about:blank' });
  await send('Page.navigate', { url });
  await waitFor('the first picture', () => run(() => Boolean(window.procsdf) && document.getElementById('cover').hidden));
}

// One sample is enough to see that the shaders work.
async function waitForPicture(samples = 1) {
  const status = await waitFor('the picture', async () => {
    const now = JSON.parse(await run(() => procsdf.UTF8ToString(procsdf._procsdf_status())));
    return (now.error || (!now.isCompiling && now.samples >= samples)) && now;
  });
  assert.equal(status.error || status.warning || status.notification, '');
}

const tests = {
  async 'every example draws without errors'() {
    const count = await run(() => procsdf._procsdf_example_count());
    assert.equal(count, 8);
    for (let i = 0; i < count; i++) {
      assert.equal(await run(i => procsdf._procsdf_open_example(i), i), 1);
      await waitForPicture();
    }
  },

  async 'colors arrive on the screen'() {
    await openFile('saturn.procsdf', readFileSync(new URL('saturn.procsdf', projects), 'utf8'));
    // The picture has to keep getting better. Without a precise way to average, it stops after 8 samples.
    await waitForPicture(10);
    const { data } = await send('Page.captureScreenshot', { format: 'png' });
    const [planet, sky] = await run(async data => {
      const image = await createImageBitmap(await (await fetch(`data:image/png;base64,${data}`)).blob());
      const context = new OffscreenCanvas(image.width, image.height).getContext('2d');
      context.drawImage(image, 0, 0);
      return [[280, 200], [40, 40]].map(([x, y]) => [...context.getImageData(x, y, 1, 1).data]);
    }, data);
    assert(planet[1] > planet[0] + 30 && planet[1] > planet[2] + 30, `The planet should be green and is ${planet}`);
    assert(sky[0] > sky[2] + 30 && sky[1] > sky[2] + 30, `The sky should be yellow and is ${sky}`);
  },

  async 'every kind of node opens, draws and saves'() {
    await openFile('all_nodes.procsdf', allNodes);
    await waitForPicture();
    const saved = await save();
    // This file is from version 2, which had a final node.
    assert.equal(JSON.parse(saved).nodes.length, JSON.parse(allNodes).nodeGraphSettings.nodeID.length - 1);
    await openFile('again.procsdf', saved);
    assert.equal(await save(), saved);
  },

  async 'a link brings the scene back'() {
    const saved = await save();
    const packed = await run(() => procsdf.UTF8ToString(procsdf._procsdf_pack()));
    await openPage(`${site}#s=${packed}`);
    assert.equal(await save(), saved);
  },

  async 'a link asks before it runs code from someone else'() {
    const before = await save();
    await openFile('mandelbulb.procsdf', readFileSync(new URL('mandelbulb.procsdf', projects), 'utf8'));
    const packed = await run(() => procsdf.UTF8ToString(procsdf._procsdf_pack()));
    await openFile('before.procsdf', before);
    await run(packed => { location.hash = `#s=${packed}`; }, packed);
    await waitFor('the question', () => run(() => document.getElementById('consent').open));
    assert.equal(await save(), before);
    await run(() => document.getElementById('consent-yes').click());
    await waitFor('the scene', async () => (await save()).includes('Mandelbulb'));
    await waitForPicture();
  },

  // Anyone can make a link, so whatever is in it, the worst that may happen is a message.
  async 'damaged projects do no harm'() {
    await openFile('all_nodes.procsdf', allNodes);
    for (const text of [allNodes, await save()]) {
      await openDamaged(text);
    }
    // It says what is wrong with each of them.
    problems = problems.filter(problem => !problem.includes("Couldn't open the project"));
    await openFile('all_nodes.procsdf', allNodes);
    await waitForPicture();
  },
};

// Opens a project over and over, each time with something else in it being wrong.
async function openDamaged(text) {
  const count = await run(text => {
    const spots = [];
    const collect = value => {
      for (const key of Object.keys(value)) {
        spots.push([value, key]);
        if (value[key] && typeof value[key] === 'object') {
          collect(value[key]);
        }
      }
    };
    const project = JSON.parse(text);
    collect(project);
    const wrong = [null, -1, 1e300, 'x', [], {}];
    spots.forEach(([owner, key], i) => {
      const right = owner[key];
      owner[key] = wrong[i % wrong.length];
      const texts = ['damaged.procsdf', JSON.stringify(project)].map(text => procsdf.stringToNewUTF8(text));
      procsdf._procsdf_file_dropped(...texts);
      texts.forEach(text => procsdf._free(text));
      owner[key] = right;
    });
    return spots.length;
  }, text);
  assert(count > 500);
}

// In case the browser stops answering.
setTimeout(() => {
  console.error('This took too long.');
  chrome.kill();
  process.exit(1);
}, 10 * 60 * 1000).unref();

let hasFailed = false;
try {
  await Promise.all([send('Page.enable'), send('Runtime.enable')]);
  await openPage(site);
  for (const [name, test] of Object.entries(tests)) {
    const start = Date.now();
    try {
      await test();
      assert.deepEqual(problems, [], 'The browser reported problems');
      console.log(`ok      ${name} (${((Date.now() - start) / 1000).toFixed(1)} s)`);
    } catch (error) {
      hasFailed = true;
      console.log(`FAILED  ${name}\n${error.message}`);
      break;
    }
  }
} finally {
  chrome.removeAllListeners('exit');
  const closed = new Promise(done => chrome.on('exit', done));
  chrome.kill();
  await closed;
  server.close();
  rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
process.exit(hasFailed ? 1 : 0);
