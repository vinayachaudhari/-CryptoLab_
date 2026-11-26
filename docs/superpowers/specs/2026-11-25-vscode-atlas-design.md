# CryptoLab: run from VS Code + MongoDB Atlas (short design)

## Intent
Run the whole project from VS Code with one key (F5), and store users, sessions and messages in MongoDB Atlas instead of `cryptolab_data.txt`. Course requirement kept: all cryptography stays in C++.

## Goals
- F5 in VS Code builds the C++ core, starts everything, and opens the site in VS Code's Simple Browser.
- Database tab and chat history read from and write to Atlas.
- Crypto code (`dh`, `aes`, `sha256`, `api`, `chat`) is not modified.

## Non-goals / anti-goals
- No port of the crypto to JavaScript. No change to the web UI's look or behaviour.
- Private keys and AES keys must still never reach the database (only public values and ciphertext).

## Approaches considered
- A. Node gateway + existing C++ server as internal engine (chosen).
- B. Full JavaScript port: easiest setup, but no longer C++.
- C. C++ server stays public and calls a Node DB bridge: two servers, no benefit over A.

## Design (my calls, please check)
- `server/index.js` (Node 18+, Express, official `mongodb` driver) listens on :8080. It serves `web/`, spawns the C++ `cryptolab_server` on 127.0.0.1:8081, and proxies every `/api/*` call to it.
- `/api/db` and `/api/db/clear` are answered by Node from Atlas. After each `/api/chat/start` and `/api/chat/send`, Node copies the new rows from the C++ store into Atlas (upsert, so no duplicates). Each row gets a per-run prefix in its `_id` so restarts don't collide.
- If `MONGODB_URI` is missing or Atlas is unreachable, the app still runs using the local file and the Database tab shows a clear warning. This is my call so demos never break.
- Config: `.env` (`MONGODB_URI`, `MONGODB_DB=cryptolab`); `.env.example` committed, `.env` git-ignored.
- `.vscode/`: `tasks.json` (build C++, run tests, npm install), `launch.json` (F5 starts the gateway, then opens Simple Browser), `settings.json`, `c_cpp_properties.json`, `extensions.json`.
- Testing: existing `test_core` (41 tests), plus a Node test that runs the gateway against an in-memory fake of the DB layer. I cannot reach Atlas from here, so the live Atlas connection is tested on your machine.

## Left to the builder
File names inside `server/`, log wording, `.vscode` details.
