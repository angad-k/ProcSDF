// What the shader says about distances. When one is too long, rays go through the surface.
import assert from 'node:assert/strict';

// Asks for the distances at the same random places in every scene, and whether that much room is really there.
const MAIN = `
uniform float u_test_size;
vec3 roll(inout uint seed)
{
    uvec3 result;
    for(int i = 0; i < 3; i++)
    {
        seed = seed*747796405u + 2891336453u;
        result[i] = ((seed >> ((seed >> 28u) + 4u)) ^ seed)*277803737u;
    }
    return vec3(result >> 8u)/16777216.0;
}
void main()
{
    uint seed = uint(gl_FragCoord.x) + 4096u*uint(gl_FragCoord.y);
    roll(seed);
    vec3 position = (roll(seed) - 0.5)*u_test_size;
    float dist = get_closest_object_info(position).closest_distance;
    float overlap = 0.0;
    for(int i = min(u_sample, 0); i < 30; i++)
    {
        vec3 direction = normalize(roll(seed) - 0.5);
        float there = get_closest_object_info(position + 0.995*abs(dist)*direction).closest_distance;
        overlap = max(overlap, dist < 0.0 ? there : -there);
        // A distance that is only for one direction can be longer, but nothing may be on the way.
        ray_direction = direction;
        float way = min(get_closest_object_info(position).closest_distance, 2.0*u_test_size);
        ray_direction = vec3(0.0);
        there = get_closest_object_info(position + roll(seed).x*0.999*way*direction).closest_distance;
        overlap = max(overlap, dist < 0.0 ? 0.0 : -there);
    }
    FragColor = vec4(dist, overlap, 0.0, 1.0);
}`;

// Remembers the program that draws the scene, because that has all the numbers that it needs.
const watchPrograms = page => page.run(() => {
  const { shaderSource, attachShader, useProgram } = WebGL2RenderingContext.prototype;
  const shaders = new Map(), programs = new Map();
  Object.assign(WebGL2RenderingContext.prototype, {
    shaderSource(shader, source) {
      shaders.set(shader, source);
      shaderSource.call(this, shader, source);
    },
    attachShader(program, shader) {
      if (shaders.get(shader).includes('get_closest_object_info(')) {
        programs.set(program, shaders.get(shader));
      }
      attachShader.call(this, program, shader);
    },
    useProgram(program) {
      if (programs.has(program)) {
        window.sceneProgram = { gl: this, program, source: programs.get(program) };
      }
      useProgram.call(this, program);
    },
  });
});

const measure = (page, size) => page.run((main, size) => {
  const { gl: app, program: appProgram, source } = window.sceneProgram;
  const gl = new OffscreenCanvas(64, 64).getContext('webgl2');
  gl.getExtension('EXT_color_buffer_float');
  const program = gl.createProgram();
  const corners = '#version 300 es\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }';
  for (const [type, text] of [[gl.VERTEX_SHADER, corners], [gl.FRAGMENT_SHADER, source.replace('void main()', 'void draw_picture()') + main]]) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, text);
    gl.compileShader(shader);
    gl.attachShader(program, shader);
  }
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program, gl.LINK_STATUS)) {
    throw new Error(gl.getAttachedShaders(program).map(shader => gl.getShaderInfoLog(shader)).join(''));
  }
  gl.useProgram(program);
  const setters = { [gl.FLOAT]: '1f', [gl.FLOAT_VEC2]: '2fv', [gl.FLOAT_VEC3]: '3fv', [gl.INT]: '1i' };
  for (let i = 0; i < gl.getProgramParameter(program, gl.ACTIVE_UNIFORMS); i++) {
    const { name, type } = gl.getActiveUniform(program, i);
    const value = name === 'u_test_size' ? size : app.getUniform(appProgram, app.getUniformLocation(appProgram, name));
    gl[`uniform${setters[type]}`](gl.getUniformLocation(program, name), value);
  }
  gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
  gl.bindFramebuffer(gl.FRAMEBUFFER, gl.createFramebuffer());
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA32F, 64, 64);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, gl.getParameter(gl.TEXTURE_BINDING_2D), 0);
  gl.drawArrays(gl.TRIANGLES, 0, 3);
  const pixels = new Float32Array(64 * 64 * 4);
  gl.readPixels(0, 0, 64, 64, gl.RGBA, gl.FLOAT, pixels);
  gl.getExtension('WEBGL_lose_context').loseContext();
  const every = offset => Array.from({ length: 64 * 64 }, (_, i) => pixels[i * 4 + offset]);
  return { distances: every(0), overlaps: every(1) };
}, MAIN, size);

