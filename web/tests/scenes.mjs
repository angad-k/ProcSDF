import assert from 'node:assert/strict';
import { readProject } from './page.mjs';

// Small pictures are enough, and build machines have to draw them without a graphics card.
const SIZE = [1000, 400];

export default {
  async 'every example draws without errors'(page) {
    await page.resize(...SIZE);
    const count = await page.run(() => procsdf._procsdf_example_count());
    assert(count >= 8);
    for (let i = 0; i < count; i++) {
      assert.equal(await page.run(i => procsdf._procsdf_open_example(i), i), 1);
      await page.waitForPicture();
    }
  },

  async 'colors arrive on the screen'(page) {
    await page.resize(...SIZE);
    await page.openFile('saturn.procsdf', readProject('saturn'));
    // The picture has to keep getting better. Without a precise way to average, it stops after 8 samples.
    await page.waitForPicture(10);
    const { x, y, width, height } = await page.findArea('Picture');
    // The ring covers the middle of the planet.
    const abovePlanetsMiddle = [x + width / 2, y + height / 2 - Math.min(width, height) * 0.14];
    // At the top there are buttons in the corners, but nothing between them.
    const [planet, sky] = await page.getColors(abovePlanetsMiddle, [x + width / 2, y + 20]);
    assert(planet[1] > planet[0] + 30 && planet[1] > planet[2] + 30, `The planet should be green and is ${planet}`);
    assert(sky[0] > sky[2] + 30 && sky[1] > sky[2] + 30, `The sky should be yellow and is ${sky}`);
  },

  // The first shader of a new scene can only draw the preview, because that is ready sooner.
  async 'a new scene can be seen and turned before all of its shader is ready'(page) {
    await page.resize(...SIZE);
    await page.run(() => {
      const { shaderSource, attachShader, getProgramParameter } = WebGL2RenderingContext.prototype;
      const COMPLETION_STATUS = 0x91B1;
      const complete = new WeakSet();
      Object.assign(WebGL2RenderingContext.prototype, {
        shaderSource(shader, source) {
          if (source.includes('get_surroundings(') && !source.includes('#define ONLY_PREVIEW')) {
            complete.add(shader);
          }
          shaderSource.call(this, shader, source);
        },
        attachShader(program, shader) {
          if (complete.has(shader)) {
            complete.add(program);
          }
          attachShader.call(this, program, shader);
        },
        getProgramParameter(program, name) {
          return name === COMPLETION_STATUS && complete.has(program) && window.isHeldBack ? false : getProgramParameter.call(this, program, name);
        },
      });
      window.isHeldBack = true;
    });
    const scene = color => JSON.stringify({
      version: 3, camera: { origin: [0, 0, 5] }, materials: [{ id: 0, type: 'Diffuse', name: 'Matte', values: { color } }],
      nodes: [{ id: 0, at: [0, 0], type: 'Box' }, { id: 1, at: [200, 0], type: 'Object node', inputs: [0], material: 0 }],
    });
    await page.openFile('red.procsdf', scene([0.9, 0.1, 0.1]));
    const { x, y, width, height } = await page.findArea('Picture');
    const getMiddle = async () => (await page.getColors([x + width / 2, y + height / 2]))[0];
    const isRed = ([red, green, blue]) => red > green + 50 && red > blue + 50;
    await page.waitFor('the preview', async () => !(await page.status()).isCompiling && isRed(await getMiddle()));
    assert.equal((await page.status()).samples, 0);

    // Up to the sky, and back.
    await page.run(() => procsdf._procsdf_move_camera(0, 0, 0, 2, 1));
    await page.waitFor('the camera to move', async () => !isRed(await getMiddle()));
    await page.run(() => procsdf._procsdf_move_camera(0, 0, 0, -2, 1));
    await page.waitFor('the camera to move back', async () => isRed(await getMiddle()));
    const preview = await getMiddle();

    await page.run(() => {
      window.isHeldBack = false;
    });
    await page.waitForPicture(10);
    const finished = await getMiddle();
    assert(finished.every((value, i) => Math.abs(value - preview[i]) < 25), `The preview is ${preview} and the picture ${finished}`);
  },

  async 'haze hides what is far away, and lets what is close through'(page) {
    await page.resize(...SIZE);
    const getColor = async (distance, fog) => {
      await page.openFile('haze.procsdf', JSON.stringify({
        version: 3, camera: { origin: [0, 0, 5 + distance], distance: 5 + distance }, settings: { fog },
        materials: [{ id: 0, type: 'Glow', name: 'Glow', values: { color: [0.9, 0.05, 0.05], energy: 0.8 } }],
        nodes: [{ id: 0, at: [0, 0], type: 'Box', values: { size: [400, 400, 1] } }, { id: 1, at: [200, 0], type: 'Object node', inputs: [0], material: 0 }],
      }));
      await page.waitForPicture(10);
      const { x, y, width, height } = await page.findArea('Picture');
      return (await page.getColors([x + width / 2, y + height / 2]))[0];
    };
    const fog = { amount: 5, color: [0.1, 0.8, 0.1] };
    const isRed = ([red, green]) => red > green + 60;
    const clear = await getColor(100, { amount: 0 }), close = await getColor(1, fog), far = await getColor(100, fog);
    assert(isRed(clear), `Without haze it is ${clear}`);
    assert(isRed(close), `Close to it, it is ${close}`);
    assert(far[1] > far[0] + 60, `Far away it is ${far}`);
    // It lies low, so there is less of it up where the camera is.
    const low = await getColor(100, { ...fog, height: 0.01 });
    assert(isRed(low), `Above the haze it is ${low}`);
  },

  async 'windows are lit by chance'(page) {
    await page.resize(...SIZE);
    const getLitShare = async lit => {
      await page.openFile('windows.procsdf', JSON.stringify({
        version: 3, camera: { origin: [0, 0, 12], distance: 12 }, settings: { sky: { strength: 0 }, sun: { strength: 0 } },
        materials: [{ id: 0, type: 'Windows', name: 'Wall', values: { lit, energy: 1, width: 1, height: 1 } }],
        nodes: [{ id: 0, at: [0, 0], type: 'Box', values: { size: [40, 40, 1] } }, { id: 1, at: [200, 0], type: 'Object node', inputs: [0], material: 0 }],
      }));
      await page.waitForPicture(10);
      const { x, y, width, height } = await page.findArea('Picture');
      const places = Array.from({ length: 400 }, (_, i) => [x + width * (0.1 + 0.8 * (i % 20) / 20), y + height * (0.2 + 0.6 * Math.floor(i / 20) / 20)]);
      return (await page.getColors(...places)).filter(([red]) => red > 90).length / places.length;
    };
    const [none, some, all] = [await getLitShare(0), await getLitShare(0.5), await getLitShare(1)];
    assert.equal(none, 0);
    assert(some > all * 0.3 && some < all * 0.7, `${some} of the wall is lit, and ${all} with light in every window`);
  },

  async 'every kind of node draws'(page) {
    await page.resize(...SIZE);
    await page.openFile('all_nodes.procsdf', readProject('all_nodes'));
    await page.waitForPicture();
  },
};
