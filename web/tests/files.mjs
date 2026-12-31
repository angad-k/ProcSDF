import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { readProject } from './page.mjs';

const allNodes = readProject('all_nodes');

// Links that people may have. They have to open forever, so never change these: if one of them doesn't work anymore, the
// change to ShareLink was wrong.
const OLD_LINKS = [
  ['lights_exp', '1eNqdVMuu2jAQ_ZXK6wF5xnkvW3QrJNS7AHUTZeELBtKGOAqOqvaKf6_GPEQCiwgvPNFk5vjMGXs-xUE705a6Whrnynp3FNmnkLytbWVbkeUIEmQBt8DV38aITMzK7bY7GnECgc_Cy7rp3FtltRNZ_iR_Ue72jrOv_vmMAwGLE4jabsz3Vjf7B1Y9WCrOoT_0gSGXzd60RoCwnWs6N58tmQ_j0S11PjuKLFf9xLey1tUXdjChYBAcFn2SQope9vvHL7N25_T-2RGfHfdpK5HlufQiXVU6H5P0Oa1aXR8r7UpbD1BTRsVHNcJgjBxeD6QnpGKCCYYQxQNiqMYyw8CDhw_U5DQOx5DzguEzxRQgTOSU5HlRmkhSRMGQ62gV0ctIctBswmG3cWy3iTyiGiIGL98fCj1i9NLFp9gnJ0_FnCiY4EA7SsdqpyRDKxy-Knq5UqWuz_4yBggCiAElIAGGgDGQBFJAEVACCi9UF2X9myuKQBWQE51N6I1S3iAkBeQphPyNgN4XADc6xxS4PTlGwDcnpxhYhVxJUFQwpdbUG9Pej6GzZ2Y-ut23y8y7Dj0eXxfLg6yA--CfuuoMy7TV1dHAw36LvgVSCKEE5ialV_yPbavNPZe1PphWv7flrqz5Tk9DfiRR6leSyDiVMXLlYmvXulqYeuf2IkMQe9uW_2z91TpnD9c65GV2X36ubNP_czr9B-Ke6hw'],
  ['lights_exp', '2Jf_xqRSEmZGaeW8cAweWcHBgQ3uFqFK34Sr25-mjqQStHoyXdYboh_M0IhcBVSDEkzxK3WkOMXxpv__s1KUnuM84BwcY6Q'],
  ['mandelbulb', '2L1VZqxAXVKRTMELLDCK7477Yibh2XQAnx24NY7immWXSTZi6oENn769gjid7M_PctC8GBxfsocBybzUBeTYnIjgRbCGtjXSl1jYEQfo437r2HWPYMtdzRt8nnpAYqSOebjmWmEdh-iFsAr1bobqW8NipbnRfxRIZWzbg7e8LZmH0qLDe376dr9ShBtcsrlybj4WrafOyZEppO5s6_td1ZyU2CpnPLaOOM0UshedFsO08gHJQki7dSAgMQ6fE4hUHBfFhUvbQ6NqYgsWwitT2s6vKxalozBFk9yicCc3NyIqN-GtluMc3mKpSa5ibddJEAJhcIPAfPY12xyiM1F8Owbg2F2GYSmWS6Kg3DXiEDo-9hHiVOG3-GYspZ0QFnZfO7VTrM5siR-jkietlbw'],
];

// Returns what the app does: 0 for a broken link, 1 if it is open.
const openLink = (page, packed) => page.run(packed => {
  const pointer = procsdf.stringToNewUTF8(packed);
  const result = procsdf._procsdf_open_link(pointer, 1);
  procsdf._free(pointer);
  return result;
}, packed);