// Every step is [type, values], and what it makes goes into the next one. One of them can be a list with a shape of its
// own as the third thing, for the second input.
async function openSteps(page, steps) {
  const nodes = [];
  const add = node => nodes.push({ id: nodes.length, at: [200 * nodes.length, 0], ...node }) - 1;
  let last = null;
  for (const [type, values, other] of steps) {
    const inputs = last === null ? [] : [last];
    if (other) {
      inputs.push(add({ type: other[0], values: other[1] }));
    }
    last = add({ type, values, inputs });
  }
  add({ type: 'Object node', inputs: [last], material: 0 });
  await page.openFile('steps.procsdf', JSON.stringify({
    version: 3, camera: { origin: [0, 0, 12], yaw: 0, pitch: 0, distance: 12 }, nodes, materials: [{ id: 0, type: 'Diffuse', name: 'Matte' }],
  }));
  await page.waitForPicture();
}

// The distances to shapes that are put together one by one. Each of them has steps like above.
async function measureTogether(page, ...shapes) {
  const nodes = [];
  const add = (type, inputs, values) => nodes.push({ id: nodes.length, at: [0, 0], type, inputs, values }) - 1;
  const ends = shapes.map(steps => steps.reduce((last, [type, values]) => add(type, last === null ? [] : [last], values), null));
  nodes.push({ id: 1000, at: [0, 0], type: 'Object node', material: 0, inputs: [ends.reduce((all, end) => add('Union', [all, end]))] });
  await page.openFile('together.procsdf', JSON.stringify({ version: 3, camera: { origin: [0, 0, 12] }, nodes, materials: [{ id: 0, type: 'Diffuse', name: 'Matte' }] }));
  await page.waitForPicture();
  return (await measure(page, 12)).distances;
}

// Half a turn and a scale of -1 make a mirror image.
const flip = steps => [...steps, ['Rotation_X', { angle: 180 }], ['Scale', { factor: -1 }]];

const compare = (distances, right) => distances.forEach((distance, i) => assert(Math.abs(distance - right[i]) < 0.0001, `${distance} should be ${right[i]}`));

const BAR = ['Box', { size: [3, 0.6, 1] }];
const SCENES = {
  'a twisted box': [['Box', { size: [1, 4, 1.5] }], ['Twist', { angle: 90 }]],
  'a tight twist next to its axis': [['BoxFrame', {}], ['Translation', { offset: [1.5, 0, 0] }], ['Twist', { angle: -300 }]],
  'a bent box': [['Box', {}], ['Bend', {}]],
  'a bent bar': [BAR, ['Bend', { angle: 120 }]],
  'a ring': [BAR, ['Bend', { angle: 360, length: 3 }]],
  'ends that cross each other': [['Cylinder', { start: [-3, 0, 0], end: [2, 0, 0], radius: 0.3 }], ['Bend', { angle: -290, length: 2.5 }]],
  'a bend that is too tight for its shape': [['Torus', { radius: 1, tube: 0.6 }], ['Translation', { offset: [-1.3, -0.7, 0] }], ['Bend', { angle: -315, length: 3 }]],
  'copies that overlap': [['Cone', {}], ['Translation', { offset: [0.7, 0.4, 0] }], ['Repeat', { spacing: [1.1, 0, 2.5], copies: 4 }]],
  'an endless grid': [['Capsule', {}], ['Rotation_Z', { angle: 40 }], ['Repeat', { spacing: [1.8, 2.5, 2.1], endless: 1 }]],
  'copies with gaps': [['Box', {}], ['Repeat', { spacing: [1.5, 0, 1.5], endless: 1, gaps: 0.7 }]],
  'copies that are all different': [['Box', { size: [1, 1.6, 0.4] }], ['Repeat', { spacing: [2, 2.6, 2], endless: 1, gaps: 0.4, shuffle: [0.5, 0.4, 0.8], turn: 180, seed: 5 }]],
  'a few different copies in a row': [['Cylinder', {}], ['Repeat', { spacing: [0, 0, 1.6], copies: 4, shuffle: [1, 0.5, 0.3], gaps: 0.3, seed: 3 }], ['Translation', { offset: [1, 0.5, 0] }]],
  'different copies on something bent': [['Box', { size: [0.5, 1, 0.5] }], ['Repeat', { spacing: [1, 0, 1], copies: 5, shuffle: [0.2, 0.5, 0.2], gaps: 0.2 }], ['Bend', { angle: 200, length: 6 }]],
  'eight mirror images': [['Cylinder', { start: [0, 0, 0], end: [1.5, 1, 0.5], radius: 0.3 }], ['Mirror', { x: 1, y: 1, z: 1, distance: 0.2 }]],
  'a mirror that goes through its shape': [['Box', { size: [2, 1, 1] }], ['Rotation_Y', { angle: 30 }], ['Mirror', { distance: -0.4 }]],
  'everything after the other': [BAR, ['Twist', { angle: 60 }], ['Repeat', { spacing: [0, 0, 1.4], copies: 2 }], ['Bend', { angle: 90 }], ['Mirror', { x: 0, y: 1, distance: 1 }], ['Scale', { factor: -0.8 }]],
  'melting copies': [['Sphere', { radius: 0.8 }], ['Repeat', { spacing: [2, 0, 2] }], ['Union', { blend: 0.8 }, ['Box', { size: [5, 0.6, 5] }]], ['Subtraction', { blend: 0.5 }, ['Torus', { radius: 2, tube: 0.5 }]], ['Onion', { thickness: 0.2 }]],
};

