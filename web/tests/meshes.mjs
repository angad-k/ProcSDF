// Exports the scene as triangles and reads the files again.
import assert from 'node:assert/strict';

const STL = 0, GLB = 1;
const LOW = 0, MEDIUM = 1;

// The picture doesn't matter here, so it can be small.
const SIZE = [320, 320];

// Every object is a list of steps like ['Box', { size: [1, 1, 1] }], and what one makes goes into the next. A step can
// have a list with a shape of its own as the third thing, for the second input.
export async function openObjects(page, objects, { custom = [], camera = { origin: [0, 0, 12], yaw: 0, pitch: 0, distance: 12 }, materials, customMaterials } = {}) {
  await page.resize(...SIZE);
  const nodes = [];
  const add = node => nodes.push({ id: nodes.length, at: [0, 0], ...node }) - 1;
  objects.forEach((steps, material) => {
    let last = null;
    for (const [type, { text, ...values }, other] of steps) {
      const inputs = last === null ? [] : [last];
      if (other) {
        inputs.push(add({ type: other[0], values: other[1] }));
      }
      last = add({ type, text, values, inputs, ...(custom.some(code => code.includes(`// name ${type}\n`)) && { custom: true }) });
    }
    add({ type: 'Object node', inputs: [last], material: materials ? material : 0 });
  });
  await page.openFile('objects.procsdf', JSON.stringify({
    version: 3, camera, nodes, materials: materials ?? [{ id: 0, type: 'Diffuse', name: 'Matte' }], ...(custom.length && { customNodes: custom }), customMaterials,
  }));
  await page.waitForPicture();
}

// The file as a Buffer, and what the app says about it.
export async function exportMesh(page, format, detail = LOW, size = 100) {
  await page.run((...settings) => {
    window.meshFile = null;
    procsdf.downloadFile = (name, bytes) => {
      window.meshFile = { name, bytes };
    };
    procsdf._procsdf_export_mesh(...settings);
  }, format, detail, size);
  let progress = 0;
  const { notification, isNotificationError } = await page.waitFor('the mesh', async () => {
    const status = await page.status();
    assert(!status.isMeshBusy || status.meshProgress >= progress, 'The progress went back');
    progress = status.meshProgress;
    return !status.isMeshBusy && status;
  });
  const file = await page.run(async () => {
    if (!window.meshFile) {
      return null;
    }
    const reader = new FileReader();
    const text = new Promise(done => {
      reader.onload = () => done(reader.result);
    });
    reader.readAsDataURL(new Blob([window.meshFile.bytes]));
    return { name: window.meshFile.name, text: (await text).split(',')[1] };
  });
  return { name: file?.name, bytes: file && Buffer.from(file.text, 'base64'), message: notification, isError: isNotificationError };
}

// The triangles as nine numbers each.
export function readSTL(bytes) {
  const count = bytes.readUInt32LE(80);
  assert.equal(bytes.length, 84 + 50 * count, 'The STL file has the wrong size');
  const triangles = [];
  for (let i = 0; i < count; i++) {
    triangles.push(Array.from({ length: 9 }, (_, j) => bytes.readFloatLE(84 + 50 * i + 12 + 4 * j)));
  }
  return triangles;
}

const subtract = (a, b) => a.map((number, i) => number - b[i]);
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];

// Programs for printers only know which corners belong together by their places, so this does the same.
export function measureSolid(triangles) {
  const names = new Map(), edges = new Map();
  const min = [Infinity, Infinity, Infinity], max = [-Infinity, -Infinity, -Infinity];
  let volume = 0;
  for (const triangle of triangles) {
    const corners = [0, 3, 6].map(i => triangle.slice(i, i + 3));
    volume += dot(corners[0], cross(corners[1], corners[2])) / 6;
    const numbers = corners.map(corner => {
      corner.forEach((number, i) => {
        min[i] = Math.min(min[i], number);
        max[i] = Math.max(max[i], number);
      });
      const name = corner.join();
      if (!names.has(name)) {
        names.set(name, names.size);
      }
      return names.get(name);
    });
    assert.equal(new Set(numbers).size, 3, 'A triangle has the same corner twice');
    for (let i = 0; i < 3; i++) {
      const edge = `${numbers[i]} ${numbers[(i + 1) % 3]}`;
      edges.set(edge, (edges.get(edge) ?? 0) + 1);
    }
  }
  // Every edge has one triangle on each side, and they go along it in opposite directions.
  let problems = 0;
  for (const [edge, count] of edges) {
    if (count !== 1 || edges.get(edge.split(' ').reverse().join(' ')) !== 1) {
      problems++;
    }
  }
  return { volume, problems, size: subtract(max, min), min, max, triangles: triangles.length };
}