export default {
  async 'an old project opens and saves'(page) {
    await page.openFile('all_nodes.procsdf', allNodes);
    await page.waitForPicture();
    const saved = await page.save();
    // This file is from version 2, which had a final node.
    assert.equal(JSON.parse(saved).nodes.length, JSON.parse(allNodes).nodeGraphSettings.nodeID.length - 1);
    await page.openFile('again.procsdf', saved);
    assert.equal(await page.save(), saved);
  },

  async 'a link brings the scene back'(page) {
    const saved = await page.save();
    await page.open(`#s=${await page.pack()}`);
    assert.equal(await page.save(), saved);
  },

  async 'old links still open'(page) {
    for (const [name, link] of OLD_LINKS) {
      await page.openFile(`${name}.procsdf`, readProject(name));
      const expected = await page.save();
      await page.openFile('all_nodes.procsdf', allNodes);
      assert.equal(await openLink(page, link), 1);
      assert.equal(await page.save(), expected);
    }
  },

  async 'the examples are up to date and have short links'(page) {
    const source = readFileSync(new URL('../../ProcSDF/Common/Examples.cpp', import.meta.url), 'utf8');
    const files = [...source.matchAll(/\{ ".*?", "(.*?)", ".*?" \}/g)].map(match => match[1]);
    assert.equal(files.length, await page.run(() => procsdf._procsdf_example_count()));
    for (const [i, file] of files.entries()) {
      await page.openFile(`${file}.procsdf`, readProject(file));
      const expected = await page.save(), packed = await page.pack();
      assert(packed.length < 750, `The link of ${file} has ${packed.length} characters`);
      assert.equal(await page.run(i => procsdf._procsdf_open_example(i), i), 1);
      assert.equal(await page.save(), expected, `${file} has changed. Run: node web/pack-examples.mjs`);
    }
  },

  async 'a link keeps everything exactly'(page) {
    const project = JSON.parse(readFileSync(new URL('../../Assets/TestProcSDFFiles/blobs.procsdf', import.meta.url), 'utf8'));
    const names = ['Стекло', '金属の床', 'लाल लकड़ी', '🌊 "sea" \\ {}', 'line\nbreak\ttab', ''];
    project.materials.forEach((material, i) => { material.name = names[i % names.length]; });
    const numbers = [0.1, 1 / 3, -1234567, 1e-7, 1e9, -0.000012345, 16777216, 0.9999999, 185 / 255, 1.5e-30];
    let next = 0;
    const getNumber = () => numbers[next++ % numbers.length];
    for (const [i, node] of project.nodes.entries()) {
      node.at = [i * 137 % 911 - 300, i * i * 31 % 703];
      for (const [key, value] of Object.entries(node.values ?? {})) {
        const moving = { value: getNumber(), motion: ['swing', 'spin', 'bounce', 'drift', 'pulse'][i % 5], from: getNumber(), to: getNumber(), repeats: 1 + i % 4, offset: i / 97 };
        node.values[key] = Array.isArray(value) ? [moving, getNumber(), getNumber()] : i % 2 ? moving : getNumber();
      }
    }
    // Wires to nodes that come later, and IDs that don't count up.
    project.nodes.reverse();
    const code = '// type primitive\n// name Größe\n// float_params täglich\nfloat Test(vec3 p, float s) { return length(p) - s; } // 測試 \\ "quotes"\n';
    project.customNodes = [code.replace('Größe', 'Test').replace('täglich', 's')];
    project.nodes.push({ id: 900, type: 'Test', custom: true, at: [0, 0], values: { s: 0.25 } });
    await page.openFile('strange.procsdf', JSON.stringify(project));
    const saved = await page.save(), packed = await page.pack();
    assert.equal((await page.status()).notification, '');
    assert(saved.includes('"motion" : "pulse"') && packed.startsWith('2'));
    await page.openFile('all_nodes.procsdf', allNodes);
    assert.equal(await openLink(page, packed), 1);
    assert.equal(await page.save(), saved);
  },

  async 'damaged links do no harm'(page) {
    await page.openFile('all_nodes.procsdf', allNodes);
    const packed = await page.pack(), before = await page.save();
    const { opened, slowest } = await page.run(packed => {
      const characters = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';
      let opened = 0, slowest = 0;
      for (let i = 0; i < 300; i++) {
        const spot = 1 + i * 7919 % (packed.length - 1);
        const other = characters[(characters.indexOf(packed[spot]) + 1 + i % 63) % 64];
        const link = [packed.slice(0, spot), packed.slice(0, spot) + other + packed.slice(spot + 1), '2' + characters[i % 64].repeat(1 + i * 997 % 100000), '1' + packed.slice(1), '3' + packed.slice(1), ' '][i % 6];
        const pointer = procsdf.stringToNewUTF8(link), start = performance.now();
        opened += procsdf._procsdf_open_link(pointer, 1);
        slowest = Math.max(slowest, performance.now() - start);
        procsdf._free(pointer);
      }
      return { opened, slowest };
    }, packed);
    assert.equal(opened, 0);
    assert(slowest < 5000, `One of them took ${slowest} ms`);
    assert.equal(await page.save(), before);
  },

  async 'a link asks before it runs code from someone else'(page) {
    const before = await page.save();
    await page.openFile('mandelbulb.procsdf', readProject('mandelbulb'));
    const packed = await page.pack();
    await page.openFile('before.procsdf', before);
    await page.run(packed => { location.hash = `#s=${packed}`; }, packed);
    await page.waitFor('the question', () => page.run(() => document.getElementById('consent').open));
    assert.equal(await page.save(), before);
    await page.run(() => document.getElementById('consent-yes').click());
    await page.waitFor('the scene', async () => (await page.save()).includes('Mandelbulb'));
    await page.waitForPicture();
  },

  async 'keys for a dialog do not reach the editor'(page) {
    await page.click('New');
    await page.click('node 0');
    await page.click('Share');
    await page.waitFor('the dialog', () => page.run(() => document.getElementById('share').open));
    const before = await page.save();
    // Some browsers don't say that the canvas has lost the focus.
    await page.run(() => document.getElementById('canvas').dispatchEvent(new FocusEvent('focus')));
    await page.press('Backspace');
    await page.press('Delete');
    await page.press('Control+d');
    assert.equal(await page.save(), before);
    await page.press('Escape');
    await page.waitFor('the dialog to close', () => page.run(() => !document.getElementById('share').open));
    // Escape would have taken the selection away.
    await page.findArea('Duplicate');
    await page.click('node 0');
    await page.press('Delete');
    assert.notEqual(await page.save(), before);
  },

  // Anyone can make a link, so whatever is in it, the worst that may happen is a message.
  async 'damaged projects do no harm'(page) {
    await page.openFile('all_nodes.procsdf', allNodes);
    for (const text of [allNodes, await page.save()]) {
      const count = await page.run(text => {
        const spots = [];
        const collect = value => {
          for (const key of Object.keys(value)) {
            spots.push([value, key]);
            if (value[key] && typeof value[key] === 'object') {
              collect(value[key]);
            }
          }
        };
        const project = JSON.parse(text);
        collect(project);
        const wrong = [null, -1, 1e300, 'x', [], {}];
        spots.forEach(([owner, key], i) => {
          const right = owner[key];
          owner[key] = wrong[i % wrong.length];
          const texts = ['damaged.procsdf', JSON.stringify(project)].map(text => procsdf.stringToNewUTF8(text));
          procsdf._procsdf_file_dropped(...texts);
          texts.forEach(text => procsdf._free(text));
          owner[key] = right;
        });
        return spots.length;
      }, text);
      assert(count > 500);
    }
    // It says what is wrong with each of them.
    page.problems = page.problems.filter(problem => !problem.includes("Couldn't open the project"));
    await page.openFile('all_nodes.procsdf', allNodes);
    await page.waitForPicture();
  },
};