// The picture doesn't matter here, so it can be small.
const SIZE = [320, 320];

export default {
  async 'rays never step through a surface'(page) {
    await page.resize(...SIZE);
    await watchPrograms(page);
    for (const [name, steps] of Object.entries(SCENES)) {
      await openSteps(page, steps);
      const { distances, overlaps } = await measure(page, 9);
      assert(distances.some(distance => distance < 0) && distances.some(distance => distance > 0.5), `There is nothing of ${name}`);
      const worst = Math.max(...overlaps);
      assert(worst < 0.002, `${name}: a distance is ${worst} too long`);
    }
  },

  async 'copies are like shapes that were put there by hand'(page) {
    await page.resize(...SIZE);
    const shape = [['Cone', {}], ['Rotation_X', { angle: 50 }], ['Translation', { offset: [0.6, -0.3, 0.2] }]];
    // Sometimes the closest copy is enough, sometimes one of its neighbors can be closer, and sometimes many can.
    for (const [spacing, copies] of [[[1.7, 0, 2.2], 2], [[2, 0, 0], 4], [[0, 0.5, 0], 5]]) {
      await openSteps(page, [...shape, ['Repeat', { spacing, copies }]]);
      const { distances } = await measure(page, 12);
      const row = way => (way ? Array.from({ length: copies }, (_, i) => (i - (copies - 1) / 2) * way) : [0]);
      const places = row(spacing[0]).flatMap(x => row(spacing[1]).flatMap(y => row(spacing[2]).map(z => [x, y, z])));
      compare(distances, await measureTogether(page, ...places.map(offset => [...shape, ['Translation', { offset }]])));
    }
    for (const distance of [0.5, 3, -2]) {
      await openSteps(page, [...shape, ['Mirror', { distance }]]);
      const { distances } = await measure(page, 12);
      const image = [...shape, ['Translation', { offset: [distance, 0, 0] }]];
      compare(distances, await measureTogether(page, image, flip(image)));
    }
  },

  async 'chance leaves out copies, and always the same ones'(page) {
    await page.resize(...SIZE);
    await watchPrograms(page);
    const getShare = async values => {
      await openSteps(page, [['Box', { size: [1, 1, 1] }], ['Repeat', { spacing: [1, 1, 1], endless: 1, ...values }]]);
      const { distances } = await measure(page, 60);
      return { distances, share: distances.filter(distance => distance < 0).length / distances.length };
    };
    assert((await getShare({ gaps: 0 })).share > 0.98);
    const some = await getShare({ gaps: 0.3, seed: 7 });
    assert(Math.abs(some.share - 0.7) < 0.05, `${some.share} of the copies are left instead of 0.7`);
    assert.deepEqual((await getShare({ gaps: 0.3, seed: 7 })).distances, some.distances);
    assert.notDeepEqual((await getShare({ gaps: 0.3, seed: 8 })).distances, some.distances);
    assert.equal((await getShare({ gaps: 1 })).share, 0);
  },

  // The shader leaves out big groups of shapes that are too far away to matter.
  async 'big scenes have the same distances as their parts'(page) {
    await page.resize(...SIZE);
    const measureNodes = async build => {
      const nodes = [];
      build((type, inputs, values) => nodes.push({ id: nodes.length, at: [0, 0], type, inputs, values, ...(type === 'Object node' ? { material: 0 } : {}) }) - 1);
      await page.openFile('big.procsdf', JSON.stringify({ version: 3, camera: { origin: [0, 0, 12] }, nodes, materials: [{ id: 0, type: 'Diffuse', name: 'Matte' }] }));
      await page.waitForPicture();
      const usesBoxes = await page.run(() => /_box_\d/.test(window.sceneProgram.source));
      return { ...await measure(page, 12), usesBoxes };
    };
    const makeGroup = (add, side) => Array.from({ length: 32 }, (_, i) =>
      add('Translation', [add(i % 2 ? 'Sphere' : 'Box', [], {})], { offset: [side * (2 + i % 4), 1.3 * Math.floor(i / 4) - 4.5, Math.sin(i) * 2] }));
    const join = (add, shapes) => shapes.reduce((all, shape) => add('Union', [all, shape], {}));

    await watchPrograms(page);
    const apart = [];
    for (const side of [-1, 1]) {
      const { distances, usesBoxes } = await measureNodes(add => makeGroup(add, side).forEach(shape => add('Object node', [shape])));
      assert(!usesBoxes);
      apart.push(distances);
    }
    const [left, right] = apart;
    for (const [type, blend, getDistance] of [
      ['Union', 0, (a, b) => Math.min(a, b)],
      ['Union', 1.5, (a, b) => Math.min(a, b) - Math.max(1.5 - Math.abs(a - b), 0) ** 2 / 6],
      ['Subtraction', 0, (a, b) => Math.max(a, -b)],
      ['Subtraction', 1.5, (a, b) => Math.max(a, -b) + Math.max(1.5 - Math.abs(a + b), 0) ** 2 / 6],
    ]) {
      const { distances, usesBoxes } = await measureNodes(add => add('Object node', [add(type, [join(add, makeGroup(add, -1)), join(add, makeGroup(add, 1))], { blend })]));
      assert(usesBoxes, 'The scene is too small for this test');
      compare(distances, left.map((distance, i) => getDistance(distance, right[i])));
    }
  },

  // The shader does no more than what a scene needs, and that can change without a new node or wire.
  async 'a shape can move through its mirror'(page) {
    const shape = [['Box', {}], ['Rotation_Y', { angle: 30 }]];
    const measureImages = distance => {
      const image = [...shape, ['Translation', { offset: [distance, 0, 0] }]];
      return measureTogether(page, image, flip(image));
    };
    // This needs the editor.
    await page.resize(1200, 800);
    await openSteps(page, [...shape, ['Mirror', { distance: 3 }]]);
    await page.click('node 2');
    const number = await page.findArea('Distance');
    await page.click([number.x + number.width * 0.85, number.y + number.height / 2]);
    await page.type('0.3');
    await page.press('Enter');
    await page.waitForPicture();
    const typed = await measure(page, 12);
    compare(typed.distances, await measureImages(0.3));

    await openSteps(page, [...shape, ['Mirror', { distance: { value: 3, motion: 'swing', from: 3, to: 0 } }]]);
    await page.click('Pause');
    const slider = await page.findArea('Moment');
    await page.click([slider.x + slider.width * 0.45, slider.y + slider.height / 2]);
    await page.waitForPicture();
    const moving = await measure(page, 12);
    const { moment } = await page.status();
    compare(moving.distances, await measureImages(1.5 + 1.5 * Math.cos(moment * 2 * Math.PI)));
  },
};
