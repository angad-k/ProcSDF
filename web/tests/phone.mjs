import assert from 'node:assert/strict';

const PHONE = { scale: 2, isTouch: true };

// Small enough for a short link.
const SCENE = JSON.stringify({
  version: 3,
  camera: { origin: [0, 0, 8], yaw: 0, pitch: 0, distance: 8 },
  nodes: [{ id: 0, type: 'Box' }, { id: 1, type: 'Object node', inputs: [0], material: 0 }],
  materials: [{ id: 0, type: 'Diffuse' }],
});

const getNodes = async page => JSON.parse(await page.save()).nodes;
const getCamera = async page => JSON.parse(await page.save()).camera;
const isPlaying = async page => (await page.status()).isPlaying;
// The examples that are marked as open.
const getMarked = page => page.run(() => [...document.querySelectorAll('#viewer-scenes [aria-current="true"]')].map(button => button.textContent).join());

// Presses a button of the page with the mouse, as soon as it is there and nothing covers it.
async function tap(page, selector) {
  const place = await page.waitFor(`${selector}, which can't be reached`, () => page.run(selector => {
    const button = document.querySelector(selector);
    // People swipe to the scenes that aren't on the screen.
    button.scrollIntoView({ inline: 'nearest', block: 'nearest' });
    const { x, y, width, height } = button.getBoundingClientRect();
    const middle = [x + width / 2, y + height / 2];
    return button.contains(document.elementFromPoint(...middle)) ? middle : null;
  }, selector), 10);
  await page.click(place);
}

export default {
  async 'there is the picture and a few buttons'(page) {
    await page.resize(390, 844, PHONE);
    await page.open();
    await page.waitForPicture();
    assert.deepEqual(await page.findAll('Add'), []);
    for (const button of ['#viewer-play', '#viewer-share', '#viewer-surprise', '#viewer-scenes button']) {
      assert(await page.run(selector => document.querySelector(selector).offsetHeight >= 40, button), `${button} is too small for a finger`);
    }
    await page.waitFor('the mark on the example that is open', async () => await getMarked(page) === 'Blobs');
    await page.waitFor('a picture on the first example', () => page.run(() => document.querySelector('#viewer-scenes img').naturalWidth === 480));
  },

  async 'examples open'(page) {
    const before = await getNodes(page);
    // Not the Taj Mahal, because its first sample takes minutes without a graphics card.
    const number = await page.run(() => [...document.querySelectorAll('#viewer-scenes button')].findIndex(button => button.textContent.trim() === 'Rubber duck') + 1);
    await tap(page, `#viewer-scenes button:nth-child(${number})`);
    await page.waitForPicture();
    assert.notDeepEqual(await getNodes(page), before);
    assert.equal(await getMarked(page), 'Rubber duck');
  },

  async 'surprise me makes a scene'(page) {
    const before = await getNodes(page);
    await tap(page, '#viewer-surprise');
    // One kind of scene stands still, and then the first sample can take minutes without a graphics card. The preview is
    // there right away.
    await page.waitForPicture(0);
    assert.notDeepEqual(await getNodes(page), before);
    assert.equal(await getMarked(page), '');
  },

  async 'a page that hangs for a moment still shows a new scene'(page) {
    // Nothing moves, and the picture is soon done, so the app goes to sleep.
    const still = SCENE.replace('"nodes"', '"settings":{"quality":{"samples":1}},"nodes"');
    await page.openFile('still.procsdf', still);
    await page.waitForPicture();
    await page.sleep(1500);
    await page.run(scene => {
      const pointers = ['ball.procsdf', scene].map(text => procsdf.stringToNewUTF8(text));
      procsdf._procsdf_file_dropped(...pointers);
      pointers.forEach(pointer => procsdf._free(pointer));
      for (const end = performance.now() + 1500; performance.now() < end;);
    }, still.replace('Box', 'Sphere'));
    // waitForPicture would wake it up.
    await page.waitFor('the new scene', async () => (await page.status()).samples === 1);
  },

  async 'fingers turn the camera and zoom'(page) {
    const start = await getCamera(page);
    await page.drag([150, 300], [250, 340]);
    const turned = await getCamera(page);
    assert(Math.abs(turned.yaw - start.yaw) > 5, 'The camera should have turned');
    assert(Math.abs(turned.distance - start.distance) < 1e-3, 'It should be as far away as before');
    await page.pinch([195, 320], 80, 200);
    assert((await getCamera(page)).distance < turned.distance * 0.6, 'The camera should be closer');
  },

  async 'what moves can be paused'(page) {
    await tap(page, '#viewer-scenes button:nth-child(1)');
    await page.waitForPicture();
    assert.equal(await isPlaying(page), true);
    await tap(page, '#viewer-play');
    assert.equal(await isPlaying(page), false);
    await tap(page, '#viewer-play');
    assert.equal(await isPlaying(page), true);
  },

  async 'sharing uses the menu of the phone if there is one'(page) {
    await page.openFile('small.procsdf', SCENE);
    await page.run(() => {
      Object.defineProperty(navigator, 'share', { configurable: true, value: async data => { window.shared = data; } });
    });
    await tap(page, '#viewer-share');
    const link = await page.run(() => window.shared.url);
    assert.equal(link.split('#s=')[1], await page.pack());

    await page.run(() => Object.defineProperty(navigator, 'share', { configurable: true, value: undefined }));
    await tap(page, '#viewer-share');
    assert.equal(await page.run(() => document.getElementById('share').open), true);
    assert.equal(await page.run(() => document.getElementById('share-link').value), link);
    await tap(page, '#share-close');
    assert.equal(await page.run(() => document.getElementById('share').open), false);
  },

  async 'everything fits on every screen'(page) {
    for (const [width, height] of [[320, 568], [390, 400], [390, 844], [667, 375], [932, 430], [820, 1180], [1180, 820]]) {
      await page.resize(width, height, PHONE);
      await page.sleep(300);
      const { hidden, canvas, stage } = await page.run(() => {
        const getSize = selector => {
          const { width, height } = document.querySelector(selector).getBoundingClientRect();
          return [Math.floor(width), Math.floor(height)];
        };
        const hidden = ['#viewer-share', '#viewer-surprise', '#viewer-scenes button'].filter(selector => {
          const { left, right, top, bottom } = document.querySelector(selector).getBoundingClientRect();
          return left < 0 || top < 0 || right > innerWidth || bottom > innerHeight;
        });
        return { hidden, canvas: getSize('#canvas'), stage: getSize('#stage') };
      });
      const size = `${width} x ${height}`;
      assert.deepEqual(hidden, [], `These are cut off at ${size}`);
      assert.deepEqual(canvas, stage, `The picture should fill its place at ${size}`);
      assert(stage[0] * stage[1] > width * height / 2, `The picture is too small at ${size}`);
    }
  },

  async 'a bigger window with a mouse has the editor'(page) {
    await page.resize(1280, 800);
    await page.find('Add');
    assert.equal(await page.run(() => document.getElementById('viewer-surprise').offsetParent), null);
  },
};