export function readGLB(bytes) {
  assert.deepEqual([bytes.toString('latin1', 0, 4), bytes.readUInt32LE(4), bytes.readUInt32LE(8)], ['glTF', 2, bytes.length]);
  const jsonLength = bytes.readUInt32LE(12);
  assert.equal(bytes.toString('latin1', 16, 20), 'JSON');
  assert.equal(jsonLength % 4, 0);
  const json = JSON.parse(bytes.toString('utf8', 20, 20 + jsonLength));
  const data = bytes.subarray(28 + jsonLength);
  assert.equal(bytes.readUInt32LE(20 + jsonLength), data.length);
  assert.equal(bytes.toString('latin1', 24 + jsonLength, 28 + jsonLength), 'BIN\0');
  assert.equal(json.buffers[0].byteLength, data.length);

  const read = number => {
    const accessor = json.accessors[number], view = json.bufferViews[accessor.bufferView];
    const size = accessor.type === 'VEC3' ? 3 : 1;
    assert(accessor.byteOffset % 4 === 0 && accessor.byteOffset + 4 * size * accessor.count <= view.byteLength && view.byteOffset + view.byteLength <= data.length);
    const isWhole = accessor.componentType === 5125;
    assert(isWhole || accessor.componentType === 5126);
    const numbers = Array.from({ length: size * accessor.count }, (_, i) => {
      const place = view.byteOffset + accessor.byteOffset + 4 * i;
      return isWhole ? data.readUInt32LE(place) : data.readFloatLE(place);
    });
    return { accessor, numbers };
  };
  const meshes = json.scenes[json.scene].nodes.map(number => {
    const node = json.nodes[number], { primitives: [primitive] } = json.meshes[node.mesh];
    const places = read(primitive.attributes.POSITION), normals = read(primitive.attributes.NORMAL).numbers, indices = read(primitive.indices).numbers;
    assert.equal(places.numbers.length, normals.length);
    const getPlace = i => places.numbers.slice(3 * i, 3 * i + 3), getNormal = i => normals.slice(3 * i, 3 * i + 3);
    for (let i = 0; i < 3; i++) {
      const along = places.numbers.filter((_, j) => j % 3 === i);
      assert.equal(along.reduce((a, b) => Math.min(a, b)), Math.fround(places.accessor.min[i]));
      assert.equal(along.reduce((a, b) => Math.max(a, b)), Math.fround(places.accessor.max[i]));
    }
    assert(indices.length % 3 === 0 && indices.every(i => i < places.accessor.count));
    const color = primitive.attributes.COLOR_0;
    const colors = color === undefined ? null : read(color).numbers;
    assert(!colors || (colors.length === normals.length && colors.every(number => number >= 0 && number <= 1)));
    let wrongNormals = 0;
    const triangles = [];
    for (let i = 0; i < indices.length; i += 3) {
      const numbers = indices.slice(i, i + 3), corners = numbers.map(getPlace);
      const way = cross(subtract(corners[1], corners[0]), subtract(corners[2], corners[0]));
      wrongNormals += numbers.some(number => dot(way, getNormal(number)) < 0) ? 1 : 0;
      triangles.push(corners.flat());
    }
    for (let i = 0; i < normals.length; i += 3) {
      assert(Math.abs(Math.hypot(...normals.slice(i, i + 3)) - 1) < 0.001, 'A normal has the wrong length');
    }
    return { name: node.name, material: json.materials[primitive.material], triangles, wrongNormals, places: places.numbers, colors };
  });
  return { json, meshes };
}

async function exportSolid(page, detail, size) {
  const { name, bytes, message, isError } = await exportMesh(page, STL, detail, size);
  assert(!isError, message);
  assert.equal(name, 'model.stl');
  const solid = measureSolid(readSTL(bytes));
  assert.equal(solid.problems, 0, 'The solid has edges without exactly two triangles');
  assert(solid.volume > 0, 'The solid is inside out');
  return { ...solid, message };
}

const isClose = (number, right, tolerance) => assert(Math.abs(number - right) <= tolerance * Math.abs(right), `${number} should be ${right}`);

// Distances with noise have the most difficult cells that there can be.
const NOISE = `// type primitive
// name Noise
// float_params amount
float Noise(vec3 position, float amount)
{
    vec3 cell = floor(position*5.0);
    float noise = fract(sin(dot(cell, vec3(12.9898, 78.233, 37.719)))*43758.5453) - 0.5;
    return max(noise*amount, length(position) - 1.5);
}`;

