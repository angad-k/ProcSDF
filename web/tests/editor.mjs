import assert from 'node:assert/strict';

const getProject = async page => JSON.parse(await page.save());

// What every object shows, for instance ['Union(Sphere, Torus)'].
async function getObjects(page) {
  const { nodes } = await getProject(page);
  const describe = id => {
    const node = nodes.find(node => node.id === id);
    const inputs = node?.inputs?.map(describe).join(', ');
    return !node ? 'nothing' : inputs ? `${node.type}(${inputs})` : node.type;
  };
  return nodes.filter(node => node.type === 'Object node').map(node => describe(node.inputs?.[0]));
}

// Changes are remembered as soon as nobody is in the middle of one, which takes a moment.
const waitForHistory = async page => {
  await page.sleep(400);
  await page.settle();
};

async function undo(page) {
  await waitForHistory(page);
  await page.press('Control+z');
}

// A new scene has a sphere with the ID 0 in an object with the ID 1.
async function startNew(page) {
  await page.click('New');
  assert.deepEqual(await getObjects(page), ['Sphere']);
}

async function add(page, name) {
  await page.click('Add');
  await page.click(`add ${name}`);
}

export default {
  async 'a shape from the menu gets an object, so that it can be seen'(page) {
    await startNew(page);
    await add(page, 'Torus');
    assert.deepEqual(await getObjects(page), ['Sphere', 'Translation(Torus)']);
    await page.waitForPicture();
  },

  async 'an operation combines what is there'(page) {
    await page.press('Escape');
    await add(page, 'Union');
    assert.deepEqual(await getObjects(page), ['Union(Sphere, Translation(Torus))']);
    await page.waitForPicture();
  },

  async 'new shapes go beside the others'(page) {
    const getMoves = async () => (await getProject(page)).nodes.filter(({ type }) => type === 'Translation').map(({ values }) => values.offset);
    await startNew(page);
    await add(page, 'Box');
    // The sphere and the box both reach 1 to every side.
    assert.deepEqual(await getMoves(), [[2.25, 0, 0]]);
    // The box is still the one that is selected.
    await page.findArea('Size');
    await undo(page);
    assert.deepEqual(await getObjects(page), ['Sphere']);
    assert.equal((await getProject(page)).nodes.length, 2);
    await page.press('Control+y');
    await page.press('Escape');
    await add(page, 'Torus');
    const [, [x, y, z]] = await getMoves();
    assert(x < -2 && y === 0 && z === 0, `The torus is at ${[x, y, z]}`);

    // Beside means to the left or right in the picture, also after turning it.
    await startNew(page);
    const { x: left, y: top, width, height } = await page.findArea('Picture');
    const start = [left + width * 0.1, top + height * 0.2];
    await page.drag(start, [start[0] + Math.min(width, height) / 2, start[1]]);
    await add(page, 'Box');
    const [[turnedX, , turnedZ]] = await getMoves();
    assert.deepEqual([turnedX, Math.abs(turnedZ)], [0, 2.25]);
  },

  async 'typing finds nodes, also by other words'(page) {
    await startNew(page);
    await page.press('Tab');
    await page.findArea('Search');
    await page.type('donut');
    await page.press('Enter');
    assert.deepEqual(await getObjects(page), ['Sphere', 'Translation(Torus)']);
    await page.press('Tab');
    await page.findArea('Search');
    await page.type('melt');
    await page.press('ArrowDown');
    await page.press('ArrowUp');
    await page.press('Enter');
    // It goes behind the node that was selected and waits for another one.
    assert.deepEqual(await getObjects(page), ['Sphere', 'Translation(Union(Torus, nothing))']);
    await page.press('Tab');
    await page.findArea('Search');
    await page.type('cone');
    await page.press('Enter');
    assert.deepEqual(await getObjects(page), ['Sphere', 'Translation(Union(Torus, Cone))']);
  },

  async 'a wire can be dragged from one node to another'(page) {
    await startNew(page);
    await add(page, 'Box');
    await page.drag('output 0', 'input 3 0');
    assert.deepEqual(await getObjects(page), ['Sphere', 'Sphere']);
    // Anywhere on a node is fine too.
    await page.drag('output 2', 'node 1');
    assert.deepEqual(await getObjects(page), ['Box', 'Sphere']);
    // Pulling the end of a wire onto nothing takes it off.
    const [x, y] = await page.find('input 1 0');
    await page.drag([x, y], [x - 20, y - 120]);
    assert.deepEqual(await getObjects(page), ['nothing', 'Sphere']);
    await undo(page);
    assert.deepEqual(await getObjects(page), ['Box', 'Sphere']);
  },

  async 'a wire that ends on nothing asks what to add'(page) {
    await startNew(page);
    const [x, y] = await page.find('output 0');
    await page.drag([x, y], [x + 30, y + 150]);
    await page.findArea('Search');
    // Nothing goes into a shape, so there are none.
    assert.deepEqual(await page.findAll('add Sphere'), []);
    await page.click('add Move');
    // The object moved to the end.
    assert.deepEqual(await getObjects(page), ['Translation(Sphere)']);
  },

  async 'nodes can be moved, and undo and redo work'(page) {
    await startNew(page);
    const getPlace = async () => (await getProject(page)).nodes[0].at;
    const before = await getPlace();
    const [x, y] = await page.find('node 0');
    await page.drag([x, y], [x + 30, y + 110]);
    const after = await getPlace();
    assert.notDeepEqual(after, before);
    await undo(page);
    assert.deepEqual(await getPlace(), before);
    await page.press('Control+y');
    assert.deepEqual(await getPlace(), after);
    await page.press('Control+z');
    assert.deepEqual(await getPlace(), before);
    await page.press('Control+Shift+z');
    assert.deepEqual(await getPlace(), after);
  },

  async 'shortcuts go by what is printed on the keys'(page) {
    await startNew(page);
    await add(page, 'Union');
    assert.deepEqual(await getObjects(page), ['Union(Sphere, nothing)']);
    await waitForHistory(page);
    // Z is where Y is on other keyboards.
    const pressGerman = async (key, code) => {
      const isKept = await page.run(async (key, code) => {
        const send = (type, details) => !document.dispatchEvent(new KeyboardEvent(type, { ctrlKey: true, bubbles: true, cancelable: true, ...details }));
        send('keydown', { key: 'Control', code: 'ControlLeft' });
        const isKept = send('keydown', { key, code });
        send('keyup', { key, code });
        send('keyup', { key: 'Control', code: 'ControlLeft', ctrlKey: false });
        return isKept;
      }, key, code);
      await page.settle();
      return isKept;
    };
    assert(await pressGerman('z', 'KeyY'));
    assert.deepEqual(await getObjects(page), ['Sphere']);
    assert(await pressGerman('y', 'KeyZ'));
    assert.deepEqual(await getObjects(page), ['Union(Sphere, nothing)']);
    // The browser still gets its own.
    assert.equal(await pressGerman('r', 'KeyR'), false);
  },

  async 'nodes can be copied, pasted and duplicated'(page) {
    await startNew(page);
    await page.click('node 0');
    await page.press('Control+c');
    await page.press('Control+v');
    assert.deepEqual(await getObjects(page), ['Sphere', 'Translation(Sphere)']);
    await page.press('Control+a');
    await page.press('Control+d');
    assert.equal((await getObjects(page)).length, 4);
    await page.waitForPicture();
  },

  async 'copies go beside the others'(page) {
    const getMoves = async () => (await getProject(page)).nodes.filter(({ type }) => type === 'Translation').map(({ values }) => values.offset);
    await startNew(page);
    await page.press('Control+a');
    await page.press('Control+d');
    assert.deepEqual(await getMoves(), [[2.25, 0, 0]]);
    await undo(page);
    assert.deepEqual(await getObjects(page), ['Sphere']);
    assert.equal((await getProject(page)).nodes.length, 2);
    await page.press('Control+y');

    // A copy that has a Move node already only gets another offset. Both spheres move by the same distance here.
    await page.press('Control+a');
    await page.press('Control+c');
    await page.press('Control+v');
    assert.deepEqual(await getObjects(page), ['Sphere', 'Translation(Sphere)', 'Translation(Sphere)', 'Translation(Sphere)']);
    const places = (await getMoves()).map(([x]) => x).sort((a, b) => a - b);
    assert.deepEqual(places, [2.25, 4.5, 6.75]);
    await page.waitForPicture();

    // What is cut goes back to where it was.
    await startNew(page);
    await page.press('Control+a');
    await page.press('Control+x');
    assert.deepEqual(await getObjects(page), []);
    await page.press('Control+v');
    assert.deepEqual(await getObjects(page), ['Sphere']);
  },

  async 'copies of something that moves keep moving'(page) {
    const project = {
      version: 3, camera: { origin: [0, 0, 8], yaw: 0, pitch: 0, distance: 8 },
      nodes: [
        { id: 0, type: 'Sphere', at: [0, 0], values: { radius: 1 } },
        { id: 1, type: 'Translation', at: [192, 0], inputs: [0], values: { offset: [{ value: 0, motion: 'swing', from: -1, to: 1 }, 0, 0] } },
        { id: 2, type: 'Object node', at: [384, 0], inputs: [1], material: 0 },
      ],
      materials: [{ id: 0, type: 'Diffuse', name: 'Matte' }],
    };
    await page.openFile('moving.procsdf', JSON.stringify(project));
    await page.press('Control+a');
    await page.press('Control+d');
    const moves = (await getProject(page)).nodes.filter(({ type }) => type === 'Translation');
    assert.equal(moves.length, 2);
    const [{ from, to, motion }] = moves[1].values.offset;
    assert.equal(motion, 'swing');
    assert(Math.abs(to - from - 2) < 0.001 && from !== -1, `The copy goes from ${from} to ${to}`);
  },

  async 'a key that is pressed shortly works once, however slow everything is'(page) {
    await startNew(page);
    await page.click('node 0');
    await page.run(() => {
      window.realFrame = window.requestAnimationFrame;
      window.requestAnimationFrame = callback => realFrame(time => {
        for (const end = performance.now() + 160; performance.now() < end;);
        callback(time);
      });
    });
    await page.press('Control+d');
    await page.run(() => { window.requestAnimationFrame = realFrame; });
    assert.deepEqual(await getObjects(page), ['Sphere', 'Translation(Sphere)']);
  },

  async 'deleting a node leaves the others connected'(page) {
    await startNew(page);
    await add(page, 'Move');
    assert.deepEqual(await getObjects(page), ['Translation(Sphere)']);
    await page.press('Delete');
    assert.deepEqual(await getObjects(page), ['Sphere']);
    await page.press('Control+a');
    await page.press('Backspace');
    assert.deepEqual((await getProject(page)).nodes, []);
    // There is something to start with again.
    await page.click('start Box');
    assert.deepEqual(await getObjects(page), ['Box']);
  },

  async 'a frame selects several nodes'(page) {
    await startNew(page);
    await add(page, 'Box');
    const first = await page.findArea('node 0');
    const last = await page.findArea('node 3');
    await page.drag([first.x - 10, first.y - 10], [last.x + last.width + 10, last.y + last.height + 10]);
    await page.click('Delete');
    assert.deepEqual((await getProject(page)).nodes, []);
  },

  async 'a material can be another kind and keeps its color'(page) {
    await startNew(page);
    await add(page, 'Box');
    await page.click('node 3');
    const [, before] = (await getProject(page)).materials;
    assert.equal(before.type, 'Diffuse');
    await page.click('Metal');
    const [, after] = (await getProject(page)).materials;
    assert.equal(after.type, 'Metal');
    assert.equal(after.values.color.length, 3);
    assert.deepEqual(after.values.color, before.values.color);
    await page.click('New material');
    const { nodes, materials } = await getProject(page);
    assert.equal(materials.length, 3);
    assert.equal(nodes[3].material, materials[2].id);
    await page.waitForPicture();
  },

  // Has to come before anything else opens the examples.
  async 'examples have pictures, which load when someone wants to see them'(page) {
    const countLoaded = () => page.run(() => performance.getEntriesByType('resource').filter(({ name }) => name.includes('/examples/')).length);
    assert.equal(await countLoaded(), 0);
    await page.click('Examples');
    const { x, y, width, height } = await page.findArea('Rubber duck');
    await page.waitFor('the yellow duck', async () => {
      const [[red, green, blue]] = await page.getColors([x + width / 2, y + height / 2]);
      return red > 200 && green > 140 && blue < 120;
    });
    assert.equal(await countLoaded(), await page.run(() => procsdf._procsdf_example_count()));
    await page.press('Escape');
  },

  async 'the dialogs open and close'(page) {
    const isThere = async label => (await page.findAll(label)).length > 0;
    for (const [menu, item, content] of [['Help', 'About', 'Archived project'], ['Help', 'Shortcuts', 'Close'], ['Export', 'Picture', 'Full HD']]) {
      await page.click(menu);
      await page.click(item);
      await page.findArea(content);
      await page.press('Escape');
      await page.waitFor(`${item} to close`, async () => !await isThere(content));
    }
    await page.click('Examples');
    await page.click('Saturn');
    assert.equal((await getObjects(page)).length, 3);
    await undo(page);
    assert.notEqual((await getObjects(page)).length, 3);
  },

  async 'dragging the picture turns the camera'(page) {
    const getYaw = async () => (await getProject(page)).camera.yaw;
    const before = await getYaw();
    // What is selected can have handles in the middle.
    const { x, y, width, height } = await page.findArea('Picture');
    const start = [x + width * 0.2, y + height * 0.2];
    await page.drag(start, [start[0] + 80, start[1]]);
    assert.notEqual(await getYaw(), before);
    await page.click('Reset the camera');
    await page.waitFor('the camera', async () => await getYaw() === before);
  },

  async 'the picture can fill the window'(page) {
    await page.click('Hide the editor');
    const { width } = await page.findArea('Picture');
    assert.equal(width, await page.run(() => innerWidth));
    assert.deepEqual(await page.findAll('Add'), []);
    await page.press('Escape');
    await page.findArea('Add');
  },

  async 'the buttons at the top fit into every window'(page) {
    const buttons = ['New', 'Open', 'Examples', 'Save', 'Undo', 'Redo', 'Surprise me', 'Remix', 'Export', 'Share', 'Help'];
    for (const size of [[701, 500], [820, 600], [1000, 700], [1200, 700], [2000, 1200]]) {
      await page.resize(...size);
      await page.waitFor('the new size', async () => {
        const help = (await page.findAll('Help'))[0];
        return help && Math.abs(help.x + help.width - size[0]) < 40;
      });
      let end = 0;
      for (const button of buttons) {
        const area = await page.findArea(button);
        assert(area.x >= end, `${button} covers another button in a window of ${size}`);
        end = area.x + area.width;
      }
      assert(end <= size[0]);
    }
    await page.resize(1440, 900);
  },

  async 'nothing is drawn while nobody does anything'(page) {
    // A small picture with few samples is finished sooner.
    await page.resize(1000, 400);
    await startNew(page);
    const project = await getProject(page);
    project.settings = { ...project.settings, quality: { samples: 16 } };
    await page.openFile('small.procsdf', JSON.stringify(project));
    await page.waitForPicture();
    await page.waitFor('the finished picture', async () => !(await page.status()).isBusy);
    await page.sleep(2500);
    const calls = await page.run(async () => {
      let calls = 0;
      const { drawElements } = WebGL2RenderingContext.prototype;
      WebGL2RenderingContext.prototype.drawElements = function (...parameters) {
        calls++;
        return drawElements.apply(this, parameters);
      };
      await new Promise(done => setTimeout(done, 1500));
      WebGL2RenderingContext.prototype.drawElements = drawElements;
      return calls;
    });
    assert.equal(calls, 0);
  },
};
