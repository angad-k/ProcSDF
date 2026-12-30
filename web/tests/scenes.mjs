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

  async 'every kind of node draws'(page) {
    await page.resize(...SIZE);
    await page.openFile('all_nodes.procsdf', readProject('all_nodes'));
    await page.waitForPicture();
  },
};
