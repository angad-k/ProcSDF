import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const SIZE = [1000, 400];
const readCode = path => readFileSync(new URL(`../../Assets/${path}.glsl`, import.meta.url), 'utf8');

// Puts a text into the clipboard, like someone who copied it from another page, and pastes it.
const paste = async (page, text) => {
  await page.run(text => {
    const clipboardData = new DataTransfer();
    clipboardData.setData('text/plain', text);
    document.dispatchEvent(new ClipboardEvent('paste', { clipboardData }));
  }, text);
  await page.press('Control+v');
};
const getScene = async page => JSON.parse(await page.save());
const waitForCode = (page, check) => page.waitFor('the new code', async () => check((await getScene(page)).customNodes?.join('') ?? ''));
const start = async (page, template) => {
  await page.resize(...SIZE);
  await page.click('New');
  await page.click('Add');
  await page.type(template);
  await page.press('Enter');
  await page.findArea('Code');
};
// Takes the place of everything that is there.
const write = async (page, code) => {
  await page.press('Control+a');
  await paste(page, code);
};

export default {
  async 'a new shape works and shows what people write'(page) {
    await start(page, 'new shape');
    await page.waitForPicture();
    // It goes beside the ball of the new scene, like the other shapes.
    assert.ok((await getScene(page)).nodes.some(node => node.type === 'Translation'));
    await write(page, 'float Wall(vec3 position, float thickness = 0.5) { return abs(position.z) - thickness; }');
    await waitForCode(page, code => code.includes('Wall'));
    await page.waitForPicture(4);
    const { nodes } = await getScene(page);
    assert.ok(nodes.some(node => node.type === 'Wall'));
    // The wall is everywhere, also where the ball of the new scene isn't.
    const { x, y, height } = await page.findArea('Picture');
    const [wall] = await page.getColors([x + 20, y + height * 0.5]);
    assert.ok(wall[0] > 120 && wall[2] < 90, `The wall should be orange and is ${wall}`);
  },

  async 'operations, transforms and patterns work'(page) {
    await start(page, 'new transform');
    await page.waitForPicture();
    // An operation needs two shapes.
    await page.click('New');
    await page.click('Add');
    await page.type('box');
    await page.press('Enter');
    await page.press('Control+a');
    await page.click('Add');
    await page.type('new operation');
    await page.press('Enter');
    await page.findArea('It works. Changes show as soon as you stop typing.');
    await page.waitForPicture();
    const { nodes } = await getScene(page);
    // The box was placed beside the sphere.
    assert.deepEqual(nodes.find(node => node.type === 'MyOperation').inputs.map(id => nodes.find(node => node.id === id).type), ['Sphere', 'Translation']);
    await page.click('New');
    await page.click('node 1');
    await page.scroll('Material name', 300);
    await page.click('Your own');
    await page.findArea('Code');
    await page.waitForPicture();
    assert.equal((await getScene(page)).materials[0].type, 'MyPattern');
  },

  async 'code can use the shapes and operations that are there already'(page) {
    await start(page, 'new shape');
    await write(page, `float Everything(vec3 position)
{
    vec3 start = vec3(0.0, -1.0, 0.0), end = vec3(0.0, 1.0, 0.0);
    float dist = Union(Sphere(position, 1.0), Box(position, vec3(1.0)), 0.2);
    dist = Subtraction(dist, RoundBox(Rotation_X(position, 45.0), vec3(0.5), 0.1), 0.1);
    dist = Union(dist, min(Cylinder(position, start, end, 0.2), Capsule(position, start, end, 0.2)), 0.1);
    return Intersection(min(dist, Cone(position, 0.5, 1.0)), Torus(position, 1.0, 0.8), 0.1);
}`);
    await waitForCode(page, code => code.includes('Everything'));
    await page.waitForPicture();
  },

  async 'mistakes are explained with their line'(page) {
    await start(page, 'new shape');
    for (const [code, message] of [
      ['float Wrong(vec3 position)\n{\n    return length(position) - radius;\n}', "Wrong, line 3: radius isn't defined."],
      ['float Wrong(vec3 position)\n{\n    return length(position) - 1.0\n}', 'Wrong, line 4: Something is wrong before }. Maybe a ; or a bracket is missing.'],
      ['float Wrong(vec3 position)\n{\n    return length(position) - 1;\n}', "Wrong, line 3: Whole numbers and decimals don't mix. Write 2.0 instead of 2."],
    ]) {
      await write(page, code);
      assert.equal(await page.waitFor('the message', async () => (await page.status()).error.includes(message.slice(0, 14)) && (await page.status()).error), message);
    }
    await write(page, 'float Right(vec3 position) { return length(position) - 1.0; }');
    await page.waitFor('the picture', async () => (await page.status()).error === '');
    await page.waitForPicture();
    // The console of the browser got all of these too.
    page.problems.length = 0;
  },

  async 'code that nobody can read stays where it is'(page) {
    await start(page, 'new shape');
    await write(page, 'float Unfinished(vec3 position');
    await page.findArea('Line 1: the ( never gets closed.');
    // The scene still has what worked, and the text is there again after a look at the nodes.
    assert.deepEqual((await getScene(page)).customNodes.map(code => code.includes('MyShape')), [true]);
    await page.click('Back to the nodes');
    await page.click('node 2');
    await page.click('Edit the code');
    await page.findArea('Line 1: the ( never gets closed.');
  },

  async 'settings survive when the code changes, and undo brings it back'(page) {
    await start(page, 'new shape');
    await write(page, 'float Ball(vec3 position, float size = 1.0) { return length(position) - size; }');
    await waitForCode(page, code => code.includes('Ball'));
    await page.click('Size', { count: 2 });
    await page.press('Control+a');
    await page.type('1.5');
    await page.press('Enter');
    await page.click('Code');
    await write(page, 'float Ball(vec3 position, float size = 1.0, float other = 3.0) { return length(position) - size + 0.0*other; }');
    await waitForCode(page, code => code.includes('other'));
    const getBall = async () => (await getScene(page)).nodes.find(node => node.type === 'Ball');
    assert.deepEqual((await getBall()).values, { size: 1.5 });
    await page.waitForPicture();
    await page.click('Undo');
    await waitForCode(page, code => !code.includes('other'));
    assert.deepEqual((await getBall()).values, { size: 1.5 });
  },

  async 'shapes of your own go beside each other'(page) {
    await start(page, 'new shape');
    await page.click('Back to the nodes');
    await page.click('Add');
    await page.type('new shape');
    await page.press('Enter');
    await page.findArea('Code');
    const places = (await getScene(page)).nodes.filter(node => node.type === 'Translation').map(node => node.values.offset[0]);
    // One is on the left of the ball and one on the right.
    assert.equal(places.length, 2);
    assert.ok(Math.abs(places[0] - places[1]) >= 2.2, places.join(' and '));
  },

  async 'undo brings back what people were writing when another scene came'(page) {
    await start(page, 'new shape');
    await page.click('Code');
    await page.press('Control+End');
    await paste(page, '// precious');
    await waitForCode(page, code => code.includes('// precious'));
    // Nothing was clicked before that, so the field still has the keyboard.
    await page.openFile('other.procsdf', JSON.stringify({
      version: 3,
      camera: { origin: [0, 0, 5], yaw: 0, pitch: 0, distance: 5 },
      materials: [{ id: 0, type: 'Diffuse' }],
      nodes: [{ id: 0, type: 'Sphere' }, { id: 1, type: 'Object node', inputs: [0], material: 0 }],
    }));
    await waitForCode(page, code => code === '');
    await page.click('Undo');
    await waitForCode(page, code => code.includes('// precious'));
  },

  async 'a scene with code that does not work says why'(page) {
    const open = async (customMaterials, customNodes, type, custom) => {
      await page.openFile('wrong.procsdf', JSON.stringify({
        version: 3,
        camera: { origin: [0, 0, 5], yaw: 0, pitch: 0, distance: 5 },
        customMaterials,
        customNodes,
        materials: [{ id: 0, type: 'Dots', custom: true }],
        nodes: [{ id: 0, type, custom }, { id: 1, type: 'Object node', inputs: [0], material: 0 }],
      }));
      return (await page.status()).notification;
    };
    const dots = 'vec3 Dots(vec3 position) { return position; }';
    for (const [message, ...scene] of [
      ['the code of the material Dots is missing.', [], [], 'Sphere', false],
      ["the code of the material Dots doesn't work. Line 1: the ( never gets closed.", ['vec3 Dots(vec3 position'], [], 'Sphere', false],
      ["the code of the node Blob doesn't work. Line 1: the ( never gets closed.", [dots], ['float Blob(vec3 position'], 'Blob', true],
      ["this version doesn't have the node Blob.", [dots], [], 'Blob', false],
    ]) {
      assert.equal(await open(...scene), `Couldn't open that: ${message}`);
    }
    assert.equal(await open([dots], [], 'Sphere', false), '');
    page.problems = page.problems.filter(problem => !problem.includes("Couldn't open the project"));
  },

  async 'the code of the samples can be changed'(page) {
    await page.resize(...SIZE);
    for (const name of ['octahedron', 'mandelbulb']) {
      await page.click('New');
      await page.openFile(`${name}.glsl`, readCode(`TestSDFs/${name}`));
      await page.waitForPicture();
      await page.click('Edit the code');
      await page.click('Code');
      await page.press('Control+End');
      // On a slow machine typing takes so long that the first / gets tried out alone.
      await paste(page, '// changed');
      await waitForCode(page, code => code.includes('// changed'));
      await page.waitForPicture();
    }
  },
};
