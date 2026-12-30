import assert from 'node:assert/strict';

// Runs a function with the window of the app that is inside the page.
const runInside = (page, code) => page.run(`() => (${code})(document.querySelector('iframe').contentWindow)`);

export default {
  async 'another page can show the picture alone'(page) {
    await page.run(() => {
      localStorage.setItem('scene', 'mine');
      const frame = document.createElement('iframe');
      frame.src = '/';
      frame.style = 'position: fixed; inset: 0 auto auto 0; z-index: 9; width: 900px; height: 500px; border: 0';
      document.body.append(frame);
    });
    await page.waitFor('the picture', () => runInside(page, w => Boolean(w.procsdf) && w.document.getElementById('cover').hidden));
    const shown = await runInside(page, w => ['#canvas', '#viewer-play', '#viewer-share', 'footer', 'h1'].filter(name => w.document.querySelector(name).getClientRects().length));
    assert.deepEqual(shown, ['#canvas', '#viewer-play']);
    assert.deepEqual(await runInside(page, w => ['width', 'height'].map(side => w.document.getElementById('canvas').getBoundingClientRect()[side])), [900, 500]);
    assert.equal(await runInside(page, w => w.getComputedStyle(w.document.getElementById('stage')).borderRadius), '0px');
  },

  async 'it leaves the saved scene alone'(page) {
    const before = await page.run(() => JSON.stringify(localStorage));
    await runInside(page, w => {
      w.procsdf._procsdf_surprise();
    });
    await page.sleep(1000);
    await runInside(page, w => {
      w.procsdf._procsdf_autosave();
    });
    assert.equal(await page.run(() => JSON.stringify(localStorage)), before);
  },

  async 'the wheel zooms without scrolling the page around it'(page) {
    const isKept = await runInside(page, w => {
      const event = new w.WheelEvent('wheel', { deltaY: 100, cancelable: true, bubbles: true });
      w.document.getElementById('gestures').dispatchEvent(event);
      return event.defaultPrevented;
    });
    assert.equal(isKept, true);
  },
};
