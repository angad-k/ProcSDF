// Puts the site together: node web/build-site.mjs <folder with procsdf.js and procsdf.wasm> <output folder>
// Everything but the pages goes into a folder that is named after its content. Browsers can keep that forever,
// and never mix files of two versions.
import { createHash } from 'node:crypto';
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { basename, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const [buildFolder, outputFolder] = process.argv.slice(2);
const webFolder = dirname(fileURLToPath(import.meta.url));

const assets = [
  join(buildFolder, 'procsdf.js'),
  join(buildFolder, 'procsdf.wasm'),
  join(webFolder, 'app.js'),
  join(webFolder, 'video.js'),
  join(webFolder, 'style.css'),
  join(webFolder, 'logo.svg'),
  join(webFolder, 'fonts/nunito-regular.woff2'),
  join(webFolder, 'fonts/nunito-bold.woff2'),
  join(webFolder, 'fonts/OFL.txt'),
];
const hash = createHash('sha256');
for (const file of assets) {
  hash.update(basename(file)).update(readFileSync(file));
}
const assetFolder = `assets/${hash.digest('hex').slice(0, 12)}`;

rmSync(outputFolder, { recursive: true, force: true });
mkdirSync(join(outputFolder, assetFolder), { recursive: true });
for (const file of assets) {
  cpSync(file, join(outputFolder, assetFolder, basename(file)));
}

// Previews of links need the full address of the picture.
const deployment = readFileSync(join(dirname(webFolder), 'wrangler.jsonc'), 'utf8');
const domain = deployment.match(/"pattern": "([^"]+)"/)[1];
for (const page of ['index.html', '404.html']) {
  const html = readFileSync(join(webFolder, page), 'utf8')
    .replaceAll('{{assets}}', `/${assetFolder}`)
    .replaceAll('{{site}}', `https://${domain}`);
  writeFileSync(join(outputFolder, page), html);
}
for (const file of ['_headers', 'icon.png', 'preview.jpg']) {
  cpSync(join(webFolder, file), join(outputFolder, file));
}
