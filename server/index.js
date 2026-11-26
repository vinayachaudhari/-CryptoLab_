// CryptoLab gateway. Serves web/, runs the C++ crypto server as an internal
// process and proxies /api/* to it. Chat data is stored in MongoDB Atlas.
const http = require('http');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');
const { createDb } = require('./db');

const ROOT = path.join(__dirname, '..');
const WEB = path.join(ROOT, 'web');
const TYPES = { '.html': 'text/html; charset=utf-8', '.css': 'text/css; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8', '.svg': 'image/svg+xml', '.png': 'image/png', '.ico': 'image/x-icon' };

function loadEnv() {   // tiny .env reader so no extra package is needed
  const f = path.join(ROOT, '.env');
  if (!fs.existsSync(f)) return;
  for (const line of fs.readFileSync(f, 'utf8').split(/\r?\n/)) {
    const m = line.match(/^\s*([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(.*?)\s*$/);
    if (m && !(m[1] in process.env)) process.env[m[1]] = m[2].replace(/^(['"])(.*)\1$/, '$2');
  }
}

function forward(upstreamPort, req, body) {
  return new Promise((resolve, reject) => {
    const r = http.request({ host: '127.0.0.1', port: upstreamPort, method: req.method, path: req.url,
      headers: { 'content-type': req.headers['content-type'] || 'application/x-www-form-urlencoded',
                 'content-length': Buffer.byteLength(body) } }, (res) => {
      const chunks = [];
      res.on('data', (c) => chunks.push(c));
      res.on('end', () => resolve({ status: res.statusCode, type: res.headers['content-type'], body: Buffer.concat(chunks) }));
    });
    r.on('error', reject);
    r.end(body);
  });
}

function readBody(req) {
  return new Promise((resolve) => {
    const chunks = [];
    req.on('data', (c) => chunks.push(c));
    req.on('end', () => resolve(Buffer.concat(chunks).toString()));
  });
}

// Builds the HTTP server. `db` and `upstreamPort` are injected so tests can fake them.
function createGateway({ db, upstreamPort, webDir = WEB }) {
  const json = (res, status, obj) => { res.writeHead(status, { 'content-type': 'application/json' }); res.end(JSON.stringify(obj)); };
  return http.createServer(async (req, res) => {
    try {
      const url = new URL(req.url, 'http://x');
      const p = url.pathname;
      if (p === '/healthz') return json(res, 200, { ok: true });
      if (p === '/api/db') {
        if (db.enabled) return json(res, 200, { ...(await db.dump()), source: 'mongodb' });
        const up = await forward(upstreamPort, { method: 'GET', url: '/api/db', headers: {} }, '');
        return json(res, 200, { ...JSON.parse(up.body.toString()), source: 'local-file', warning: db.warning });
      }
      if (p === '/api/db/clear') {
        await db.clear();
        const up = await forward(upstreamPort, { ...req, method: 'POST', url: '/api/db/clear' }, '');
        res.writeHead(up.status, { 'content-type': 'application/json' });
        return res.end(up.body);
      }
      if (p.startsWith('/api/')) {
        const body = await readBody(req);
        const up = await forward(upstreamPort, req, body);
        if (db.enabled && (p === '/api/chat/start' || p === '/api/chat/send') && up.status === 200) {
          const snap = await forward(upstreamPort, { method: 'GET', url: '/api/db', headers: {} }, '');
          await db.sync(JSON.parse(snap.body.toString()));
        }
        res.writeHead(up.status, { 'content-type': up.type || 'application/json' });
        return res.end(up.body);
      }
      const rel = p === '/' ? '/index.html' : p;
      const file = path.join(webDir, path.normalize(rel));
      if (!file.startsWith(webDir) || !fs.existsSync(file) || !fs.statSync(file).isFile()) {
        res.writeHead(404, { 'content-type': 'text/plain' });
        return res.end('Not found');
      }
      res.writeHead(200, { 'content-type': TYPES[path.extname(file)] || 'application/octet-stream' });
      fs.createReadStream(file).pipe(res);
    } catch (e) {
      json(res, 502, { error: 'gateway error: ' + e.message });
    }
  });
}

function findBinary() {
  const name = process.platform === 'win32' ? 'cryptolab_server.exe' : 'cryptolab_server';
  for (const c of [path.join(ROOT, name), path.join(ROOT, 'build', name)]) if (fs.existsSync(c)) return c;
  return null;
}

async function main() {
  loadEnv();
  const bin = findBinary();
  if (!bin) {
    console.error('C++ server not built yet. In VS Code run: Terminal > Run Task > "Build C++ core" (or ./build.sh / build.bat).');
    process.exit(1);
  }
  const upstreamPort = 8081;
  const child = spawn(bin, [String(upstreamPort), WEB], { cwd: ROOT, stdio: 'inherit' });
  child.on('exit', (code) => { console.error('C++ server exited (' + code + ')'); process.exit(1); });
  process.on('exit', () => child.kill());
  for (const s of ['SIGINT', 'SIGTERM']) process.on(s, () => process.exit(0));
  await new Promise((r) => setTimeout(r, 500));

  const db = await createDb(process.env.MONGODB_URI, process.env.MONGODB_DB, Date.now().toString(36));
  console.log(db.enabled ? 'MongoDB Atlas connected.' : 'WARNING: ' + db.warning);
  const port = Number(process.env.PORT) || 8080;
  createGateway({ db, upstreamPort }).listen(port, () => console.log(`CryptoLab running at http://localhost:${port}`));
}

if (require.main === module) main();
module.exports = { createGateway };
