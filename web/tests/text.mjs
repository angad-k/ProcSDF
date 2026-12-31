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

const getText = async page => JSON.parse(await page.save()).nodes.find(node => node.type === 'Text').text;

// Opens a text that is seen from the front and gives the runs of its pixels in a line across or down the middle of the picture.
// The height is how much further up or down that is, in pixels.
async function findRuns(page, text, { height = 0, isDown = false } = {}) {
  await page.openFile('text.procsdf', makeScene(text).replace('"yaw":30', '"yaw":0').replace('[2,0,3.46]', '[0,0,4]'));
  await page.waitForPicture(4);
  const area = await page.findArea('Picture');
  const places = Array.from({ length: Math.floor(isDown ? area.height : area.width) }, (_, i) => (
    isDown ? [area.x + area.width / 2, area.y + i] : [area.x + i, area.y + area.height / 2 - height]));
  const runs = [];
  (await page.getColors(...places)).forEach(([red, green], i) => {
    // The sky is almost as red further down.
    if (red > green + 60) {
      if (runs.at(-1)?.end === i) {
        runs.at(-1).end++;
      } else {
        runs.push({ start: i, end: i + 1 });
      }
    }
  });
  return runs;
}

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

  async 'a long text stays whole'(page) {
    const getText = async () => JSON.parse(await page.save()).nodes[0].text;
    // 3 bytes for each of these, and only 1000 fit.
    for (const [text, expected] of [['long '.repeat(100), 'long '.repeat(100)], ['ab' + '\u4F60'.repeat(400), 'ab' + '\u4F60'.repeat(332)]]) {
      await page.openFile('text.procsdf', makeScene(text));
      await page.waitForPicture(1);
      assert.equal(await getText(), expected);
    }
    await page.click('node 0');
    await page.findArea('Full text');
    await page.click('Text');
    await page.press('End');
    await page.press('Backspace');
    await page.type('b');
    await page.press('Enter');
    assert.equal(await getText(), 'ab' + '\u4F60'.repeat(331) + 'b');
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

  async 'too many texts are explained'(page) {
    const project = JSON.parse(makeScene('A'));
    const message = 'Some 3D texts are missing, because a scene only has room for 24 different ones.';
    for (const count of [24, 25]) {
      // Only one of them is in the picture, because a shader with all of them takes long.
      project.nodes = Array.from({ length: count }, (_, i) => ({ id: i, type: 'Text', text: `T${i + 10}`, at: [0, i * 80] }));
      project.nodes.push({ id: count, type: 'Object node', inputs: [0], material: 0, at: [200, 0] });
      await page.openFile('many.procsdf', JSON.stringify(project));
      await page.waitForPicture(1);
      assert.equal((await page.findAll(message)).length, count - 24);
    }
    // A click goes to one of them, and there is room again when it says the same as another.
    await page.click(message);
    await page.click('Text');
    await page.press('Control+a');
    await page.type('T10');
    await page.press('Enter');
    await page.waitFor('the message to go away', async () => (await page.findAll(message)).length === 0);
  },

  async 'letters that the font misses are explained'(page) {
    for (const [text, isMissing] of [['Größe', false], ['Привет', true], ['नमस्ते', false], ['酒とラーメン', false], ['ज़\u200D', false], ['\u8B0E', true]]) {
      await page.openFile('text.procsdf', makeScene(text));
      await page.waitForPicture();
      await page.click('node 0');
      await page.findArea('Text');
      assert.equal((await page.findAll('Missing letters')).length > 0, isMissing, text);
    }
  },

  async 'Hindi letters stand where they belong'(page) {
    const [letter] = await findRuns(page, 'I', { isDown: true });
    const size = letter.end - letter.start;
    // The sign for a short i is a line on the left of its letter, although it comes second. For a long one it is on the right.
    const getWidths = async text => (await findRuns(page, text, { height: -0.2 * size })).map(({ start, end }) => end - start);
    const [short, long] = [await getWidths('पि'), await getWidths('पी')];
    assert.deepEqual([short.length, long.length], [2, 2]);
    assert.ok(short[0] * 2 < short[1] && long[1] * 2 < long[0], `${short} and ${long} pixels wide`);
    // An n without a vowel has a stroke below it at the end of a word. Before another letter it is just a part of it.
    const countBelow = async text => (await findRuns(page, text, { height: -0.75 * size })).length;
    assert.deepEqual([await countBelow('न्म'), await countBelow('न्')], [0, 1]);
  },

  async 'Hindi and Japanese can be typed and pasted'(page) {
    await page.openFile('text.procsdf', makeScene('A'));
    await page.click('node 0');
    await page.click('Text');
    await page.press('Control+a');
    // A key can also stand for several characters.
    await page.type(['ह', 'ि', 'न', '्', 'द', 'ी', ' ', 'क्ष', ' ']);
    await page.compose('ｒ', 'らー', 'ラーメン');
    await page.type('!');
    assert.equal(await getText(page), 'हिन्दी क्ष ラーメン!');
    await page.compose('さけ', '酒');
    await page.press('Backspace');
    await page.run(() => {
      const clipboardData = new DataTransfer();
      clipboardData.setData('text/plain', '居酒屋');
      document.activeElement.dispatchEvent(new ClipboardEvent('paste', { clipboardData, bubbles: true, cancelable: true }));
    });
    await page.press('Control+v');
    await page.press('Enter');
    const text = 'हिन्दी क्ष ラーメン!居酒屋';
    assert.equal(await getText(page), text);
    assert.deepEqual(await page.findAll('Missing letters'), []);

    // It is still the same after undo, in a link and in a file.
    await page.click('Undo');
    assert.notEqual(await getText(page), text);
    await page.click('Redo');
    assert.equal(await getText(page), text);
    const [link, file] = [await page.pack(), await page.save()];
    await page.open(`#s=${link}`);
    assert.equal(await getText(page), text);
    await page.openFile('text.procsdf', file);
    await page.waitForPicture();
    assert.equal(await getText(page), text);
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