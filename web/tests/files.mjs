import assert from 'node:assert/strict';
import { readProject } from './page.mjs';

const allNodes = readProject('all_nodes');

export default {
  async 'an old project opens and saves'(page) {
    await page.openFile('all_nodes.procsdf', allNodes);
    await page.waitForPicture();
    const saved = await page.save();
    // This file is from version 2, which had a final node.
    assert.equal(JSON.parse(saved).nodes.length, JSON.parse(allNodes).nodeGraphSettings.nodeID.length - 1);
    await page.openFile('again.procsdf', saved);
    assert.equal(await page.save(), saved);
  },

  async 'a link brings the scene back'(page) {
    const saved = await page.save();
    await page.open(`#s=${await page.pack()}`);
    assert.equal(await page.save(), saved);
  },

  async 'a link asks before it runs code from someone else'(page) {
    const before = await page.save();
    await page.openFile('mandelbulb.procsdf', readProject('mandelbulb'));
    const packed = await page.pack();
    await page.openFile('before.procsdf', before);
    await page.run(packed => { location.hash = `#s=${packed}`; }, packed);
    await page.waitFor('the question', () => page.run(() => document.getElementById('consent').open));
    assert.equal(await page.save(), before);
    await page.run(() => document.getElementById('consent-yes').click());
    await page.waitFor('the scene', async () => (await page.save()).includes('Mandelbulb'));
    await page.waitForPicture();
  },

  // Anyone can make a link, so whatever is in it, the worst that may happen is a message.
  async 'damaged projects do no harm'(page) {
    await page.openFile('all_nodes.procsdf', allNodes);
    for (const text of [allNodes, await page.save()]) {
      const count = await page.run(text => {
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
    // It says what is wrong with each of them.
    page.problems = page.problems.filter(problem => !problem.includes("Couldn't open the project"));
    await page.openFile('all_nodes.procsdf', allNodes);
    await page.waitForPicture();
  },
};
