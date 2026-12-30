// The dialog that saves a 3D model. What is in the files is checked in meshes.mjs.
import assert from 'node:assert/strict';
import { measureSolid, readGLB, readSTL } from './meshes.mjs';

const isThere = async (page, label) => (await page.findAll(label)).length > 0;

async function openDialog(page) {
  await page.click('Export');
  await page.click('3D model');
}

// What gets downloaded from now on ends up in window.modelFile.
const catchFile = page => page.run(() => {
  window.modelFile = null;
  procsdf.downloadFile = (name, bytes) => {
    window.modelFile = { name, bytes: Array.from(bytes) };
  };
});

async function getFile(page) {
  // Without a graphics card this takes a while.
  await page.waitFor('the model', () => isThere(page, 'Done'), 180);
  const { name, bytes } = await page.run(() => window.modelFile);
  return { name, bytes: Buffer.from(bytes) };
}

// Everything that is read from the graphics card takes this many milliseconds longer.
const delayAnswers = (page, delay) => page.run(delay => {
  const { prototype } = WebGL2RenderingContext;
  window.realReadPixels ??= prototype.readPixels;
  prototype.readPixels = delay ? function (...values) {
    realReadPixels.apply(this, values);
    for (const end = performance.now() + delay; performance.now() < end;);
  } : realReadPixels;
}, delay);

export default {
  async 'a model for a printer has the size that was asked for'(page) {
    // The picture goes on being drawn next to it, so a small one leaves more time for the model.
    await page.resize(720, 500);
    await page.click('New');
    await catchFile(page);
    await openDialog(page);
    await page.click('3D printing');
    await page.click('Rough');
    await page.click('Longest side');
    await page.press('Control+a');
    await page.type('50');
    await page.press('Enter');
    await page.click('Make 3D model');
    const { name, bytes } = await getFile(page);
    assert.equal(name, 'model.stl');
    const { size, problems } = measureSolid(readSTL(bytes));
    assert.equal(problems, 0);
    assert(Math.abs(Math.max(...size) - 50) < 0.1, `It is ${size} big`);
    await page.click('Done');
    await page.waitFor('the dialog to close', async () => !await isThere(page, 'Done'));
  },

  async 'a model for Blender keeps its objects apart'(page) {
    await page.click('Add');
    await page.click('add Box');
    await openDialog(page);
    await page.click('Blender and games');
    await page.waitFor('the size to go away', async () => !await isThere(page, 'Longest side'));
    await page.click('Make 3D model');
    const { name, bytes } = await getFile(page);
    assert.equal(name, 'model.glb');
    assert.equal(readGLB(bytes).meshes.length, 2);
    await page.press('Escape');
    await page.waitFor('the dialog to close', async () => !await isThere(page, 'Done'));
  },

  async 'it can be cancelled'(page) {
    await catchFile(page);
    await openDialog(page);
    await page.click('Fine');
    // Fast computers would be done before anybody can click.
    await delayAnswers(page, 100);
    await page.click('Make 3D model');
    await page.click('Cancel');
    await delayAnswers(page, 0);
    await page.findArea('Make 3D model');
    assert.equal((await page.status()).isMeshBusy, false);
    assert.equal(await page.run(() => window.modelFile), null);
    await page.press('Escape');
  },

  async 'slow graphics cards get there too'(page) {
    await page.click('New');
    await catchFile(page);
    await openDialog(page);
    await page.click('Rough');
    await delayAnswers(page, 15);
    await page.click('Make 3D model');
    await getFile(page);
    await delayAnswers(page, 0);
    await page.press('Escape');
  },

  async 'a scene that goes on forever gets a note'(page) {
    await page.click('New');
    await openDialog(page);
    await page.findArea('Make 3D model');
    assert.equal(await isThere(page, 'Endless note'), false);
    await page.press('Escape');
    await page.click('node 0');
    await page.click('Add');
    await page.type('repeat');
    await page.press('Enter');
    const project = JSON.parse(await page.save());
    project.nodes.find(({ type }) => type === 'Repeat').values = { spacing: [3, 0, 3], endless: 1 };
    await page.openFile('endless.procsdf', JSON.stringify(project));
    await openDialog(page);
    await page.findArea('Endless note');
    await page.press('Escape');
  },

  async 'letters are in the model too'(page) {
    await page.click('New');
    const project = JSON.parse(await page.save());
    Object.assign(project.nodes.find(({ type }) => type === 'Sphere'), { type: 'Text', text: 'I I I', values: { size: 1, depth: 0.2, corner: 0 } });
    await page.openFile('text.procsdf', JSON.stringify(project));
    await catchFile(page);
    await openDialog(page);
    // The dialog remembers what was chosen the last time.
    await page.click('3D printing');
    await page.click('Rough');
    await page.click('Make 3D model');
    const { bytes } = await getFile(page);
    const { size, volume, problems } = measureSolid(readSTL(bytes));
    assert.equal(problems, 0);
    // Three bars with a lot of air between them.
    const part = volume / (size[0] * size[1] * size[2]);
    assert(part > 0.2 && part < 0.7, `${part} of the box is full, and it is ${size} big`);
    await page.press('Escape');
  },

  async 'nothing moves in the menu while it is open'(page) {
    // The browser says that it can make videos just when the menu is there.
    await page.run(() => {
      window.realVideo = procsdf.video;
      procsdf.video = { ...realVideo, isAvailable: () => window.canMakeVideos };
      window.canMakeVideos = false;
    });
    await page.click('Export');
    const before = await page.findArea('3D model');
    await page.run(() => { window.canMakeVideos = true; });
    await page.sleep(300);
    assert.deepEqual(await page.findArea('3D model'), before);
    await page.press('Escape');
    await page.waitFor('the menu to close', async () => !await isThere(page, '3D model'));
    await page.click('Export');
    await page.findArea('Video');
    await page.press('Escape');
    await page.run(() => { procsdf.video = realVideo; });
  },

  async 'an empty scene gets a hint instead'(page) {
    await page.click('New');
    await page.press('Control+a');
    await page.press('Delete');
    await openDialog(page);
    await page.findArea('Close');
    assert.equal(await isThere(page, 'Make 3D model'), false);
    await page.press('Escape');
  },
};
