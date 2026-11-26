// CryptoLab front end: a three-level game (Diffie-Hellman, AES, DES) plus a finale chat.
// All cryptography runs in the C++ server; this file asks it questions and draws the answers.
'use strict';

const $ = (s, r = document) => r.querySelector(s);
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const stage = $('#stage');

async function api(path, params) {
  try {
    const r = await fetch(path, { method: 'POST', body: new URLSearchParams(params || {}) });
    return await r.json();
  } catch (e) {
    return { error: 'Cannot reach the C++ server. Is it still running?' };
  }
}

let toastTimer;
function toast(msg, kind) {
  const t = $('#toast');
  t.textContent = msg; t.className = 'toast show ' + (kind || '');
  clearTimeout(toastTimer); toastTimer = setTimeout(() => (t.className = 'toast'), 2600);
}
function shake(el) { if (!el) return; el.classList.remove('shake'); void el.offsetWidth; el.classList.add('shake'); }

// ---------------- stars and levels ----------------
const STARS = {
  dh: ['dh-A', 'dh-B', 'dh-S', 'dh-eve'],
  aes: ['aes-run', 'aes-ava', 'aes-dec'],
  des: ['des-quiz', 'des-run', 'des-dec'],
  fin: ['chat-send', 'chat-mal'],
};
const TOTAL = Object.values(STARS).flat().length;
const S = { level: 0, stars: new Set() };
function award(key) {
  if (S.stars.has(key)) return;
  S.stars.add(key); updateHud();
  const el = $('.stars'); el.classList.remove('pop'); void el.offsetWidth; el.classList.add('pop');
}
function updateHud() {
  $('#star-count').textContent = S.stars.size; $('#star-total').textContent = TOTAL;
  document.querySelectorAll('#levels .lv').forEach((b) => {
    const id = b.dataset.id;
    b.classList.toggle('active', LEVELS[S.level].id === id);
    b.classList.toggle('done', STARS[id].every((k) => S.stars.has(k)));
  });
}

// ---------------- shared drawing helpers ----------------
function avatar(who, cls) { return `<div class="av ${cls || ''}">${who[0]}</div>`; }
function hexBits(hex) { let b = []; for (const ch of hex) { const n = parseInt(ch, 16); for (let i = 3; i >= 0; i--) b.push((n >> i) & 1); } return b; }
function grid4(hex, prev, cls) {
  let h = `<div class="g4 ${cls || ''}">`;
  for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) {
    const i = r + 4 * c, v = hex.substr(i * 2, 2);
    h += `<span${prev && prev.substr(i * 2, 2) !== v ? ' class="chg"' : ''}>${v}</span>`;
  }
  return h + '</div>';
}
function titleRow(t, sub, extra) { return `<div class="title-row"><div><h2>${t}</h2><p>${sub}</p></div>${extra || ''}</div>`; }
function bar(label, pct, num, cls) {
  return `<div class="b"><span class="lbl">${label}</span><span class="track"><span class="fill ${cls || ''}" style="width:${Math.max(1, Math.min(100, pct))}%;display:block"></span></span><span class="num">${num}</span></div>`;
}
function workTable(c) {
  let h = `<div class="bits">${c.bits.map((b) => `<span class="${b ? 'one' : ''}">${b}</span>`).join('')}</div>`;
  h += '<table><tr><th>bit</th><th>step</th><th>running value</th></tr>';
  for (const s of c.steps) h += `<tr><td>${s.bit}</td><td>${s.op === 'start' ? 'start with base' : s.op === 'square' ? 'square, mod p' : 'bit is 1: times base'}</td><td>${esc(s.value)}</td></tr>`;
  return h + '</table>';
}

// ============================================================
// START SCREEN
// ============================================================
function renderStart() {
  stage.innerHTML = `
  <div class="hero">
    <div>
      <h1>Alice and Bob need a secret.</h1>
      <p>Mallory is listening. Win three levels to give them one: Diffie-Hellman, AES and DES.</p>
      <button class="btn primary" data-act="go" data-i="1">Start level 1</button>
      <div class="legend">
        <span class="l"><span class="dot" style="background:var(--alice)"></span>Alice</span>
        <span class="l"><span class="dot" style="background:var(--bob)"></span>Bob</span>
        <span class="l"><span class="dot" style="background:var(--mal)"></span>Eve and Mallory</span>
        <span class="l"><span class="dot" style="background:var(--key)"></span>Secret key</span>
        <span class="l"><span class="dot" style="background:var(--cipher)"></span>Ciphertext</span>
      </div>
    </div>
    <div class="panel scene" id="scene">
      <div class="cast a">${avatar('Alice')}Alice</div>
      <div class="cast b">${avatar('Bob', 'bob')}Bob</div>
      <div class="wire"></div>
      <div class="eve">${avatar('Eve', 'mal sm')}<div>Eve reads everything on the wire</div></div>
    </div>
  </div>`;
  const scene = $('#scene');
  let alive = true;
  (async function loop() {
    const msgs = [['8', 'a', 'x'], ['19', 'b', 'y'], ['9f3a1c…', 'a', 'z']];
    let i = 0;
    while (alive && document.body.contains(scene)) {
      const [t, who] = msgs[i++ % msgs.length];
      const p = document.createElement('div');
      p.className = 'pkt'; p.textContent = t;
      p.style.background = who === 'a' ? 'var(--alice-soft)' : 'var(--bob-soft)';
      if (t.includes('…')) p.style.background = 'var(--cipher-soft)';
      scene.appendChild(p);
      const from = who === 'a' ? '22%' : '70%', to = who === 'a' ? '70%' : '22%';
      await p.animate([{ left: from }, { left: to }], { duration: 2600, easing: 'ease-in-out', fill: 'forwards' }).finished;
      p.remove(); await sleep(250);
    }
  })();
}

