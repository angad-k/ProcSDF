import assert from 'node:assert/strict';

// A long red box, which covers more of the picture from the front than from its side.
const PROJECT = JSON.stringify({
  version: 3,
  camera: { origin: [0, 0, 8], yaw: 0, pitch: 0, distance: 8 },
  materials: [{ id: 0, name: 'Red', type: 'Diffuse' }],
  nodes: [
    { id: 0, type: 'Box', at: [0, 0], values: { size: [5, 2, 1] } },
    { id: 1, type: 'Object node', at: [250, 0], inputs: [0], material: 0 },
  ],
});

const makeTurningProject = loop => JSON.stringify({
  ...JSON.parse(PROJECT),
  settings: { camera: { turn: { value: 0, motion: 'spin', from: 0, to: 360 } } },
  loop,
});

const getCamera = async page => JSON.parse(await page.save()).settings?.camera ?? {};

// The settings of the scene are a long list, and those of the camera come last.
async function showCamera(page) {
  await page.press('Escape');
  const heading = await page.find('Sky');
  await page.waitFor('the settings of the camera', async () => {
    if ((await page.findAll('Move Turn')).length) {
      return true;
    }
    await page.scroll(heading, 300);
    return false;
  });
}

async function type(page, label, text) {
  // The number is at the right end. An arrow next to the label brings the original back.
  const { x, y, width, height } = await page.findArea(label);
  await page.click([x + width * 0.85, y + height / 2]);
  await page.type(text);
  await page.press('Enter');
}

// Whether the box reaches this far to the side at a moment of the loop.
async function isWide(page, moment) {
  const { x, y, width, height } = await page.findArea('Moment');
  await page.click([x + width * moment, y + height / 2]);
  await page.waitForPicture(2);
  const picture = await page.findArea('Picture');
  const side = Math.min(picture.width, picture.height) * 0.1;
  const [color] = await page.getColors([picture.x + picture.width / 2 + side, picture.y + picture.height / 2]);
  return color[0] > color[2] + 40;
}

