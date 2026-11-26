# CryptoLab: Diffie-Hellman, AES and DES game

CIS group project. One website tells one story: **Alice and Bob agree a secret with Diffie-Hellman, turn it
into an AES-128 key, chat with AES, and Mallory tries to break in.**

All cryptography is written from scratch in **C++17** (no crypto libraries, no third-party libraries at all).
The C++ program is also the web server; the browser page only draws the steps the C++ core returns.


> **Update:** the website is now a four-part game: Level 1 Diffie-Hellman, Level 2 AES, Level 3 DES, and a Finale secure chat
> with Mallory. DES is implemented in C++ in `src/des.cpp` (route `/api/des`, 4 known-answer tests). The old tab-by-tab
> description below is kept for the maths and code layout.

## Run it

**Windows** (install MinGW-w64 g++, e.g. MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-gcc`):

    build.bat
    test_core.exe        (optional self-check: 45 known-answer tests)
    run.bat              (starts the server and opens http://localhost:8080)

**Linux / macOS:**

    ./build.sh && ./test_core && ./run.sh      (then open http://localhost:8080)

or with CMake: `cmake -S . -B build && cmake --build build` and run `build/cryptolab_server` from this folder.

Run the server from the project folder (it needs the `web/` folder). It listens on localhost only.

## What is in the website

A three-level game for presenting. Everything is drawn from the answers the C++ core returns.

| Level | What you do |
|-------|-------------|
| 1. Diffie-Hellman | Alice and Bob agree public numbers, pick secrets, and you type their public values and the shared secret (the C++ checks you). Public values fly across the channel while Eve watches, the secret becomes an AES key (SHA-256), then Eve cracks small primes with baby-step giant-step |
| 2. AES | You are the round machine: pick SubBytes, ShiftRows, MixColumns or AddRoundKey in the right order and watch the 4x4 state change. Decrypt it back, and flip one plaintext bit to see the avalanche effect |
| 3. DES | Step through all 16 Feistel rounds (halves, expansion, key XOR, S-boxes), answer a pop quiz, decrypt with the same machine, and see the break-in clock (56-bit DES vs 128-bit AES) |
| Finale | Secure chat: DH key, AES messages, optional Mallory who reads and changes messages. Rows are stored in MongoDB Atlas (ciphertext and public values only) |

Use the arrow keys or the Back and Next buttons to move between levels. Stars (12 in total) are earned for correct answers.

Demo path (about 8 minutes): Start screen, Level 1 with the tiny prime, Level 2 with hints on, Level 3 quiz and Play all, Finale with Mallory switched on.

## Code layout

| File | Purpose |
|------|---------|
| `src/dh.cpp` | mulmod (128-bit or portable), square-and-multiply with steps, Miller-Rabin, generator check, baby-step giant-step |
| `src/aes.cpp` | GF(2^8) maths, generated S-box, key expansion, round-by-round encrypt/decrypt, ECB/CBC, PKCS#7 |
| `src/des.cpp` | DES from scratch (IP, 16 Feistel rounds, S-boxes, key schedule) with a round-by-round trace |
| `src/sha256.cpp` | SHA-256 and the key derivation (shared secret -> 128-bit key) |
| `src/api.cpp` | JSON facade: each call returns the result plus intermediate steps; Eve, avalanche, ECB-image helpers |
| `src/chat.cpp` | Chat sessions, MITM logic (two keys, decrypt and re-encrypt, optional tampering) |
| `src/store.cpp` | Tiny persistent database (`cryptolab_data.txt`): users, sessions, messages |
| `src/http.cpp`, `src/server.cpp` | Dependency-free HTTP server (sockets / Winsock) and routes |
| `src/cli.cpp` | Command-line access to the same core |
| `tests/test_core.cpp` | FIPS-197 AES, DES (FIPS 46-3 vectors), FIPS 180-4 SHA-256, NIST SP 800-38A CBC/ECB, DH, BSGS, MITM |
| `web/` | `index.html`, `style.css`, `app.js` (no frameworks, works offline) |

## Design notes (good for the report)

- **Educational, not production security.** No constant-time code, no secure randomness for private keys.
- **Number sizes.** Learning mode uses tiny primes so the maths can be followed; the 64-bit preset (p = 2^61 - 1) uses
  128-bit intermediate products. Real DH uses 2048-bit primes or elliptic curves.
- **Key derivation.** AES key = first 16 bytes of SHA-256(decimal shared secret). With small primes the secret has very
  little entropy, so the key is valid but weak. Real systems use HKDF.
- **MITM.** Mallory runs the exchange twice (keys K1 with Alice, K2 with Bob) and re-encrypts every message.
- **Database.** A plain text file instead of SQLite, to keep the project free of external libraries. It stores only
  public values and ciphertext; private keys and AES keys live in server memory for the chat session only.
- **Chat simulates both users** in one page (the server holds both sides' keys in memory).
- **64-bit numbers** travel as JSON strings so JavaScript never rounds them.

## Run it in VS Code (Node gateway + MongoDB Atlas)

1. Install **Node 18+**, a C++ compiler (`g++`; on Windows MSYS2 UCRT64 MinGW-w64) and the VS Code *C/C++* extension.
2. Copy `.env.example` to `.env` and paste your Atlas connection string into `MONGODB_URI`.
3. Open this folder in VS Code and press **F5** ("CryptoLab (F5)"). It builds the C++ core, runs `npm install`, starts everything and opens http://localhost:8080.
   To keep the page inside VS Code: `Ctrl+Shift+P` > *Simple Browser: Show* > `http://localhost:8080`.
4. Tasks (`Terminal > Run Task`): *Run C++ self-tests (45)*, *Run Node tests*.

How it fits together: `server/index.js` serves `web/` and passes every `/api/*` call to the C++ server (internal port 8081). Chat users, sessions and messages (public values and ciphertext only) are saved to Atlas, collections `users`, `sessions`, `messages`. With no `MONGODB_URI`, or if Atlas cannot be reached, the app still runs using `cryptolab_data.txt` and the Database tab shows a warning.

### Deploy on Render
Push to GitHub, create a **Blueprint** (or a Docker web service) from the repo, and set `MONGODB_URI` in the service's environment. In Atlas > Network Access allow `0.0.0.0/0`. Render sets `PORT`; the Dockerfile compiles the C++ core. Note: chat sessions (private keys) live in server memory, so a restart or free-tier sleep ends open chats; stored rows stay in Atlas.
