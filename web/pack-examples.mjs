// Puts the projects in Assets/TestProcSDFFiles into the app, packed like the ones in links (see ShareLink.cpp).
//   node web/pack-examples.mjs           writes ProcSDF/Common/Examples.cpp
//   node web/pack-examples.mjs --check   only checks that it is up to date
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { deflateSync, inflateSync } from 'node:zlib';

// The name that people see, and the name of the project, which is also the name of its picture in web/examples.
const EXAMPLES = [
  ['Blobs', 'blobs'],
  ['Rubber duck', 'rubber_duck'],
  ['Donut', 'donut'],
  ['Abstract', 'abstract_architecture_working'],
  ['Lights', 'lights_exp'],
  ['Mandelbulb', 'mandelbulb'],
  ['Saturn', 'saturn'],
  ['Spiral box', 'spiral_box'],
  ['Taj Mahal', 'TajMahal'],
  ['Checkerboard octahedron', 'test_checkbox_octahedron'],
  ['Glass octahedron', 'test_glass_octahedron'],
];

const root = new URL('../', import.meta.url);
const target = new URL('ProcSDF/Common/Examples.cpp', root);
const scenes = EXAMPLES.map(([name, file]) => {
  const text = readFileSync(new URL(`Assets/TestProcSDFFiles/${file}.procsdf`, root), 'utf8');
  return { name, file, json: JSON.stringify(JSON.parse(text)) };
});

const withoutPicture = scenes.filter(({ file }) => !existsSync(new URL(`web/examples/${file}.jpg`, root)));
if (withoutPicture.length) {
  console.error(`These have no picture in web/examples: ${withoutPicture.map(({ file }) => file).join(', ')}`);
  process.exit(1);
}

if (process.argv.includes('--check')) {
  // Not every version of zlib packs the same way, so compare what is inside.
  const packed = [...readFileSync(target, 'utf8').matchAll(/\{ "(.*?)", "(.*?)", "1([\w-]+)" \}/g)];
  const isCurrent = packed.length === scenes.length && scenes.every(({ name, file, json }, i) =>
    packed[i][1] === name && packed[i][2] === file && inflateSync(Buffer.from(packed[i][3], 'base64url')).toString() === json);
  if (!isCurrent) {
    console.error('Examples.cpp is out of date. Run: node web/pack-examples.mjs');
    process.exit(1);
  }
  console.log(`${scenes.length} examples are up to date.`);
} else {
  const lines = scenes.map(({ name, file, json }) =>
    `\t\t{ "${name}", "${file}", "1${deflateSync(json, { level: 9 }).toString('base64url')}" },`);
  writeFileSync(target, `#include "Common/Examples.h"

// Made by web/pack-examples.mjs from the projects in Assets/TestProcSDFFiles.
const std::vector<Example>& getExamples()
{
\tstatic const std::vector<Example> s_examples = {
${lines.join('\n')}
\t};
\treturn s_examples;
}
`);
  console.log(`Packed ${scenes.length} examples.`);
}
