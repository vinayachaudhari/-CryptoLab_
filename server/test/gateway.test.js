const test = require('node:test');
const assert = require('node:assert');
const http = require('http');
const { createDb } = require('../db');
const { createGateway } = require('../index');

function fakeCols() {
  const store = { users: new Map(), sessions: new Map(), messages: new Map() };
  const col = (t) => ({
    updateOne: async (f, u) => { store[t].set(f._id, { _id: f._id, ...u.$set }); },
    find: () => ({ toArray: async () => [...store[t].values()] }),
    deleteMany: async () => store[t].clear(),
  });
  return { users: col('users'), sessions: col('sessions'), messages: col('messages'), store };
}

function listen(server) { return new Promise((r) => server.listen(0, '127.0.0.1', () => r(server.address().port))); }
function get(port, p, method = 'GET') {
  return new Promise((resolve, reject) => {
    const r = http.request({ host: '127.0.0.1', port, path: p, method }, (res) => {
      let b = ''; res.on('data', (c) => b += c); res.on('end', () => resolve({ status: res.statusCode, body: b }));
    });
    r.on('error', reject); r.end();
  });
}

// stub for the C++ server
function stubUpstream(rows) {
  return http.createServer((req, res) => {
    res.setHeader('content-type', 'application/json');
    if (req.url.startsWith('/api/db/clear')) return res.end('{"ok":true}');
    if (req.url.startsWith('/api/db')) return res.end(JSON.stringify(rows));
    res.end('{"echo":"' + req.url + '"}');
  });
}

const ROWS = { users: [{ id: 1, name: 'Alice' }], sessions: [{ id: 1, p: '23' }], messages: [{ id: 1, ciphertext: 'ab' }] };

test('disabled db has a warning and falls back to upstream rows', async () => {
  const up = stubUpstream(ROWS); const upPort = await listen(up);
  const db = await createDb('', '', 'r1');
  assert.equal(db.enabled, false); assert.ok(db.warning);
  const gw = createGateway({ db, upstreamPort: upPort }); const gwPort = await listen(gw);
  const r = JSON.parse((await get(gwPort, '/api/db')).body);
  assert.equal(r.source, 'local-file'); assert.ok(r.warning); assert.equal(r.users[0].name, 'Alice');
  gw.close(); up.close();
});

test('chat calls sync to the db once, no duplicates, run-prefixed _id', async () => {
  const up = stubUpstream(ROWS); const upPort = await listen(up);
  const cols = fakeCols();
  const db = await createDb('', '', 'run1', cols);
  const gw = createGateway({ db, upstreamPort: upPort }); const gwPort = await listen(gw);
  await get(gwPort, '/api/chat/start?p=23', 'POST');
  await get(gwPort, '/api/chat/send?x=1', 'POST');
  assert.equal(cols.store.messages.size, 1);
  assert.ok(cols.store.messages.has('run1-messages-1'));
  const r = JSON.parse((await get(gwPort, '/api/db')).body);
  assert.equal(r.source, 'mongodb'); assert.deepEqual(r.messages, [{ id: 1, ciphertext: 'ab' }]);
  gw.close(); up.close();
});

test('a new run does not overwrite rows from an earlier run', async () => {
  const cols = fakeCols();
  const a = await createDb('', '', 'runA', cols); await a.sync(ROWS);
  const b = await createDb('', '', 'runB', cols); await b.sync(ROWS);
  assert.equal(cols.store.messages.size, 2);
});

test('other api calls are proxied; clear empties db; bad connection -> disabled with warning', async () => {
  const up = stubUpstream(ROWS); const upPort = await listen(up);
  const cols = fakeCols(); const db = await createDb('', '', 'r', cols); await db.sync(ROWS);
  const gw = createGateway({ db, upstreamPort: upPort }); const gwPort = await listen(gw);
  assert.match((await get(gwPort, '/api/dh?p=23')).body, /api\/dh\?p=23/);
  await get(gwPort, '/api/db/clear', 'POST');
  assert.equal(cols.store.users.size, 0);
  const bad = await createDb('mongodb://127.0.0.1:1/x', 'd', 'r');
  assert.equal(bad.enabled, false); assert.match(bad.warning, /Could not connect/);
  gw.close(); up.close();
});

test('static files served, path traversal blocked', async () => {
  const db = await createDb('', '', 'r');
  const gw = createGateway({ db, upstreamPort: 1 }); const gwPort = await listen(gw);
  assert.equal((await get(gwPort, '/')).status, 200);
  assert.equal((await get(gwPort, '/../package.json')).status, 404);
  gw.close();
});
