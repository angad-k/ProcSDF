import assert from 'node:assert/strict';

// A ball on the left and a box on the right, seen from the front and a bit from above.
const SCENE = JSON.stringify({
  version: 3,
  camera: { origin: [0, 2.7362, 7.5175], yaw: 0, pitch: 20, distance: 8 },
  settings: { camera: { focal: 2 } },
  nodes: [
    { id: 0, type: 'Sphere', values: { radius: 0.7 } },
    { id: 1, type: 'Translation', inputs: [0], values: { offset: [-1.2, 0, 0] } },
    { id: 2, type: 'Object node', inputs: [1], material: 0 },
    { id: 3, type: 'Box', values: { size: [1.2, 1.2, 1.2] } },
    { id: 4, type: 'Translation', inputs: [3], values: { offset: [1.2, 0, 0] } },
    { id: 5, type: 'Object node', inputs: [4], material: 1 },
  ],
  materials: [{ id: 0, type: 'Diffuse' }, { id: 1, type: 'Shiny' }],
});

// Opens the scene. Returns a function that says where on the screen a position is, and how many pixels a unit has.
async function openScene(page) {
  await page.openFile('handles.procsdf', SCENE);
  await page.waitForPicture();
  const { x, y, width, height } = await page.findArea('Picture');
  const unit = Math.min(width, height) / 8;
  return { unit, at: (right, up = 0) => [x + width / 2 + right * unit, y + height / 2 - up * unit] };
}

async function assertHandlesAt(page, [x, y]) {
  const [foundX, foundY] = await page.find('Move freely');
  assert(Math.hypot(foundX - x, foundY - y) < 4, `The handles should be at ${x}, ${y} and are at ${foundX}, ${foundY}`);
}

const getValues = async (page, type) => JSON.parse(await page.save()).nodes.filter(node => node.type === type).map(node => node.values);

export default {
  async 'a click in the picture selects what is there'(page) {
    const { at } = await openScene(page);
    assert.deepEqual(await page.findAll('Move freely'), []);
    await page.click(at(-1.2));
    await assertHandlesAt(page, at(-1.2));
    await page.click(at(1.2));
    await assertHandlesAt(page, at(1.2));
    await page.click(at(0, 2.5));
    assert.deepEqual(await page.findAll('Move freely'), []);
  },

  async 'handles move, turn and resize something'(page) {
    const { at, unit } = await openScene(page);
    const before = await page.save();
    await page.click(at(1.2));

    const from = await page.find('Move X');
    await page.drag(from, [from[0] + unit, from[1]]);
    const [ball, box] = (await getValues(page, 'Translation')).map(({ offset }) => offset);
    assert.deepEqual(ball, [-1.2, 0, 0]);
    assert(Math.abs(box[0] - 2.2) < 0.15 && Math.abs(box[1]) < 1e-3 && Math.abs(box[2]) < 1e-3, `The box should be at 2.2, 0, 0 and is at ${box}`);
    await assertHandlesAt(page, at(box[0]));

    const ring = await page.find('Turn Y');
    await page.drag(ring, [ring[0] + 40, ring[1]]);
    const [turn] = await getValues(page, 'Rotation_Y');
    assert(turn?.angle > 5, `The box should have turned to the right and has ${JSON.stringify(turn)}`);

    const knob = await page.find('Resize');
    await page.drag(knob, [knob[0] + 40, knob[1] - 40]);
    const [scale] = await getValues(page, 'Scale');
    assert(scale?.factor > 1.2, `The box should be bigger and has ${JSON.stringify(scale)}`);
    // Its middle stays where it is.
    await assertHandlesAt(page, at(box[0]));

    for (let i = 0; i < 3; i++) {
      await page.press('Control+z');
    }
    assert.deepEqual(JSON.parse(await page.save()).nodes, JSON.parse(before).nodes);
  },
};
