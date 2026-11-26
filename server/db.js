// Database layer: MongoDB Atlas when MONGODB_URI is set, otherwise "disabled"
// (the gateway then falls back to the C++ local file and shows a warning).
const TABLES = ['users', 'sessions', 'messages'];

// `collections` can be injected for tests: { users, sessions, messages } with
// updateOne / find().toArray() / deleteMany, like the mongodb driver.
async function createDb(uri, dbName, runId, injected) {
  let cols = injected || null;
  let client = null;
  let warning = '';

  if (!cols) {
    if (!uri) {
      warning = 'MONGODB_URI is not set: using the local file cryptolab_data.txt instead of Atlas.';
    } else {
      try {
        const { MongoClient } = require('mongodb');
        client = new MongoClient(uri, { serverSelectionTimeoutMS: 8000 });
        await client.connect();
        const db = client.db(dbName || 'cryptolab');
        cols = {};
        for (const t of TABLES) cols[t] = db.collection(t);
        await db.command({ ping: 1 });
      } catch (e) {
        cols = null;
        warning = 'Could not connect to MongoDB Atlas (' + e.message + '). Using the local file instead.';
        if (client) client.close().catch(() => {});
      }
    }
  }

  const db = {
    enabled: !!cols,
    warning,
    // rows = { users: [...], sessions: [...], messages: [...] } as returned by the C++ /api/db
    async sync(rows) {
      if (!cols) return;
      for (const t of TABLES) {
        for (const row of rows[t] || []) {
          const _id = `${runId}-${t}-${row.id}`;
          await cols[t].updateOne({ _id }, { $set: { ...row, run: runId } }, { upsert: true });
        }
      }
    },
    async dump() {
      const out = {};
      for (const t of TABLES) {
        const docs = await cols[t].find({}).toArray();
        out[t] = docs.map(({ _id, run, ...rest }) => rest);
      }
      return out;
    },
    async clear() {
      if (!cols) return;
      for (const t of TABLES) await cols[t].deleteMany({});
    },
    async close() { if (client) await client.close(); },
  };
  return db;
}

module.exports = { createDb, TABLES };
