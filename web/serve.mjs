// Shows a built site on this computer: node web/serve.mjs [folder] [port]
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { extname, join, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

const TYPES = {
  '.css': 'text/css',
  '.html': 'text/html',
  '.jpg': 'image/jpeg',
  '.js': 'text/javascript',
  '.png': 'image/png',
  '.svg': 'image/svg+xml',
  '.wasm': 'application/wasm',
  '.woff2': 'font/woff2',
};

// Addresses that aren't found the next time, as on a server that doesn't have a new release yet. For the tests.
export const notThereYet = new Set();

export function serve(folder, port) {
  const root = resolve(folder);
  const server = createServer(async (request, response) => {
    const { pathname } = new URL(request.url, 'http://localhost');
    const file = join(root, decodeURIComponent(pathname.endsWith('/') ? `${pathname}index.html` : pathname));
    if (pathname.startsWith('/assets/')) {
      response.setHeader('Cache-Control', 'public, max-age=86400');
    }
    try {
      if (notThereYet.delete(pathname)) {
        throw new Error('not there yet');
      }
      if (!file.startsWith(root + sep)) {
        throw new Error('outside of the site');
      }
      const content = await readFile(file);
      response.setHeader('Content-Type', TYPES[extname(file)] ?? 'application/octet-stream');
      response.end(content);
    } catch {
      response.statusCode = 404;
      response.setHeader('Content-Type', 'text/html');
      response.end(await readFile(join(root, '404.html')).catch(() => ''));
    }
  });
  return new Promise(done => server.listen(port, '127.0.0.1', () => done(server)));
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const [folder = 'build-web/site', port = '8080'] = process.argv.slice(2);
  await serve(folder, Number(port));
  console.log(`http://localhost:${port}`);
}
