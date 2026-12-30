// Opens a built site in Chrome and checks that it works:
//   node web/smoke-test.mjs [folder] [--only=scenes] [--part=1/4] [Chrome flags]
// Every file in web/tests has the tests for one topic. Topics run at the same time, each in a browser of its own.
// Build machines have no graphics card, so without flags Chrome draws on the processor.
import assert from 'node:assert/strict';
import { readdirSync } from 'node:fs';
import { openPage } from './tests/page.mjs';
import { serve } from './serve.mjs';

const BROWSERS_AT_ONCE = 3;

const folder = process.argv.slice(2).find(argument => !argument.startsWith('--')) ?? 'build-web/site';
const options = process.argv.slice(2).filter(argument => argument.startsWith('--'));
const wanted = options.filter(option => option.startsWith('--only=')).map(option => option.slice('--only='.length));
// Several machines can share the work. All parts together have every topic exactly once.
const [part, parts] = (options.find(option => option.startsWith('--part='))?.slice('--part='.length) ?? '1/1').split('/').map(Number);
assert(part >= 1 && part <= parts, 'Parts are written like 1/4.');
const flags = options.filter(option => !option.startsWith('--only=') && !option.startsWith('--part='));
const topics = readdirSync(new URL('tests/', import.meta.url))
  .map(file => file.replace('.mjs', ''))
  .filter(topic => topic !== 'page' && (!wanted.length || wanted.includes(topic)))
  .sort()
  .filter((_, i) => i % parts === part - 1);
assert(topics.length, 'There are no such tests.');

const server = await serve(folder, 0);
const site = `http://127.0.0.1:${server.address().port}/`;
let hasFailed = false;

async function testTopic(topic) {
  const { default: tests } = await import(`./tests/${topic}.mjs`);
  const page = await openPage(site, { flags: flags.length ? flags : ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  try {
    await page.open();
    for (const [name, test] of Object.entries(tests)) {
      const start = Date.now();
      try {
        await test(page);
        assert.deepEqual(page.problems, [], 'The browser reported problems');
        console.log(`ok      ${topic}: ${name} (${((Date.now() - start) / 1000).toFixed(1)} s)`);
      } catch (error) {
        hasFailed = true;
        console.log(`FAILED  ${topic}: ${name}\n${error.message}`);
        // The next tests may depend on what this one left behind.
        break;
      }
    }
  } catch (error) {
    hasFailed = true;
    console.log(`FAILED  ${topic} didn't start\n${error.message}`);
  } finally {
    await page.close();
  }
}

// In case a browser stops answering.
setTimeout(() => {
  console.error('This took too long.');
  process.exit(1);
}, 10 * 60 * 1000).unref();

const waiting = [...topics];
await Promise.all(Array.from({ length: BROWSERS_AT_ONCE }, async () => {
  while (waiting.length) {
    await testTopic(waiting.shift());
  }
}));
server.close();
process.exit(hasFailed ? 1 : 0);
