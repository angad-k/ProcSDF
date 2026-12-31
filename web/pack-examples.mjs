// Puts the projects in Assets/TestProcSDFFiles into the app, packed like the ones in links (see ShareLink.cpp). The app itself
// packs them, so build it first, and once more afterwards. The tests check that the examples are up to date.
//   node web/pack-examples.mjs [folder]   writes ProcSDF/Common/Examples.cpp
import { existsSync, writeFileSync } from 'node:fs';
import { serve } from './serve.mjs';
import { openPage, readProject } from './tests/page.mjs';

// The name that people see, and the name of the project, which is also the name of its picture in web/examples.
const EXAMPLES = [
  ['Blobs', 'blobs'],
  ['The stack', 'the_stack'],
  ['Endless city', 'endless_city'],
  ['Twisted tower', 'twisted_tower'],
  ['Folding city', 'folding_city'],
  ['Taj Mahal', 'taj_mahal'],
  ['Rubber duck', 'rubber_duck'],
  ['Donut', 'donut'],
  ['Logo', 'logo'],
  ['Abstract', 'abstract_architecture_working'],
  ['Lights', 'lights_exp'],
  ['Mandelbulb', 'mandelbulb'],
  ['Saturn', 'saturn'],
  ['Spiral box', 'spiral_box'],
  ['Checkerboard octahedron', 'test_checkbox_octahedron'],
  ['Glass octahedron', 'test_glass_octahedron'],
];

const root = new URL('../', import.meta.url);
const withoutPicture = EXAMPLES.filter(([, file]) => !existsSync(new URL(`web/examples/${file}.jpg`, root)));
if (withoutPicture.length) {
  console.error(`These have no picture in web/examples: ${withoutPicture.map(([, file]) => file).join(', ')}`);
  process.exit(1);
}

const server = await serve(process.argv[2] ?? 'build-web/site', 0);
const page = await openPage(`http://127.0.0.1:${server.address().port}/`, { flags: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
const lines = [];
try {
  await page.open();
  for (const [name, file] of EXAMPLES) {
    await page.openFile(`${file}.procsdf`, readProject(file));
    const { notification } = await page.status();
    if (notification) {
      throw new Error(`${file}: ${notification}`);
    }
    const packed = await page.pack();
    lines.push(`\t\t{ "${name}", "${file}", "${packed}" },`);
    console.log(`${name}: ${packed.length} characters`);
  }
} finally {
  await page.close();
  server.close();
}
writeFileSync(new URL('ProcSDF/Common/Examples.cpp', root), `#include "Common/Examples.h"

// Made by web/pack-examples.mjs from the projects in Assets/TestProcSDFFiles.
const std::vector<Example>& getExamples()
{
\tstatic const std::vector<Example> s_examples = {
${lines.join('\n')}
\t};
\treturn s_examples;
}
`);
