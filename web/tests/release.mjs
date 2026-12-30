import assert from 'node:assert/strict';
import { notThereYet } from '../serve.mjs';

// Makes the browser remember that these files aren't there, and opens the page again.
async function openWithout(page, names) {
  const files = await page.run(names => names.map(name => document.querySelector(`[href$="/${name}"], [src$="/${name}"]`).getAttribute(name === 'app.js' ? 'src' : 'href')), names);
  for (const file of files) {
    notThereYet.add(file);
  }
  const answers = await page.run(files => Promise.all(files.map(async file => (await fetch(file, { cache: 'reload' })).status)), files);
  assert.deepEqual(answers, files.map(() => 404));
  assert.deepEqual(await page.run(files => Promise.all(files.map(async file => (await fetch(file)).status)), files), answers, 'The browser should remember it');
  await page.run(() => {
    window.isOld = true;
    setTimeout(() => location.reload());
  });
  // The page can go away in the middle of a question.
  await page.waitFor('the first picture', () => page.run(() => !window.isOld && Boolean(window.procsdf) && document.getElementById('cover').hidden).catch(() => false));
  // The app says in the console why it couldn't start the first time.
  page.problems.length = 0;
  assert.equal(await page.run(() => getComputedStyle(document.getElementById('stage')).display !== 'inline' && document.styleSheets.length > 0), true);
}

export default {
  'recovers when the app was missing': page => openWithout(page, ['procsdf.wasm']),
  'recovers when scripts and styles were missing': page => openWithout(page, ['app.js', 'procsdf.js', 'video.js', 'style.css']),
};