// ============================================================
// LEVEL 1: DIFFIE-HELLMAN
// ============================================================
const PRE = {
  tiny: { p: '23', g: '5', a: '6', b: '15', label: 'Tiny: p = 23' },
  mid: { p: '467', g: '2', a: '153', b: '197', label: 'Medium: p = 467' },
  big: { p: '2305843009213693951', g: '37', a: '123456789123456', b: '987654321987654', label: 'Real size: 61-bit p' },
};
const DH = { a: '', b: '', wS: false, preset: 'tiny', step: 0, res: null, show: false, sent: false, okA: false, okB: false, okS: false, ansA: '', ansB: '', ansS: '', wA: false, wB: false, eve: null, eveErr: '', busy: false };
const dhManual = () => DH.preset !== 'big';
function dhReset(preset) { Object.assign(DH, { a: '', b: '', wS: false, preset, step: 0, res: null, show: false, sent: false, okA: false, okB: false, okS: false, ansA: '', ansB: '', ansS: '', wA: false, wB: false, eve: null, eveErr: '' }); }
async function dhFetch() {
  const P = PRE[DH.preset];
  DH.res = await api('/api/dh', { p: P.p, g: P.g, a: DH.a || P.a, b: DH.b || P.b });
  if (DH.res.error) toast(DH.res.error, 'bad');
}
const DH_STEPS = ['Public numbers', 'Pick secrets', 'Public values', 'Send on the wire', 'Shared secret', 'Eve attacks'];

