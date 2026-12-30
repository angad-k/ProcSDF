import assert from 'node:assert/strict';

const PROJECT = JSON.stringify({
  version: 3,
  camera: { origin: [0, 0, 8], yaw: 0, pitch: 0, distance: 8 },
  materials: [{ id: 0, name: 'Red', type: 'Diffuse' }],
  nodes: [
    { id: 0, type: 'Sphere', at: [0, 0] },
    { id: 1, type: 'Object node', at: [250, 0], inputs: [0], material: 0 },
  ],
});

const getRadius = async page => JSON.parse(await page.save()).nodes[0].values?.radius;

// Undo waits until nobody is in the middle of something.
async function rest(page) {
  await page.sleep(400);
  await page.settle();
}

// Two seconds with a deep tone in the first half of every one.
const openTestMusic = page => page.run(async () => {
  const rate = 22050;
  const view = new DataView(new ArrayBuffer(44 + rate * 4));
  const write = (at, text) => [...text].forEach((letter, i) => view.setUint8(at + i, letter.charCodeAt(0)));
  write(0, 'RIFF');
  view.setUint32(4, 36 + rate * 4, true);
  write(8, 'WAVEfmt ');
  [[16, 16], [24, rate], [28, rate * 2], [40, rate * 4]].forEach(([at, value]) => view.setUint32(at, value, true));
  [[20, 1], [22, 1], [32, 2], [34, 16]].forEach(([at, value]) => view.setUint16(at, value, true));
  write(36, 'data');
  for (let i = 0; i < rate * 2; i++) {
    view.setInt16(44 + i * 2, i % rate < rate / 2 ? 20000 * Math.sin(2 * Math.PI * 90 * i / rate) : 0, true);
  }
  await procsdf.music.openFile(new Blob([view], { type: 'audio/wav' }));
});

export default {
  async 'a number can follow the music'(page) {
    await page.resize(1000, 700);
    await page.openFile('ball.procsdf', PROJECT);
    await page.click('node 0');
    await page.click('Move Radius');
    await page.click('Music');
    const radius = await getRadius(page);
    assert.equal(radius.motion, 'bass');
    assert(radius.to > radius.from);
    await page.click('Treble');
    assert.equal((await getRadius(page)).motion, 'treble');
    await rest(page);
    await page.press('Control+z');
    assert.equal((await getRadius(page)).motion, 'bass');
    // Nobody hears anything before they ask for it.
    const status = await page.status();
    assert.deepEqual([status.isMusicLive, status.isMusicAudible], [false, false]);
  },

  async 'the demo beat can be heard'(page) {
    await page.click('Turn on the sound');
    assert.equal((await page.status()).isMusicAudible, true);
    // The loop follows the sound now, so it has to go on.
    const { moment } = await page.status();
    await page.waitFor('time to pass', async () => (await page.status()).moment !== moment, 20);
    await page.click('Turn off the sound');
    assert.equal((await page.status()).isMusicAudible, false);
  },

  async 'a file can be the music'(page) {
    await openTestMusic(page);
    await page.waitFor('the file', async () => (await page.status()).isMusicLive, 20);
    // The scene doesn't know about it.
    assert.deepEqual(Object.keys(await getRadius(page)).sort(), ['from', 'motion', 'to', 'value']);
    const levels = await page.run(async () => {
      const levels = [];
      for (let i = 0; i < 25; i++) {
        await new Promise(done => setTimeout(done, 100));
        levels.push(procsdf.music.readLevels()[0]);
      }
      return levels;
    });
    assert(Math.max(...levels) > 0.6 && Math.min(...levels) < 0.3, `The bass should come and go: ${levels.map(level => level.toFixed(2)).join(' ')}`);

    await page.run(() => procsdf.music.openFile(new Blob(['This is no music'])));
    assert.match((await page.status()).notification, /can't play that file/);
    assert.equal((await page.status()).isMusicLive, true);
  },

  async 'the microphone is only used after a yes'(page) {
    await page.run(() => {
      navigator.mediaDevices.getUserMedia = async () => {
        throw new DOMException('No', 'NotAllowedError');
      };
    });
    await page.click('Beat');
    await page.click('Mic');
    await page.waitFor('an explanation', async () => (await page.status()).notification.includes('it stays off'), 20);
    assert.equal((await page.status()).isMusicLive, false);

    await page.run(() => {
      navigator.mediaDevices.getUserMedia = async () => {
        window.microphone = new AudioContext().createMediaStreamDestination().stream;
        return window.microphone;
      };
    });
    await page.click('Mic');
    await page.waitFor('the microphone', async () => (await page.status()).isMusicLive, 20);
    // It goes off as soon as nothing follows it anymore.
    await page.click('Stop moving');
    await page.waitFor('it to be off', () => page.run(() => window.microphone.getTracks()[0].readyState === 'ended'), 20);
  },

  async 'a scene with music opens silently'(page) {
    const scene = JSON.parse(PROJECT);
    scene.nodes[0].values = { radius: { value: 1, motion: 'middle', from: 1, to: 2 } };
    await page.openFile('dance.procsdf', JSON.stringify(scene));
    await page.waitForPicture();
    const status = await page.status();
    assert.deepEqual([status.isMoving, status.isMusicLive, status.isMusicAudible], [true, false, false]);
    assert.deepEqual(await getRadius(page), scene.nodes[0].values.radius);
  },
};
