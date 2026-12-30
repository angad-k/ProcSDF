import assert from 'node:assert/strict';

const getProject = async page => JSON.parse(await page.save());
const isThere = async (page, label) => (await page.findAll(label)).length > 0;
const waitUntilGone = (page, label) => page.waitFor(`${label} to be gone`, async () => !await isThere(page, label));

// The tour goes on by itself a moment after something was done, and then it selects a shape.
const waitForNumber = page => page.waitFor('the number of a shape', async () => await isThere(page, 'Duplicate') && await isThere(page, 'Move Radius'));

export default {
  async 'people who are new get a tour, and do what it says'(page) {
    await page.resize(1280, 720);
    await page.open('', { hasTour: true });
    await page.findArea('Skip the tour');

    const { x, y, width, height } = await page.findArea('Picture');
    const start = [x + width * 0.2, y + height * 0.2];
    await page.drag(start, [start[0] + 80, start[1] + 10]);

    // The number of a shape is selected and waits in the panel.
    await waitForNumber(page);
    const number = await page.find('Radius');
    const before = await getProject(page);
    await page.drag(number, [number[0] + 40, number[1]]);
    const after = await getProject(page);
    assert.notDeepEqual(after.nodes, before.nodes);

    // Clicking the wave too early would count as changing something.
    await page.sleep(1500);
    await page.click('Move Radius');
    await page.findArea('Finish the tour');
    assert.notDeepEqual((await getProject(page)).nodes, after.nodes);

    await page.click('Surprise me');
    // Only the preview, because the first sample of some scenes takes minutes without a graphics card.
    await page.waitForPicture(0);
    await page.click('Finish the tour');
    await waitUntilGone(page, 'Finish the tour');
  },

  async 'it does not come back'(page) {
    await page.open('', { isFresh: false });
    await page.waitForPicture();
    await page.sleep(2000);
    assert.equal(await isThere(page, 'Skip the tour'), false);
  },

  async 'it can be skipped and started again'(page) {
    await page.open('');
    await page.click('Help');
    await page.click('Show me around');
    await page.click('Next step');
    await waitForNumber(page);
    await page.click('Skip the tour');
    await waitUntilGone(page, 'Skip the tour');
    assert.equal(await page.run(() => localStorage.getItem('tour')), 'seen');
  },

  async 'links come without a tour'(page) {
    const link = await page.pack();
    await page.open(`#s=${link}`, { hasTour: true });
    await page.waitForPicture();
    await page.sleep(2000);
    assert.equal(await isThere(page, 'Skip the tour'), false);
    // The next visit is the first one without a link.
    assert.equal(await page.run(() => localStorage.getItem('tour')), null);
  },

  async 'it fits into every window, and an empty scene gets a shape'(page) {
    await page.click('New');
    await page.press('Control+a');
    await page.press('Delete');
    await page.click('Help');
    await page.click('Show me around');
    for (const button of ['Next step', 'Next step', 'Next step', 'Finish the tour']) {
      for (const [width, height] of [[701, 500], [1000, 700], [1280, 720]]) {
        await page.resize(width, height);
        await page.settle();
        const area = await page.findArea(button);
        assert(area.x >= 0 && area.y >= 0 && area.x + area.width <= width && area.y + area.height <= height, `${button} is cut off at ${width} x ${height}`);
      }
      await page.click(button);
    }
    assert((await getProject(page)).nodes.some(({ type }) => type === 'Sphere'));
  },
};