function renderDH() {
  const P = PRE[DH.preset], r = DH.res, st = DH.step;
  const mask = (v) => (DH.show ? esc(v) : '&bull;&bull;&bull;&bull;&bull;');
  const a = DH.a || P.a, b = DH.b || P.b;
  const card = (cls, label, val, shown) => shown ? `<div class="card reveal"><small>${label}</small><div class="v">${val}</div></div>` : `<div class="card empty"><small>${label}</small><div class="v">?</div></div>`;
  const char = (who, cls, secretVal, pub, sec) => `
    <div class="char ${cls}">
      <div class="head">${avatar(who, cls === 'bob' ? 'bob' : '')}<h3>${who}</h3></div>
      <div class="card"><small>Public, everyone knows</small><div class="v">p = ${esc(P.p)}, g = ${esc(P.g)}</div></div>
      ${st >= 1 ? `<div class="card"><small>Secret ${cls === 'bob' ? 'b' : 'a'} (never sent)</small><div class="v secret"><span>${mask(secretVal)}</span><button class="eye" data-act="dhEye" aria-label="Show or hide secret">${DH.show ? 'Hide' : 'Show'}</button></div></div>` : card('', 'Secret', '', false)}
      ${card('', `Public value ${cls === 'bob' ? 'B' : 'A'}`, esc(pub), cls === 'bob' ? DH.okB : DH.okA)}
      ${card('', 'Shared secret s', esc(sec), DH.okS)}
    </div>`;
  const aPub = r && r.alice_public, bPub = r && r.bob_public;
  const eveKnows = DH.sent;
  const eveBox = `<div class="eve-box"><div class="t">${avatar('Eve', 'mal sm')}Eve is listening</div>
    <div class="nums"><span>p = ${esc(P.p)}</span><span>g = ${esc(P.g)}</span>${eveKnows ? `<span>A = ${esc(aPub)}</span><span>B = ${esc(bPub)}</span>` : '<span class="q">A = ?</span><span class="q">B = ?</span>'}${DH.eve ? `<span>a = ${esc(DH.eve.recovered_private)}</span><span>s = ${esc(DH.eve.shared_secret)}</span>` : '<span class="q">a = ?</span><span class="q">s = ?</span>'}</div></div>`;

  let task = '';
  if (st === 0) {
    task = `<div class="task"><div class="q">Agree on two public numbers, <b>p</b> and <b>g</b>.<div class="muted" style="font-size:1rem;font-family:var(--body)">Pick the size of the game. Small numbers let you do the maths yourself.</div></div>
      <div class="side">${Object.entries(PRE).map(([k, v]) => `<button class="chip ${DH.preset === k ? 'on' : ''}" data-act="dhPreset" data-k="${k}">${v.label}</button>`).join('')}
      <button class="btn primary" data-act="dhStart">Start</button></div></div>`;
  } else if (st === 1) {
    task = `<div class="task"><div class="q">Each person picks a <b>secret number</b>.<div class="muted" style="font-size:1rem;font-family:var(--body)">It stays in their head. Roll for a new one, or keep these.</div></div>
      <div class="side"><button class="btn alice" data-act="dhRoll" data-who="a">Roll Alice's secret</button><button class="btn bob" data-act="dhRoll" data-who="b">Roll Bob's secret</button>
      <button class="btn primary" data-act="dhNext">Continue</button></div></div>`;
  } else if (st === 2) {
    const box = (who, cls, f, exp, ans, ok, w, calc) => `<div class="q-box ${cls} ${ok ? 'done' : ''}" id="box-${cls}"><div class="q">${who}: <b>${f}</b> = ${esc(P.g)}<sup>${esc(exp)}</sup> mod ${esc(P.p)} = ${ok ? `<b>${esc(calc.result)}</b>` : '?'}</div>
      ${ok ? '<div class="muted">Correct.</div>' : `<div class="ctl"><input class="ans" inputmode="numeric" placeholder="your answer" value="${esc(ans)}" data-bind="DH.ans${cls === 'bob' ? 'B' : 'A'}" data-enter="dhCheck${cls === 'bob' ? 'B' : 'A'}"><button class="btn small ${cls}" data-act="dhCheck${cls === 'bob' ? 'B' : 'A'}">Check</button><button class="btn small" data-act="dhWork" data-who="${cls === 'bob' ? 'b' : 'a'}">${w ? 'Hide working' : 'Show working'}</button><button class="btn small ghost" data-act="dhReveal" data-who="${cls === 'bob' ? 'b' : 'a'}">Show answer</button></div>`}
      ${w && !ok ? `<div class="work">${workTable(calc)}</div>` : ''}</div>`;
    task = dhManual() ? `<div class="q-row">${box('Alice', 'alice', 'A', a, DH.ansA, DH.okA, DH.wA, r.alice_public_calc)}${box('Bob', 'bob', 'B', b, DH.ansB, DH.okB, DH.wB, r.bob_public_calc)}</div>
        ${DH.okA && DH.okB ? '<div class="mt-s" style="text-align:right"><button class="btn primary" data-act="dhNext">Continue</button></div>' : ''}`
      : `<div class="task"><div class="q">These numbers are too big for pen and paper.<div class="muted" style="font-size:1rem;font-family:var(--body)">The C++ core uses 128-bit products to do it instantly.</div></div><div class="side"><button class="btn key" data-act="dhAuto">Let C++ compute A and B</button></div></div>`;
  } else if (st === 3) {
    task = `<div class="task"><div class="q">Now they <b>swap public values</b> over the open channel.<div class="muted" style="font-size:1rem;font-family:var(--body)">Watch the red box. Eve sees both numbers.</div></div>
      <div class="side">${DH.sent ? '<button class="btn primary" data-act="dhNext">Continue</button>' : '<button class="btn primary" data-act="dhSend">Send A and B</button>'}</div></div>`;
  } else if (st === 4) {
    const ok = DH.okS;
    task = dhManual() ? `<div class="q-row"><div class="q-box alice ${ok ? 'done' : ''}" id="box-s"><div class="q">Alice: <b>s</b> = B<sup>a</sup> mod p = ${esc(bPub)}<sup>${esc(a)}</sup> mod ${esc(P.p)} = ${ok ? `<b>${esc(r.alice_secret)}</b>` : '?'}</div>
        ${ok ? `<div class="muted">Bob gets the same number: ${esc(aPub)}<sup>${esc(b)}</sup> mod ${esc(P.p)} = <b>${esc(r.bob_secret)}</b>. They match.</div>` : `<div class="ctl"><input class="ans" inputmode="numeric" placeholder="your answer" value="${esc(DH.ansS)}" data-bind="DH.ansS" data-enter="dhCheckS"><button class="btn small alice" data-act="dhCheckS">Check</button><button class="btn small" data-act="dhWork" data-who="s">${DH.wS ? 'Hide working' : 'Show working'}</button><button class="btn small ghost" data-act="dhReveal" data-who="s">Show answer</button></div>`}
        ${DH.wS && !ok ? `<div class="work">${workTable(r.alice_secret_calc)}</div>` : ''}</div>
        ${ok ? `<div class="vault"><div class="ic">&#128273;</div><div><div class="muted">SHA-256 of the secret, first 16 bytes, becomes the AES-128 key</div><div class="k">${esc(r.kdf.aes_key_hex)}</div></div></div>` : ''}</div>
        ${ok ? '<div class="mt-s" style="text-align:right"><button class="btn primary" data-act="dhNext">Continue</button></div>' : ''}`
      : `<div class="task"><div class="q">Both sides compute the shared secret.</div><div class="side">${ok ? '' : '<button class="btn key" data-act="dhAutoS">Let C++ compute s</button>'}</div></div>
        ${ok ? `<div class="vault mt-s"><div class="ic">&#128273;</div><div><div class="muted">Both sides got s = ${esc(r.alice_secret)}. AES-128 key from SHA-256:</div><div class="k">${esc(r.kdf.aes_key_hex)}</div></div></div><div class="mt-s" style="text-align:right"><button class="btn primary" data-act="dhNext">Continue</button></div>` : ''}`;
  } else {
    const e = DH.eve;
    task = `<div class="task"><div class="q">Can Eve find the secret from p, g, A and B?<div class="muted" style="font-size:1rem;font-family:var(--body)">She tries baby-step giant-step on ${esc(P.label.split(':')[0].toLowerCase())} numbers.</div></div>
      <div class="side"><button class="btn mal" data-act="dhEve" ${DH.busy ? 'disabled' : ''}>Let Eve try</button></div></div>
      ${DH.eveErr ? `<p class="err mt-s">${esc(DH.eveErr)}</p>` : ''}
      ${e ? `<div class="bars mt-s">${bar('Brute force', 100, `${Number(e.brute_force_worst_case).toLocaleString()} tries`, 'mal')}${bar('Eve (BSGS)', Math.max(1, (Number(e.baby_steps) + Number(e.giant_steps)) / Number(e.brute_force_worst_case) * 100), `${(Number(e.baby_steps) + Number(e.giant_steps)).toLocaleString()} steps`, 'bob')}
        <p class="mt-s"><b>Eve found the secret:</b> a = ${esc(e.recovered_private)}, so s = <b>${esc(e.shared_secret)}</b>. With tiny numbers, Diffie-Hellman breaks. Real systems use 2048-bit primes.</p></div>` : ''}
      ${S.stars.has('dh-eve') ? '<div class="win mt"><div class="big">&#9733;</div><div><b>Level 1 complete.</b> The secret is now an AES key. Next: how AES uses it.</div><button class="btn" style="margin-left:auto" data-act="go" data-i="2">Level 2</button></div>' : ''}`;
  }

  stage.innerHTML = titleRow('Level 1: Diffie-Hellman', 'Alice and Bob have never met. Over a channel anyone can read, they agree on a secret that nobody else can work out.') +
    `<div class="steps">${DH_STEPS.map((s, i) => `<div class="st ${i < st ? 'ok' : i === st ? 'now' : ''}"><span class="n">${i < st ? '&#10003;' : i + 1}</span>${s}</div>`).join('')}</div>
    <div class="row">
      ${char('Alice', 'alice', a, aPub, r && r.alice_secret)}
      <div class="channel"><div class="pipe" id="pipe"><div class="lbl">Open channel: anyone can read it</div>${DH.sent ? `<div class="flyer fa" style="left:6%;top:44px">A = ${esc(aPub)} &rarr;</div><div class="flyer fb" style="right:6%;top:92px">&larr; B = ${esc(bPub)}</div>` : ''}</div>${eveBox}</div>
      ${char('Bob', 'bob', b, bPub, r && r.bob_secret)}
    </div>
    <div class="panel mt" id="task">${task}</div>`;
}

const ACT = {
  go: (t) => go(Number(t.dataset.i)),
  // ----- DH -----
  dhPreset: (t) => { dhReset(t.dataset.k); draw(); },
  dhStart: async () => { await dhFetch(); if (!DH.res.error) { DH.step = 1; } draw(); },
  dhEye: () => { DH.show = !DH.show; draw(); },
  dhRoll: async (t) => {
    const P = PRE[DH.preset], p = BigInt(P.p), who = t.dataset.who;
    const lim = p > 100000n ? 1000000n : p - 3n;
    const v = String(2n + BigInt(Math.floor(Math.random() * Number(lim))) % (p - 3n));
    DH[who] = v; DH.okA = DH.okB = DH.okS = false; await dhFetch(); DH.show = true; draw();
  },
  dhNext: () => { DH.step++; draw(); },
  dhWork: (t) => { const k = 'w' + t.dataset.who.toUpperCase(); DH[k] = !DH[k]; draw(); },
  dhReveal: (t) => {
    const w = t.dataset.who;
    if (w === 'a') { DH.ansA = DH.res.alice_public; } else if (w === 'b') { DH.ansB = DH.res.bob_public; } else { DH.ansS = DH.res.alice_secret; }
    draw(); toast('The answer is filled in. Press Check.', '');
  },
  dhCheckA: () => dhCheck('A', DH.res.alice_public, 'okA', 'box-alice', 'dh-A'),
  dhCheckB: () => dhCheck('B', DH.res.bob_public, 'okB', 'box-bob', 'dh-B'),
  dhCheckS: () => dhCheck('S', DH.res.alice_secret, 'okS', 'box-s', 'dh-S'),
  dhAuto: () => { DH.okA = DH.okB = true; award('dh-A'); award('dh-B'); DH.step = 3; draw(); },
  dhAutoS: () => { DH.okS = true; award('dh-S'); draw(); },
  dhSend: async () => {
    const pipe = $('#pipe'), r = DH.res;
    const mk = (txt, cls) => { const f = document.createElement('div'); f.className = 'flyer ' + cls; f.textContent = txt; pipe.appendChild(f); return f; };
    const fa = mk('A = ' + r.alice_public, 'fa'), fb = mk('B = ' + r.bob_public, 'fb');
    const W = pipe.clientWidth;
    await Promise.all([
      fa.animate([{ left: '3%' }, { left: (W - fa.offsetWidth - 12) + 'px' }], { duration: 2400, easing: 'ease-in-out', fill: 'forwards' }).finished,
      fb.animate([{ left: (W - fb.offsetWidth - 12) + 'px' }, { left: '3%' }], { duration: 2400, easing: 'ease-in-out', fill: 'forwards' }).finished,
    ]);
    DH.sent = true; draw();
  },
  dhEve: async () => {
    DH.busy = true; DH.eveErr = ''; draw();
    const r = DH.res, e = await api('/api/eve', { p: r.p, g: r.g, A: r.alice_public, B: r.bob_public });
    DH.busy = false;
    if (e.error) { DH.eve = null; DH.eveErr = e.error; award('dh-eve'); } else { DH.eve = e; award('dh-eve'); }
    draw();
  },
};
function dhCheck(which, truth, flag, boxId, star) {
  const val = (DH['ans' + which] || '').trim();
  if (val === String(truth)) { DH[flag] = true; award(star); toast('Correct!', 'good'); draw(); }
  else { shake($('#' + boxId)); toast(val ? 'Not quite. Try "Show working" for a hint.' : 'Type your answer first.', 'bad'); }
}

// ============================================================
// LEVEL 2: AES
// ============================================================
const AES_KEY = '2b7e151628aed2a6abf7158809cf4f3c', AES_PT = '3243f6a8885a308d313198a2e0370734', AES_CT = '3925841d02dc09fbdc118597196a0b32';
const AES = { res: null, idx: 0, hint: false, auto: false, bit: -1, ava: null, dec: null };
const AES_OPS = [
  ['SubBytes', 'Swap every byte using the S-box table'],
  ['ShiftRows', 'Slide row 1, 2, 3 left by 1, 2, 3'],
  ['MixColumns', 'Mix each column with GF(2^8) maths'],
  ['AddRoundKey', 'XOR the state with this round\'s key'],
];
async function aesLoad() {
  if (AES.res) return;
  AES.res = await api('/api/aes/block', { key: AES_KEY, block: AES_PT, dir: 'enc' });
}
function renderAES() {
  const r = AES.res;
  if (!r) { stage.innerHTML = titleRow('Level 2: AES', 'Loading...'); aesLoad().then(draw); return; }
  if (r.error) { stage.innerHTML = titleRow('Level 2: AES', `<span class="err">${esc(r.error)}</span>`); return; }
  const tr = r.trace, i = AES.idx, cur = tr[i], prev = i > 0 ? tr[i - 1] : null, done = i === tr.length - 1;
  const next = tr[i + 1];
  const roundNow = cur.round;
  const rt = Array.from({ length: 11 }, (_, k) => `<i class="${k < roundNow || (done && k <= roundNow) ? 'done' : k === roundNow ? 'now' : ''}"></i>`).join('');
  const rk = cur.op === 'AddRoundKey' ? cur.round_key : null;
  const left = `<div class="panel">
      <h3>${done ? 'Round 10 finished: this is the ciphertext' : `Round ${roundNow} of 10, last step: ${esc(cur.op)}`}</h3>
      <div class="round-track" aria-label="Round progress">${rt}</div>
      ${grid4(cur.state, prev && prev.state, done ? 'cipher' : '')}
      <p class="muted mt-s" style="margin-bottom:0">${esc(i === 0 ? 'The 16 plaintext bytes fill the grid column by column.' : done ? (cur.state === AES_CT ? 'Matches the official FIPS-197 example. The C++ AES is correct.' : '') : 'Gold bytes changed in the last step.')}</p>
    </div>`;
  const right = `<div class="panel">
      <h3>${done ? 'Your machine did the job' : 'Which step comes next?'}</h3>
      ${done ? `<p style="margin:.2rem 0 .6rem">The same 128-bit key turned the plaintext into ciphertext in 10 rounds. Decrypting runs the steps backwards.</p>
        <div class="opt"><button class="btn key" data-act="aesDec">Decrypt it back</button><button class="btn" data-act="aesReset">Play again</button></div>
        ${AES.dec ? `<div class="mt-s"><b>Decrypted:</b> <span class="hex">${esc(AES.dec.output)}</span> ${AES.dec.output === AES_PT ? '<span class="pill">same as the original</span>' : ''}</div>` : ''}`
      : `<div class="ops" id="ops">${AES_OPS.map(([n, d]) => `<button class="btn" data-act="aesOp" data-op="${n}">${n}<small>${AES.hint ? d : '&nbsp;'}</small></button>`).join('')}</div>
        <div class="opt mt-s"><button class="btn small ghost" data-act="aesHint">${AES.hint ? 'Hide hints' : 'Show hints'}</button><button class="btn small" data-act="aesAuto">Run all rounds</button><button class="btn small ghost" data-act="aesReset">Restart</button></div>
        <p class="muted mt-s" style="margin-bottom:0">Round 0 is just AddRoundKey. Rounds 1 to 9 use all four steps. Round 10 skips MixColumns.</p>`}
      ${rk ? `<h3 class="mt">Round key ${cur.round}</h3>${grid4(rk, null, 'key')}` : ''}
    </div>`;

  // Avalanche mini-game
  const bits = hexBits(AES_PT);
  const av = AES.ava;
  const matrix = `<div class="bitmat" id="bitmat">${bits.map((b, k) => `<i class="${b ? 'on' : ''}${AES.bit === k ? ' sel' : ''}" data-act="aesFlip" data-bit="${k}" title="bit ${k}"></i>`).join('')}</div>`;
  const avBlock = `<div class="panel mt">
      <div class="row"><div class="grow"><h3>Bonus: change one bit and watch the chaos</h3>
        <p class="muted" style="margin:.1rem 0 .6rem">Each square is one bit of the plaintext. Click any square to flip it, then see how many ciphertext bits change.</p>${matrix}</div>
      <div class="grow">${av ? `<div class="bars">${av.rounds.map((x) => bar('Round ' + x.round, x.diff_bits / 128 * 100, x.diff_bits + ' of 128 bits', 'key')).join('')}</div>
        <p style="margin:.4rem 0 .2rem"><b>${av.total_diff_bits} of 128</b> ciphertext bits changed. About half is what a good cipher should do.</p>` : '<p class="muted" style="margin-top:2rem">Pick a bit on the left.</p>'}</div></div>
      ${av ? `<div class="bitmat ro mt-s">${av.cipher_xor_bytes.flatMap((x) => Array.from({ length: 8 }, (_, k) => `<i class="${(x >> (7 - k)) & 1 ? 'diff' : ''}"></i>`)).join('')}</div><p class="muted" style="margin:.3rem 0 0;font-size:.85rem">Red squares: ciphertext bits that differ.</p>` : ''}
    </div>`;
  stage.innerHTML = titleRow('Level 2: AES', 'AES scrambles a 16-byte block with ten rounds of four simple steps. You are the machine: pick the right step each time.') +
    `<div class="aes-top">${left}${right}</div>` + avBlock;
}
function aesStep(op) {
  const r = AES.res, nx = r.trace[AES.idx + 1];
  if (!nx) return false;
  if (nx.op !== op) { shake($('#ops')); toast(`Not ${op}. Turn on hints if you are stuck.`, 'bad'); return false; }
  AES.idx++;
  if (AES.idx === r.trace.length - 1) award('aes-run');
  draw(); return true;
}
Object.assign(ACT, {
  aesOp: (t) => aesStep(t.dataset.op),
  aesHint: () => { AES.hint = !AES.hint; draw(); },
  aesReset: () => { AES.idx = 0; AES.dec = null; draw(); },
  aesAuto: async () => {
    const r = AES.res; AES.auto = true;
    while (AES.idx < r.trace.length - 1 && AES.auto && LEVELS[S.level].id === 'aes') { AES.idx++; draw(); await sleep(260); }
    AES.auto = false; if (AES.idx === r.trace.length - 1) award('aes-run');
  },
  aesDec: async () => { AES.dec = await api('/api/aes/block', { key: AES_KEY, block: AES.res.output, dir: 'dec' }); if (AES.dec.output === AES_PT) award('aes-dec'); draw(); },
  aesFlip: async (t) => { AES.bit = Number(t.dataset.bit); AES.ava = await api('/api/avalanche', { key: AES_KEY, plain: AES_PT, target: 'plaintext', bit: AES.bit }); if (!AES.ava.error) award('aes-ava'); draw(); },
});

// ============================================================
// LEVEL 3: DES
// ============================================================
const DES_KEY = '133457799BBCDFF1', DES_PT = '0123456789ABCDEF', DES_CT = '85e813540f0ab405';
const DESS = { res: null, r: 0, quiz: false, auto: false, dec: null };
async function desLoad() { if (!DESS.res) DESS.res = await api('/api/des', { key: DES_KEY, block: DES_PT, dir: 'enc' }); }
function desHalves(r, k) {
  if (k === 0) return { L: r.after_ip.slice(0, 8), R: r.after_ip.slice(8) };
  return { L: r.rounds[k - 1].L, R: r.rounds[k - 1].R };
}
function bitRow(hex, prevHex) {
  const b = hexBits(hex), p = prevHex ? hexBits(prevHex) : null;
  return `<div class="bitrow">${b.map((x, i) => `<i class="${x ? 'on' : ''}${p && p[i] !== x ? ' chg' : ''}"></i>`).join('')}</div>`;
}
function renderDES() {
  const r = DESS.res;
  if (!r) { stage.innerHTML = titleRow('Level 3: DES', 'Loading...'); desLoad().then(draw); return; }
  if (r.error) { stage.innerHTML = titleRow('Level 3: DES', `<span class="err">${esc(r.error)}</span>`); return; }
  const k = DESS.r, cur = desHalves(r, k), prev = k > 0 ? desHalves(r, k - 1) : null, ro = k > 0 ? r.rounds[k - 1] : null;
  const pips = Array.from({ length: 16 }, (_, i) => `<i class="${i < k ? 'done' : i === k ? 'now' : ''}"></i>`).join('');
  const halves = `<div class="halves">
    <div class="half L"><h4><span>Left half L${k}</span><span class="hex">${cur.L}</span></h4>${bitRow(cur.L, prev && prev.L)}</div>
    <div class="half R"><h4><span>Right half R${k}</span><span class="hex">${cur.R}</span></h4>${bitRow(cur.R, prev && prev.R)}</div></div>`;
  let detail;
  if (k === 0) {
    detail = `<p style="margin:.4rem 0 0">The 64-bit block is shuffled by the initial permutation, then cut into two 32-bit halves. DES repeats one "Feistel round" 16 times.</p>`;
  } else {
    detail = `<div class="feistel mt-s"><span class="box">R${k - 1} = ${prev.R}</span><span class="op">&rarr;</span><span class="box">expand to 48 bits: ${ro.expanded}</span><span class="op">&oplus;</span><span class="box k">key K${k} = ${ro.subkey}</span><span class="op">&rarr;</span><span class="box">S-boxes + shuffle</span><span class="op">=</span><span class="box f">f = ${ro.f}</span></div>
      <div class="feistel mt-s"><span class="box">L${k} = R${k - 1}</span><span class="op">and</span><span class="box">R${k} = L${k - 1} &oplus; f</span><span class="op">=</span><span class="box">${prev.L} &oplus; ${ro.f} = ${ro.R}</span></div>`;
  }
  let action;
  if (k === 0 && !DESS.quiz) {
    action = `<h3>Pop quiz before round 1</h3><div class="q" style="font-family:var(--head);font-size:1.3rem">After round 1, what will the <b>new left half</b> L1 be?</div>
      <div class="opt" id="quiz">${[['Old left half L0', 'L'], ['Old right half R0', 'R'], ['The output f(R0, K1)', 'f']].map(([t, v]) => `<button class="btn" data-act="desQuiz" data-v="${v}">${t}</button>`).join('')}</div>`;
  } else if (k < 16) {
    action = `<div class="opt" style="margin-top:0"><button class="btn primary" data-act="desNext">Run round ${k + 1}</button><button class="btn" data-act="desAuto">Play all 16</button><button class="btn ghost" data-act="desReset">Restart</button></div>
      <p class="muted" style="margin:.5rem 0 0">${k === 0 ? 'Correct: the halves just swap places, and only the right side gets mixed with the key.' : 'The left half is always the old right half. Only the new right half is scrambled.'}</p>`;
  } else {
    action = `<h3>All 16 rounds done</h3><p style="margin:.2rem 0">Swap the halves one last time and apply the final permutation:</p>
      <div class="feistel"><span class="box">pre-output ${r.preoutput}</span><span class="op">&rarr;</span><span class="box" style="background:var(--cipher-soft)">ciphertext ${r.output}</span> ${r.output === DES_CT ? '<span class="pill">matches the official DES example</span>' : ''}</div>
      <div class="opt"><button class="btn key" data-act="desDec">Decrypt with the same machine</button><button class="btn" data-act="desReset">Play again</button></div>
      ${DESS.dec ? `<p style="margin:.5rem 0 0"><b>Decrypted:</b> <span class="hex">${DESS.dec.output.toUpperCase()}</span> ${DESS.dec.output.toUpperCase() === DES_PT ? '<span class="pill">same as the original. Same circuit, keys in reverse order.</span>' : ''}</p>` : ''}`;
  }
  // brute-force clock
  const perSec = 1e12, desSec = Math.pow(2, 56) / perSec, aesSec = Math.pow(2, 128) / perSec;
  const clock = `<div class="panel mt"><h3>Why DES retired: the break-in clock</h3>
    <p class="muted" style="margin:.1rem 0 .5rem">A machine trying a trillion keys per second, searching every key:</p><div class="bars">
    ${bar('DES, 56-bit key', 56 / 128 * 100, `about ${(desSec / 3600).toFixed(0)} hours`, 'mal')}
    ${bar('AES, 128-bit key', 100, `about ${(aesSec / 3.156e7).toExponential(1)} years`, 'key')}</div></div>`;
  stage.innerHTML = titleRow('Level 3: DES', 'DES is AES\'s older cousin. It cuts the block in two and keeps swapping the halves. Step through all 16 rounds.') +
    `<div class="panel"><div class="round-pips" aria-label="Round progress">${pips}</div><div class="mt-s">${halves}</div>${detail}</div>
     <div class="panel mt">${action}</div>${clock}
     ${S.stars.has('des-dec') ? '<div class="win mt"><div class="big">&#9733;</div><div><b>Level 3 complete.</b> Time for the finale: put it all together.</div><button class="btn" style="margin-left:auto" data-act="go" data-i="4">Finale</button></div>' : ''}`;
}
Object.assign(ACT, {
  desQuiz: (t) => {
    if (t.dataset.v === 'R') { DESS.quiz = true; award('des-quiz'); toast('Correct!', 'good'); draw(); }
    else { shake($('#quiz')); toast(t.dataset.v === 'L' ? 'No. L0 goes away; it is only used for the XOR.' : 'Not quite. f only feeds the new right half.', 'bad'); }
  },
  desNext: () => { if (DESS.r < 16) DESS.r++; if (DESS.r === 16) award('des-run'); draw(); },
  desReset: () => { DESS.r = 0; DESS.dec = null; DESS.auto = false; draw(); },
  desAuto: async () => {
    DESS.auto = true;
    while (DESS.r < 16 && DESS.auto && LEVELS[S.level].id === 'des') { DESS.r++; draw(); await sleep(380); }
    DESS.auto = false; if (DESS.r === 16) award('des-run');
  },
  desDec: async () => { DESS.dec = await api('/api/des', { key: DES_KEY, block: DESS.res.output, dir: 'dec' }); if (DESS.dec.output.toUpperCase() === DES_PT) award('des-dec'); draw(); },
});

// ============================================================
// FINALE: secure chat (DH key -> AES messages, Mallory optional)
// ============================================================
const CH = { session: null, mitm: false, mode: 'cbc', rows: [], db: null, tamper: '', text: '', busy: false };
const CHP = { p: '1000000007', g: '5', a: '123456789', b: '987654321', m: '555555555' };
function renderChat() {
  const s = CH.session;
  const left = CH.rows.map((m) => (m.from === 'Alice' ? `<div class="bub a"><small>Alice says</small>${esc(m.text)}</div>` : `<div class="bub a ${m.tampered ? 'bad' : ''}"><small>Alice receives${m.tampered ? ' (changed!)' : ''}</small>${esc(m.received)}</div>`)).join('');
  const right = CH.rows.map((m) => (m.from === 'Bob' ? `<div class="bub b"><small>Bob says</small>${esc(m.text)}</div>` : `<div class="bub b ${m.tampered ? 'bad' : ''}"><small>Bob receives${m.tampered ? ' (changed!)' : ''}</small>${esc(m.received)}</div>`)).join('');
  const wire = CH.rows.map((m) => m.legs.map((l) => `<div class="wire-card"><b>${esc(l.from)} to ${esc(l.to)}</b><br>${esc(l.ciphertext_hex)}</div>`).join('') + (m.mallory_read ? `<div class="wire-card" style="background:var(--mal-soft);border-color:var(--mal)"><b>Mallory read:</b> ${esc(m.mallory_read)}${m.tampered ? '<br><b>and replaced it before forwarding</b>' : ''}</div>` : '')).join('');
  const setup = `<div class="panel">
      <div class="task"><div class="q">${s ? 'The line is open.' : 'Open a secure line.'}<div class="muted" style="font-size:1rem;font-family:var(--body)">${s ? `Diffie-Hellman agreed a key, AES-128 (${CH.mode.toUpperCase()}) locks every message. ${CH.mitm ? 'Mallory sits in the middle with her own key for each side.' : ''}` : 'Diffie-Hellman makes the key, AES encrypts the messages. Optionally let Mallory sit in the middle.'}</div></div>
      <div class="side"><label class="chip ${CH.mitm ? 'on' : ''}" style="cursor:pointer"><input type="checkbox" data-act="chMitm" ${CH.mitm ? 'checked' : ''} style="accent-color:var(--mal)"> Mallory is in the middle</label>
      <button class="btn primary" data-act="chStart">${s ? 'Restart line' : 'Open line'}</button></div></div></div>`;
  const body = s ? `<div class="chat mt">
      <div class="col"><div class="head" style="display:flex;gap:.6rem;align-items:center">${avatar('Alice', 'sm')}<h3>Alice</h3></div><div class="stream">${left}</div></div>
      <div class="col"><div class="head" style="display:flex;gap:.6rem;align-items:center">${avatar(CH.mitm ? 'Mallory' : 'Eve', 'mal sm')}<h3>${CH.mitm ? 'What Mallory sees and changes' : 'What Eve sees on the wire'}</h3></div><div class="stream">${wire || '<p class="muted">Nothing sent yet.</p>'}</div></div>
      <div class="col"><div class="head" style="display:flex;gap:.6rem;align-items:center">${avatar('Bob', 'bob sm')}<h3>Bob</h3></div><div class="stream">${right}</div></div></div>
    <div class="panel mt"><div class="say"><input id="chText" class="field" placeholder="Type a secret message" value="${esc(CH.text)}" data-bind="CH.text" data-enter="chSendA" maxlength="200">
      ${CH.mitm ? `<input class="field" style="max-width:20rem" placeholder="Mallory's replacement (optional)" value="${esc(CH.tamper)}" data-bind="CH.tamper">` : ''}
      <button class="btn alice" data-act="chSendA" ${CH.busy ? 'disabled' : ''}>Send as Alice</button><button class="btn bob" data-act="chSendB" ${CH.busy ? 'disabled' : ''}>Send as Bob</button></div>
      <div class="dbstrip mt-s">${CH.db ? `<span class="pill ${CH.db.source === 'mongodb' ? '' : 'warn'}">${CH.db.source === 'mongodb' ? 'Saved in MongoDB Atlas' : 'Saved in local file'}</span><span>${CH.db.messages.length} messages, ${CH.db.sessions.length} sessions stored. Only ciphertext and public values, never keys.</span>` : '<span class="muted">Stored messages will show here.</span>'}</div></div>` : '';
  stage.innerHTML = titleRow('Finale: the secure chat', 'Everything together. Alice and Bob chat, Eve reads the wire, and Mallory can try to read and change messages.') + setup + body +
    (S.stars.has('chat-send') && S.stars.has('chat-mal') ? '<div class="win mt"><div class="big">&#9733;</div><div><b>You finished CryptoLab.</b> Diffie-Hellman shared the key, AES and DES showed how blocks are locked, and Mallory was caught.</div></div>' : '');
}
Object.assign(ACT, {
  chMitm: (t) => { CH.mitm = t.checked; if (CH.session) { CH.session = null; CH.rows = []; } draw(); },
  chStart: async () => {
    const r = await api('/api/chat/start', { ...CHP, mode: CH.mode, mitm: CH.mitm ? '1' : '0' });
    if (r.error) return toast(r.error, 'bad');
    CH.session = r.session; CH.rows = []; draw();
  },
  chSendA: () => chSend('alice'), chSendB: () => chSend('bob'),
});
async function chSend(from) {
  const text = (CH.text || '').trim();
  if (!text) return toast('Type a message first.', 'bad');
  CH.busy = true;
  const r = await api('/api/chat/send', { session: CH.session, from, text, tamper: CH.mitm ? CH.tamper : '' });
  CH.busy = false;
  if (r.error) { toast(r.error, 'bad'); return draw(); }
  CH.rows.push(r); CH.text = ''; CH.tamper = '';
  award('chat-send'); if (r.mallory_read) award('chat-mal');
  const db = await api('/api/db'); if (!db.error) CH.db = db;
  draw();
  const inp = $('#chText'); if (inp) inp.focus();
}

// ============================================================
// router, events
// ============================================================
const LEVELS = [
  { id: 'start', name: 'Start', render: renderStart },
  { id: 'dh', name: 'Diffie-Hellman', render: renderDH },
  { id: 'aes', name: 'AES', render: renderAES },
  { id: 'des', name: 'DES', render: renderDES },
  { id: 'fin', name: 'Finale', render: renderChat },
];
function draw() {
  const sy = window.scrollY, ae = document.activeElement, key = ae && ae.dataset ? ae.dataset.bind : null, pos = ae && ae.selectionStart;
  LEVELS[S.level].render();
  updateHud();
  const L = S.level;
  $('#prev').disabled = L === 0;
  $('#next').disabled = L === LEVELS.length - 1;
  $('#prev').textContent = L > 0 ? 'Back' : 'Back';
  $('#next').textContent = L < LEVELS.length - 1 ? `Next: ${LEVELS[L + 1].name}` : 'Done';
  if (key) { const el = stage.querySelector(`[data-bind="${key}"]`); if (el) { el.focus(); try { el.setSelectionRange(pos, pos); } catch (e) {} } }
  if (LEVELS[L].id !== 'start') window.scrollTo(0, sy);
}
function go(i) { S.level = Math.max(0, Math.min(LEVELS.length - 1, i)); AES.auto = false; DESS.auto = false; draw(); window.scrollTo(0, 0); stage.focus({ preventScroll: true }); }

$('#levels').innerHTML = LEVELS.slice(1).map((l, i) => `<button class="lv" data-id="${l.id}" data-i="${i + 1}"><span class="n">${l.id === 'fin' ? '&#9733;' : i + 1}</span><span class="t">${l.name}</span></button>`).join('');
$('#levels').addEventListener('click', (e) => { const b = e.target.closest('.lv'); if (b) go(Number(b.dataset.i)); });
$('#brand').addEventListener('click', () => go(0));
$('#prev').addEventListener('click', () => go(S.level - 1));
$('#next').addEventListener('click', () => go(S.level + 1));
stage.addEventListener('click', (e) => { const t = e.target.closest('[data-act]'); if (t && !(t.tagName === 'INPUT' && t.type !== 'checkbox')) { if (t.tagName === 'INPUT') return; const f = ACT[t.dataset.act]; if (f) f(t); } });
stage.addEventListener('change', (e) => { const t = e.target; if (t.tagName === 'INPUT' && t.type === 'checkbox' && t.dataset.act) ACT[t.dataset.act](t); });
stage.addEventListener('input', (e) => {
  const k = e.target.dataset && e.target.dataset.bind;
  if (k) { const [o, f] = k.split('.'); ({ DH, CH })[o][f] = e.target.value; }
});
stage.addEventListener('keydown', (e) => { if (e.key === 'Enter' && e.target.dataset && e.target.dataset.enter) ACT[e.target.dataset.enter](e.target); });
document.addEventListener('keydown', (e) => {
  if (/INPUT|SELECT|TEXTAREA/.test(e.target.tagName)) return;
  if (e.key === 'ArrowRight') go(S.level + 1); else if (e.key === 'ArrowLeft') go(S.level - 1);
});
draw();
