# VS Code + Atlas Implementation Plan

**Goal:** Run CryptoLab from VS Code with F5, persist chat data in MongoDB Atlas, deployable to Render.

**Architecture:** Node gateway (:PORT, default 8080) serves `web/`, spawns the C++ `cryptolab_server` on 127.0.0.1:8081 and proxies `/api/*`. `/api/db*` is answered from Atlas; chat rows are synced from the C++ store after each chat call.

**Tech Stack:** Node 18+, Express, `mongodb` driver, existing C++17 core.

**Spec:** `docs/superpowers/specs/2026-11-25-vscode-atlas-design.md`

## Global Constraints
- Crypto C++ files (`dh`, `aes`, `sha256`, `api`, `chat`, `store`) unchanged.
- Gateway reads `PORT` (Render) and `MONGODB_URI`, `MONGODB_DB` (default `cryptolab`).
- No private keys / AES keys ever written to Atlas (only rows the C++ store already holds).
- App still works with no `MONGODB_URI` (local file fallback + warning).

## Review Focus
- Atlas down / bad URI at startup: app still starts, `/api/db` returns rows from C++ plus `"warning"`.
- Same row synced twice: no duplicates (upsert by `_id`).
- Server restart (C++ ids restart at 1): old Atlas rows not overwritten (`_id` prefixed with run id).
- C++ binary missing: gateway exits with a clear "build first" message.

### Task 1: DB layer (`server/db.js`)
**Interfaces — Produces:** `createDb(uri, dbName) -> { enabled, sync(rows), dump(), clear(), warning }`; with falsy uri, `enabled=false`.
- [ ] Test (`server/test/db.test.js`, fake collection): syncing the same rows twice yields one doc per `_id`; `_id` = `${runId}-${table}-${id}`; disabled db has `warning` string.
- [ ] Implement with mongodb driver; connection failure sets `enabled=false` + `warning`.

### Task 2: Gateway (`server/index.js`)
**Consumes:** Task 1. **Produces:** `npm start`.
- [ ] Test: with a stub upstream, `/api/db` comes from the db layer; other `/api/*` proxied; chat paths trigger sync of upstream `/api/db` rows.
- [ ] Implement: spawn C++ binary (`cryptolab_server.exe` on Windows), wait for readiness, proxy, serve `web/`.

### Task 3: VS Code + deploy files
- [ ] `.vscode/` (tasks, launch, settings, c_cpp_properties, extensions), `.env.example`, `.gitignore` additions, `package.json`, `Dockerfile` + `render.yaml`, README section.
- [ ] Verify: build C++, `test_core` passes, `npm test` passes, gateway smoke test with curl.
