import assert from 'node:assert/strict';
import { readProject } from './page.mjs';

const getTypes = async page => JSON.parse(await page.save()).nodes.map(node => node.type);

export default {
  async 'an edited scene is there the next time'(page) {
    await page.open();
    assert(!(await getTypes(page)).includes('Cone'));
    await page.click('Add');
    await page.click('Cone');
    await page.waitForPicture();
    // It takes a moment to notice that nobody is in the middle of a change.
    await page.sleep(500);
    await page.settle();
    const saved = await page.save();
    await page.open('', { isFresh: false });
    assert.equal(await page.save(), saved);
  },

  async 'a link leaves it alone'(page) {
    await page.openFile('donut.procsdf', readProject('donut'));
    const link = `#s=${await page.pack()}`;
    await page.open(link, { isFresh: false });
    assert(!(await getTypes(page)).includes('Cone'));
    await page.open('', { isFresh: false });
    assert((await getTypes(page)).includes('Cone'));
  },

  async 'a scene that never finished loading is not opened again'(page) {
    await page.run(() => localStorage.setItem('opening', 'yes'));
    await page.open('', { isFresh: false });
    assert(!(await getTypes(page)).includes('Cone'));
    // Nobody can read it while the page is busy, so that time doesn't count.
    await page.run(() => { for (const end = performance.now() + 6000; performance.now() < end;); });
    await page.sleep(300);
    assert.match((await page.status()).notification, /Undo brings it back/);
    await page.waitFor('the message to go away', async () => !(await page.status()).notification);
  },
};