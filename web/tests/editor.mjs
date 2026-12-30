import assert from 'node:assert/strict';

const countNodes = async (page, type) => JSON.parse(await page.save()).nodes.filter(node => node.type === type).length;

export default {
  async 'a node can be added from the menu'(page) {
    await page.open();
    const before = await countNodes(page, 'Torus');
    await page.click('Add');
    await page.click('Torus');
    assert.equal(await countNodes(page, 'Torus'), before + 1);
  },

  async 'dragging the picture turns the camera'(page) {
    const getYaw = async () => JSON.parse(await page.save()).camera.yaw;
    const before = await getYaw();
    const [x, y] = await page.find('Picture');
    await page.drag([x, y], [x + 80, y]);
    assert.notEqual(await getYaw(), before);
  },
};