export default {
  async 'a number can be dragged, typed and reset'(page) {
    // Moving pictures take long without a graphics card, and small ones are enough.
    await page.resize(1000, 640);
    await page.openFile('box.procsdf', PROJECT);
    await showCamera(page);
    const [x, y] = await page.find('Focal length');
    await page.drag([x, y], [x + 40, y]);
    const { focal } = await getCamera(page);
    assert(focal > 1.1 && focal < 20, `It should be a bit more than 1 and is ${focal}`);
    await type(page, 'Focal length', '1,25');
    assert.equal((await getCamera(page)).focal, 1.25);
    await type(page, 'Focal length', '-3');
    assert.equal((await getCamera(page)).focal, 0.1);
    // The arrow only resets the number when it is clicked. A drag can start on it like anywhere else.
    await page.hover('Focal length');
    const [arrowX, arrowY] = await page.find('Reset Focal length');
    await page.drag([arrowX, arrowY], [arrowX + 40, arrowY]);
    assert((await getCamera(page)).focal > 0.1);
    await page.hover('Focal length');
    await page.click('Reset Focal length');
    assert.equal((await getCamera(page)).focal, undefined);
  },

  async 'a click on the wave lets a number move'(page) {
    await page.click('Move Turn');
    assert.deepEqual((await getCamera(page)).turn, { value: 0, motion: 'spin', from: 0, to: 360 });
    const { moment } = await page.status();
    await page.waitFor('time to pass', async () => (await page.status()).moment !== moment);
  },

  async 'the slider goes to any moment of the loop'(page) {
    await page.click('Pause');
    assert(await isWide(page, 0.01), 'The box should be wide from the front');
    assert(!await isWide(page, 0.25), 'The box should be thin from its side');
    assert(await isWide(page, 0.5), 'The box should be wide from the back');
    const { moment } = await page.status();
    assert(Math.abs(moment - 0.5) < 0.05, `It should be the middle of the loop and is ${moment}`);
    await page.sleep(300);
    assert.equal((await page.status()).moment, moment);
    // The space bar does the same as the button.
    await page.press(' ');
    assert.equal((await page.status()).isPlaying, true);
  },

  async 'a tap on the space bar works, however slow everything is'(page) {
    await page.run(() => {
      window.realFrame = window.requestAnimationFrame;
      window.requestAnimationFrame = callback => realFrame(time => {
        for (const end = performance.now() + 300; performance.now() < end;);
        callback(time);
      });
    });
    await page.press(' ');
    const { isPlaying } = await page.status();
    await page.press(' ');
    await page.run(() => { window.requestAnimationFrame = realFrame; });
    assert.equal(isPlaying, false);
    assert.equal((await page.status()).isPlaying, true);
  },

  async 'the card changes how it moves'(page) {
    await page.click('Swing');
    await type(page, 'From', '-20');
    await type(page, 'To', '1/2*90');
    await page.click('More Times per loop');
    assert.deepEqual((await getCamera(page)).turn, { value: 0, motion: 'swing', from: -20, to: 45, repeats: 3 });
    // The other choices keep what they were set to.
    await page.click('Bounce');
    assert.equal((await getCamera(page)).turn.motion, 'bounce');
    await page.click('Swing');
    assert.equal((await getCamera(page)).turn.from, -20);
  },

  async 'a motion can be saved and opened'(page) {
    await type(page, 'Loop length', '2.5');
    const saved = await page.save();
    assert.equal(JSON.parse(saved).loop, 2.5);
    await page.openFile('box.procsdf', PROJECT);
    assert.equal((await getCamera(page)).turn, undefined);
    await page.openFile('again.procsdf', saved);
    assert.equal(await page.save(), saved);
  },

  async 'something that moves can be stopped'(page) {
    if (!(await page.findAll('Stop moving')).length) {
      await page.click('Move Turn');
    }
    await page.click('Stop moving');
    assert.equal((await getCamera(page)).turn, undefined);
    assert.deepEqual(await page.findAll('Moment'), []);
  },

  async 'a loop can be saved as a video'(page) {
    const canMakeVideos = await page.run(async () => Boolean(globalThis.VideoEncoder) && (await VideoEncoder.isConfigSupported({
      codec: 'avc1.640028', width: 1920, height: 1080, framerate: 30, bitrate: 1e7,
    })).supported);
    if (!canMakeVideos) {
      assert.deepEqual(await page.findAll('Save as video'), []);
      return;
    }
    await page.waitFor('the app to know that', () => page.run(() => procsdf.video.isAvailable(30)));
    await page.run(() => {
      // Real ones take minutes.
      procsdf._procsdf_make_tiny_videos();
      procsdf.downloadFile = (name, content) => { window.saved = { name, content }; };
    });

    await page.openFile('long.procsdf', makeTurningProject(30));
    await page.click('Save as video');
    await page.click('Make video');
    await page.click('Cancel');
    await page.find('Make video');
    await page.press('Escape');

    await page.openFile('short.procsdf', makeTurningProject(1));
    await page.click('Save as video');
    await page.click('Portrait');
    await page.click('More Loops');
    await page.click('Make video');
    await page.waitFor('the video', () => page.run(() => Boolean(window.saved)));
    await page.click('Done');

    const result = await page.run(async () => {
      const { name, content } = window.saved;
      const view = new DataView(await content.arrayBuffer());
      const parts = [];
      for (let at = 0; at < view.byteLength; at += view.getUint32(at)) {
        parts.push(String.fromCharCode(...new Uint8Array(view.buffer, at + 4, 4)));
      }
      const video = document.createElement('video');
      video.muted = true;
      video.src = URL.createObjectURL(content);
      await new Promise((done, failed) => {
        video.oncanplay = done;
        video.onerror = () => failed(new Error(video.error.message));
      });
      const context = new OffscreenCanvas(video.videoWidth, video.videoHeight).getContext('2d');
      const colors = [];
      for (const time of [0.01, 0.26, 1.01]) {
        // The event for the end of a jump can come before the new frame is there, so this waits for the frame itself.
        const found = new Promise((done, failed) => {
          const seen = [];
          const check = (_, { mediaTime }) => {
            seen.push(mediaTime);
            if (Math.abs(mediaTime - time) < 0.03) {
              done();
            } else {
              video.requestVideoFrameCallback(check);
            }
          };
          video.requestVideoFrameCallback(check);
          setTimeout(() => failed(new Error(`The video never showed ${time} s, only ${seen.join(', ') || 'nothing'}`)), 30000);
        });
        video.currentTime = time;
        await found;
        // One pixel of what the video shows at the place where the box is only seen from the front.
        context.drawImage(video, video.videoWidth * 0.6, video.videoHeight * 0.48, video.videoWidth * 0.05, video.videoHeight * 0.04, 0, 0, 1, 1);
        colors.push([...context.getImageData(0, 0, 1, 1).data]);
      }
      return { name, parts, width: video.videoWidth, height: video.videoHeight, duration: video.duration, colors };
    });
    assert.equal(result.name, 'loop.mp4');
    // The part that describes all others is at the start, so that it can play while it still loads.
    assert.deepEqual(result.parts, ['ftyp', 'moov', 'mdat']);
    assert.deepEqual([result.width, result.height], [108, 192]);
    assert(Math.abs(result.duration - 2) < 0.01, `It should take 2 seconds and takes ${result.duration}`);
    const isRed = result.colors.map(color => color[0] > 2 * color[1]);
    assert.deepEqual(isRed, [true, false, true], `The box should turn, and be back after one loop: ${result.colors.join(' | ')}`);
  },
};