export default {
  async 'solids have the right size and volume'(page) {
    const shapes = [
      [['Sphere', { radius: 1 }], [2, 2, 2], 4 / 3 * Math.PI],
      [['Box', { size: [2, 1, 0.5] }], [2, 1, 0.5], 1],
      [['Torus', { radius: 1, tube: 0.25 }], [2.5, 0.5, 2.5], 2 * Math.PI ** 2 * 0.0625],
    ];
    for (const [step, [x, y, z], volume] of shapes) {
      await openObjects(page, [[step]]);
      const solid = await exportSolid(page, LOW, 100);
      const scale = 100 / Math.max(x, y, z);
      // Printers have z upwards.
      [x, z, y].forEach((side, i) => isClose(solid.size[i], side * scale, 0.002));
      isClose(solid.volume, volume * scale ** 3, 0.005);
      assert(Math.abs(solid.min[2]) < 0.001, 'It should stand on the bed');
    }
  },

  async 'boxes have sharp edges, also when they are turned'(page) {
    await openObjects(page, [[['Box', { size: [2, 1, 0.5] }], ['Rotation_X', { angle: 25 }], ['Rotation_Y', { angle: 35 }]]]);
    const { bytes } = await exportMesh(page, GLB, LOW);
    const { meshes: [{ triangles }] } = readGLB(bytes);
    const solid = measureSolid(triangles);
    assert.equal(solid.problems, 0);
    // Edges that are cut off would take away about 2 percent.
    isClose(solid.volume, 1, 0.002);
  },

  async 'difficult scenes are solid too'(page) {
    const scenes = {
      'far away': [[['Box', { size: [0.01, 0.02, 0.01] }], ['Translation', { offset: [3, -5, 2] }]]],
      'huge': [[['Capsule', { start: [0, 0, 0], end: [300, 500, 0], radius: 90 }]]],
      'several objects': [[['Sphere', { radius: 1 }]], [['Box', { size: [1, 1, 1] }], ['Translation', { offset: [0.9, 0, 0] }]], [['Torus', {}], ['Translation', { offset: [0, 3, 0] }]]],
      'something hollow': [[['Sphere', { radius: 1 }], ['Onion', { thickness: 0.3 }], ['Subtraction', {}, ['Box', { size: [1, 5, 1] }]]]],
      'a row of twisted copies': [[['Box', { size: [0.6, 2, 0.6] }], ['Twist', { angle: 120 }], ['Repeat', { spacing: [1, 0, 1.3], copies: 3 }]]],
      'boxes that touch at an edge': [[['Box', { size: [1, 1, 1] }]], [['Box', { size: [1, 1, 1] }], ['Translation', { offset: [1, 1, 0] }]]],
    };
    for (const objects of Object.values(scenes)) {
      await openObjects(page, objects);
      const { message } = await exportSolid(page, LOW);
      assert(!/forever|too thin/.test(message), message);
    }
  },

  async 'custom shapes and noise have no holes'(page) {
    await openObjects(page, [[['Noise', { amount: 0.4 }]]], { custom: [NOISE] });
    const solid = await exportSolid(page, LOW);
    assert(solid.triangles > 20000);
  },

  async 'scenes that go on forever get cut off'(page) {
    await openObjects(page, [[['Sphere', { radius: 0.7 }], ['Repeat', { spacing: [2, 0, 2], endless: 1 }]]], { camera: { origin: [0, 0, 5], yaw: 0, pitch: 0, distance: 5 } });
    const { message, size } = await exportSolid(page, LOW, 100);
    assert.match(message, /goes on forever/);
    // The last spheres end at 4.7 on both sides.
    [100, 100, 100 * 1.4 / 9.4].forEach((side, i) => isClose(size[i], side, 0.02));
  },

  async 'every object is a mesh with its material'(page) {
    const materials = [
      { id: 0, type: 'Diffuse', name: 'Chalk', values: { color: [1, 0.5, 0] } },
      { id: 1, type: 'Metal', name: 'Größe 金', values: { color: [0.9, 0.9, 0.9], roughness: 0.3 } },
      { id: 2, type: 'Dielectric', name: 'Glass', values: { ior: 1.4 } },
      { id: 3, type: 'Light', name: 'Lamp', values: { energy: 5 } },
      { id: 4, type: 'Shiny', name: 'Hidden' },
    ];
    await openObjects(page, [
      [['Sphere', { radius: 1 }]],
      [['Box', { size: [1, 1, 1] }], ['Translation', { offset: [1, 0, 0] }]],
      [['Sphere', { radius: 0.5 }], ['Translation', { offset: [-3, 0, 0] }]],
      [['Torus', {}], ['Translation', { offset: [0, 3, 0] }]],
      [['Sphere', { radius: 0.3 }]],
    ], { materials });
    const { name, bytes, message } = await exportMesh(page, GLB, MEDIUM);
    assert.equal(name, 'model.glb');
    assert.match(message, /One object isn't in it, because it is inside of another one or too thin/);
    const { json, meshes } = readGLB(bytes);
    // The last one is inside of the first one, so nobody can see it.
    assert.deepEqual(meshes.map(mesh => mesh.material.name), ['Chalk', 'Größe 金', 'Glass', 'Lamp']);
    assert.deepEqual(meshes.map(mesh => mesh.name.split(' ')[0]), ['Sphere', 'Box', 'Sphere', 'Torus']);
    const [chalk, metal, glass, lamp] = meshes.map(mesh => mesh.material);
    [1, 0.2140, 0, 1].forEach((number, i) => assert(Math.abs(chalk.pbrMetallicRoughness.baseColorFactor[i] - number) < 0.001));
    assert.deepEqual([chalk.pbrMetallicRoughness.metallicFactor, chalk.pbrMetallicRoughness.roughnessFactor], [0, 1]);
    assert.equal(metal.pbrMetallicRoughness.metallicFactor, 1);
    isClose(metal.pbrMetallicRoughness.roughnessFactor, 0.3, 0.001);
    isClose(glass.extensions.KHR_materials_ior.ior, 1.4, 0.001);
    assert.equal(lamp.extensions.KHR_materials_emissive_strength.emissiveStrength, 5);
    assert.deepEqual([...json.extensionsUsed].sort(), ['KHR_materials_emissive_strength', 'KHR_materials_ior', 'KHR_materials_transmission']);
    for (const mesh of meshes) {
      assert(mesh.wrongNormals <= mesh.triangles.length * 0.001, `${mesh.wrongNormals} of ${mesh.triangles.length} triangles of ${mesh.name} face the wrong way`);
    }
    // Together they are closed, and the ones that nothing touches are closed on their own.
    const together = measureSolid(meshes.flatMap(mesh => mesh.triangles));
    assert.equal(together.problems, 0);
    const alone = measureSolid(meshes[2].triangles);
    assert.equal(alone.problems, 0);
    isClose(alone.volume, 4 / 3 * Math.PI / 8, 0.01);
  },

  async 'parts that are too thin are mentioned'(page) {
    const ball = [['Sphere', { radius: 1 }]];
    const makeThing = (type, values, offset, turn) => [[type, values], ['Rotation_X', { angle: turn }], ['Rotation_Z', { angle: turn }], ['Translation', { offset }]];
    const scenes = [
      ['a plate next to a ball', [ball, makeThing('Box', { size: [1, 0.002, 1] }, [2, 0, 0], 0)], true],
      ['a turned plate', [ball, makeThing('Box', { size: [1, 0.002, 1] }, [2, 0, 0], 33)], true],
      ['a wire that sticks out of a ball', [[...ball, ['Union', {}, ['Capsule', { start: [0, 0, 0], end: [2, 1.3, 0.7], radius: 0.001 }]]]], true],
      ['a grain of sand', [ball, makeThing('Sphere', { radius: 0.001 }, [1.51, 0.52, 0.53], 0)], true],
      ['a turned box', [makeThing('Box', { size: [1, 2, 1] }, [0, 0, 0], 45)], false],
      ['a box that is twisted a lot', [[['Box', { size: [0.6, 2, 0.6] }], ['Twist', { angle: 500 }]]], false],
      ['a box that is bent', [[['Box', { size: [2, 0.3, 0.6] }], ['Bend', { angle: 170 }]]], false],
      ['a plate that is thick enough', [ball, makeThing('Box', { size: [1, 0.12, 1] }, [2, 0, 0], 33)], false],
    ];
    for (const [name, objects, isThin] of scenes) {
      await openObjects(page, objects);
      const { message } = await exportSolid(page, LOW);
      assert.equal(message.includes('Parts that are too thin'), isThin, `${name}: ${message}`);
    }
  },

  async 'texts and patterns are in the mesh'(page) {
    // Red on the right and blue on the left.
    const code = `// type material
vec3 Halves(vec3 position)
{
    return position.x > 0.0 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
}`;
    await openObjects(page, [
      [['Text', { text: 'Hi ö', size: 1, depth: 0.4 }]],
      [['Box', { size: [3, 0.3, 1] }], ['Translation', { offset: [0, -2, 0] }]],
    ], { materials: [{ id: 0, type: 'Diffuse', name: 'Matte' }, { id: 1, type: 'Halves', name: 'Halves', custom: true, values: { surface_roughness: 0.4 } }], customMaterials: [code] });
    const { bytes } = await exportMesh(page, GLB);
    const { meshes: [text, box] } = readGLB(bytes);
    assert.equal(text.name, 'Hi ö');
    assert.equal(text.colors, null);
    const letters = measureSolid(text.triangles);
    assert.equal(letters.problems, 0);
    isClose(letters.size[2], 0.4, 0.02);
    assert(letters.volume > 0.1, 'There are no letters');
    isClose(box.material.pbrMetallicRoughness.roughnessFactor, 0.4, 0.001);
    assert(box.colors.length > 0);
    for (let i = 0; i < box.colors.length; i += 3) {
      assert.deepEqual(box.colors.slice(i, i + 3), box.places[i] > 0 ? [1, 0, 0] : [0, 0, 1]);
    }
  },

  async 'graphics cards that only draw bytes make the same mesh'(page) {
    await openObjects(page, [[['Torus', {}], ['Rotation_X', { angle: 40 }]], [['Box', {}]]]);
    const { bytes } = await exportMesh(page, GLB);
    await page.run(() => {
      window.getExtensions = WebGL2RenderingContext.prototype.getSupportedExtensions;
      WebGL2RenderingContext.prototype.getSupportedExtensions = () => [];
      // Only bytes come back then.
      window.readPixels = WebGL2RenderingContext.prototype.readPixels;
      window.byteReads = 0;
      WebGL2RenderingContext.prototype.readPixels = function (...args) {
        window.byteReads += args[5] === this.UNSIGNED_BYTE;
        window.readPixels.apply(this, args);
      };
    });
    const other = await exportMesh(page, GLB);
    const reads = await page.run(() => {
      WebGL2RenderingContext.prototype.getSupportedExtensions = window.getExtensions;
      WebGL2RenderingContext.prototype.readPixels = window.readPixels;
      return window.byteReads;
    });
    assert(reads > 0, 'It still used floats');
    assert(bytes.equals(other.bytes), 'The meshes are different');
  },

  async 'the scene can change while it is exported'(page) {
    // Nobody knows how big custom shapes are, so this one takes several tries to find.
    const scene = [[['Noise', { amount: 0.1 }], ['Scale', { factor: 0.02 }]]];
    await openObjects(page, scene, { custom: [NOISE] });
    const { bytes } = await exportMesh(page, STL);
    await openObjects(page, scene, { custom: [NOISE] });
    await page.run(() => {
      window.meshFile = null;
      procsdf._procsdf_export_mesh(0, 0, 100);
    });
    await page.settle();
    await page.openFile('other.procsdf', JSON.stringify({ version: 3, camera: { origin: [0, 0, 90], distance: 90 }, nodes: [], materials: [{ id: 0, type: 'Diffuse', name: 'Matte' }] }));
    await page.waitFor('the mesh', async () => !(await page.status()).isMeshBusy);
    const other = await page.run(() => window.meshFile?.bytes.length);
    assert.equal(other, bytes.length);
  },

  async 'an export can be cancelled and says when there is nothing'(page) {
    await openObjects(page, [[['Sphere', { radius: 1 }]]]);
    await page.run(() => {
      window.meshFile = null;
      procsdf.downloadFile = () => {
        window.meshFile = true;
      };
      procsdf._procsdf_export_mesh(0, 2, 100);
    });
    assert((await page.status()).isMeshBusy);
    await page.settle();
    await page.run(() => procsdf._procsdf_cancel_mesh());
    await page.settle();
    assert(!(await page.status()).isMeshBusy);
    assert(!await page.run(() => window.meshFile), 'It saved a file');
    // And then another one works.
    await exportSolid(page, LOW);

    await openObjects(page, [[['Sphere', { radius: 1 }], ['Intersection', {}, ['Box', { size: [0.001, 0.001, 0.001] }]], ['Subtraction', {}, ['Sphere', { radius: 2 }]]]]);
    const { bytes, message, isError } = await exportMesh(page, STL);
    assert(!bytes && isError && message.includes('nothing to export'), message);
  },
};
