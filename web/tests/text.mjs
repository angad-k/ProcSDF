import assert from 'node:assert/strict';

// Seen from the side, where a ray that goes too far would miss the thin letters.
const makeScene = text => JSON.stringify({
  version: 3,
  camera: { origin: [2, 0, 3.46], yaw: 30, pitch: 0, distance: 4 },
  nodes: [
    { id: 0, type: 'Text', text, values: { size: 0.9, depth: 0.1, corner: 0.02 } },
    { id: 1, type: 'Object node', inputs: [0], material: 0 },
  ],
  materials: [{ id: 0, type: 'Diffuse', values: { color: [1, 0.2, 0.1] } }],
});

export default {
  async 'every letter of a text is there'(page) {
    await page.openFile('text.procsdf', makeScene('I I I I I'));
    await page.waitForPicture(4);
    // A line of pixels through the middle crosses every letter once.
    const { x, y, width, height } = await page.findArea('Picture');
    const colors = await page.getColors(...Array.from({ length: Math.floor(width) }, (_, i) => [x + i, y + height / 2]));
    const isLetter = colors.map(([red, , blue]) => red > blue + 30);
    assert.equal(isLetter.filter((is, i) => is && !isLetter[i - 1]).length, 5);
  },

  async 'a text can say anything'(page) {
    for (const text of ['', ' ', 'Größe "2" <b>', '\u{1F600} \u4F60\u597D', 'long '.repeat(39)]) {
      await page.openFile('text.procsdf', makeScene(text));
      await page.waitForPicture();
      assert.equal(JSON.parse(await page.save()).nodes[0].text, text);
    }
  },

  async 'a text can be typed'(page) {
    await page.click('New');
    await page.click('Add');
    await page.type('letters');
    await page.press('Enter');
    await page.click('Text');
    await page.press('Control+a');
    await page.type('Hi you');
    await page.press('Enter');
    await page.waitForPicture();
    assert.equal(JSON.parse(await page.save()).nodes.find(node => node.type === 'Text').text, 'Hi you');
  },

  async 'letters that the font misses are explained'(page) {
    for (const [text, isMissing] of [['Größe', false], ['Привет', true]]) {
      await page.openFile('text.procsdf', makeScene(text));
      await page.waitForPicture();
      await page.click('node 0');
      await page.findArea('Text');
      assert.equal((await page.findAll('Missing letters')).length > 0, isMissing, text);
    }
  },

  async 'a click on a letter selects the text'(page) {
    await page.openFile('text.procsdf', makeScene('I').replace('"yaw":30', '"yaw":0').replace('[2,0,3.46]', '[0,0,4]'));
    await page.waitForPicture();
    const { x, y, width, height } = await page.findArea('Picture');
    await page.click([x + width * 0.75, y + height * 0.5]);
    assert.deepEqual(await page.findAll('Move freely'), []);
    await page.click([x + width * 0.5, y + height * 0.5]);
    await page.findArea('Move freely');
  },
};