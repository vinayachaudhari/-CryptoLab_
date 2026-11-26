#include "api.h"

#include "aes.h"
#include "dh.h"
#include "des.h"
#include "json.h"
#include "sha256.h"

namespace cl {

static std::string err(const std::string& m) { return J::Obj().str("error", m).dump(); }

static std::string hex32(uint32_t w) {
    uint8_t b[4] = {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w};
    return to_hex(b, 4);
}

static J::Obj pow_json(u64 base, u64 exp, u64 mod) {
    PowResult pr = powmod_steps(base, exp, mod);
    J::Arr bits, steps;
    for (int b : pr.bits) bits.num(b);
    for (auto& s : pr.steps)
        steps.obj(J::Obj().num("bit_index", s.bit_index).num("bit", s.bit).str("op", s.op).u64("value", s.value));
    return J::Obj().u64("base", base).u64("exp", exp).u64("mod", mod).u64("result", pr.result)
                   .arr("bits", bits).arr("steps", steps);
}

static bool check_params(u64 p, u64 g, std::string& e) {
    if (!is_prime(p)) { e = "p must be prime"; return false; }
    if (p < 5) { e = "p must be at least 5"; return false; }
    if (g < 2 || g >= p) { e = "g must satisfy 2 <= g < p"; return false; }
    return true;
}

static const char* gen_str(GenCheck c) {
    return c == GenCheck::Yes ? "yes" : c == GenCheck::No ? "no" : "unknown";
}

static J::Obj kdf_json(u64 secret) {
    auto digest = sha256(std::to_string(secret));
    auto key = derive_aes_key(secret);
    return J::Obj().str("input", std::to_string(secret)).str("sha256_hex", to_hex(digest.data(), 32))
                   .str("aes_key_hex", to_hex(key.data(), 16));
}

std::string api_kdf(u64 s) { return kdf_json(s).dump(); }

std::string api_dh(u64 p, u64 g, u64 a, u64 b) {
    std::string e;
    if (!check_params(p, g, e)) return err(e);
    if (a < 2 || a > p - 2 || b < 2 || b > p - 2) return err("private keys must satisfy 2 <= key <= p-2");

    J::Obj alice = pow_json(g, a, p), bob = pow_json(g, b, p);
    u64 A = powmod(g, a, p), B = powmod(g, b, p);
    J::Obj alice_secret = pow_json(B, a, p), bob_secret = pow_json(A, b, p);
    u64 sa = powmod(B, a, p), sb = powmod(A, b, p);

    return J::Obj()
        .u64("p", p).u64("g", g)
        .str("g_is_generator", gen_str(is_generator(g, p)))
        .u64("alice_private", a).u64("bob_private", b)
        .u64("alice_public", A).u64("bob_public", B)
        .obj("alice_public_calc", alice).obj("bob_public_calc", bob)
        .obj("alice_secret_calc", alice_secret).obj("bob_secret_calc", bob_secret)
        .u64("alice_secret", sa).u64("bob_secret", sb)
        .boolean("match", sa == sb)
        .obj("kdf", kdf_json(sa))
        .dump();
}

std::string api_mitm(u64 p, u64 g, u64 a, u64 b, u64 m) {
    std::string e;
    if (!check_params(p, g, e)) return err(e);
    if (a < 2 || a > p - 2 || b < 2 || b > p - 2 || m < 2 || m > p - 2)
        return err("private keys must satisfy 2 <= key <= p-2");
    u64 A = powmod(g, a, p), B = powmod(g, b, p), M = powmod(g, m, p);
    u64 k1_alice = powmod(M, a, p);    // Alice thinks M is Bob's public value
    u64 k1_mallory = powmod(A, m, p);
    u64 k2_bob = powmod(M, b, p);      // Bob thinks M is Alice's public value
    u64 k2_mallory = powmod(B, m, p);
    J::Arr wire;
    wire.obj(J::Obj().str("from", "Alice").str("to", "Bob").str("intercepted_by", "Mallory").u64("sent", A).u64("delivered", M));
    wire.obj(J::Obj().str("from", "Bob").str("to", "Alice").str("intercepted_by", "Mallory").u64("sent", B).u64("delivered", M));
    return J::Obj()
        .u64("p", p).u64("g", g)
        .u64("alice_public", A).u64("bob_public", B).u64("mallory_public", M)
        .arr("wire", wire)
        .u64("k1_alice", k1_alice).u64("k1_mallory", k1_mallory)
        .u64("k2_bob", k2_bob).u64("k2_mallory", k2_mallory)
        .boolean("alice_mallory_match", k1_alice == k1_mallory)
        .boolean("bob_mallory_match", k2_bob == k2_mallory)
        .boolean("alice_bob_keys_differ", k1_alice != k2_bob)
        .obj("kdf_k1", kdf_json(k1_alice)).obj("kdf_k2", kdf_json(k2_bob))
        .dump();
}

std::string api_bsgs(u64 p, u64 g, u64 y) {
    BsgsResult r = bsgs(g, y, p);
    if (!r.error.empty() && !r.found) return err(r.error);
    return J::Obj().u64("p", p).u64("g", g).u64("y", y).boolean("found", r.found).u64("x", r.x)
        .u64("block_size", r.m).u64("baby_steps", r.baby_steps).u64("giant_steps", r.giant_steps)
        .u64("brute_force_worst_case", p - 1).dump();
}

static std::string trace_json(const std::vector<Trace>& tr) {
    J::Arr a;
    for (auto& t : tr) {
        J::Obj o;
        o.num("round", t.round).str("op", t.op).str("state", to_hex(t.state));
        if (t.has_key) o.str("round_key", to_hex(t.round_key));
        a.obj(o);
    }
    return a.dump();
}

static std::string schedule_json(const KeySchedule& ks) {
    J::Arr rk, steps;
    for (auto& k : ks.round_keys) rk.str(to_hex(k));
    for (auto& s : ks.steps) {
        J::Obj o;
        o.num("index", s.index).str("note", s.note).str("prev", hex32(s.prev));
        if (s.index % 4 == 0) o.str("rot", hex32(s.rot)).str("sub", hex32(s.sub)).str("rcon", hex32(s.rcon));
        o.str("word", hex32(s.word));
        steps.obj(o);
    }
    return J::Obj().arr("round_keys", rk).arr("steps", steps).dump();
}

std::string api_aes_block(bool encrypt, const std::string& key_hex, const std::string& block_hex) {
    Block key, in;
    if (!block_from_hex(key_hex, key)) return err("key must be 32 hex characters (16 bytes)");
    if (!block_from_hex(block_hex, in)) return err("block must be 32 hex characters (16 bytes)");
    KeySchedule ks = expand_key(key);
    std::vector<Trace> tr;
    Block out = encrypt ? encrypt_block(in, ks, &tr) : decrypt_block(in, ks, &tr);
    return J::Obj().str("direction", encrypt ? "encrypt" : "decrypt")
        .str("key", to_hex(key)).str("input", to_hex(in)).str("output", to_hex(out))
        .raw("key_schedule", schedule_json(ks)).raw("trace", trace_json(tr)).dump();
}

static std::string blocks_json(const std::vector<MsgBlock>& bl) {
    J::Arr a;
    for (auto& b : bl)
        a.obj(J::Obj().str("input", to_hex(b.input)).str("mixed", to_hex(b.mixed)).str("output", to_hex(b.output)));
    return a.dump();
}

std::string api_aes_message(bool encrypt, const std::string& mode, const std::string& key_hex,
                            const std::string& iv_hex, const std::string& input) {
    Block key, iv{};
    if (!block_from_hex(key_hex, key)) return err("key must be 32 hex characters (16 bytes)");
    Mode m;
    if (mode == "ecb") m = Mode::ECB;
    else if (mode == "cbc") m = Mode::CBC;
    else return err("mode must be 'ecb' or 'cbc'");
    if (m == Mode::CBC && !block_from_hex(iv_hex, iv)) return err("iv must be 32 hex characters (16 bytes)");

    std::vector<MsgBlock> blocks;
    if (encrypt) {
        std::vector<uint8_t> plain(input.begin(), input.end());
        auto c = encrypt_message(plain, key, m, iv, &blocks);
        return J::Obj().str("direction", "encrypt").str("mode", mode).str("ciphertext_hex", to_hex(c))
            .raw("blocks", blocks_json(blocks)).dump();
    }
    std::vector<uint8_t> cipher, plain;
    if (!from_hex(input, cipher)) return err("ciphertext is not valid hex");
    if (!decrypt_message(cipher, key, m, iv, plain, &blocks))
        return err("decryption failed: bad length or padding (wrong key/IV?)");
    return J::Obj().str("direction", "decrypt").str("mode", mode)
        .str("plaintext", std::string(plain.begin(), plain.end())).str("plaintext_hex", to_hex(plain))
        .raw("blocks", blocks_json(blocks)).dump();
}

// ---------- Attack and lab helpers ----------

// Eve sees p, g, A, B. For a small p she solves the discrete log of A
// (baby-step giant-step), recovers Alice's secret and computes the shared key.
std::string api_eve_crack(u64 p, u64 g, u64 A, u64 B) {
    std::string e;
    if (!check_params(p, g, e)) return err(e);
    BsgsResult r = bsgs(g, A, p);
    if (!r.found) {
        return err(r.error.empty() ? "Eve could not recover the private key" : r.error +
                   ". Real Diffie-Hellman uses 2048-bit primes, far beyond any such attack.");
    }
    u64 secret = powmod(B, r.x, p);
    return J::Obj().u64("p", p).u64("g", g).u64("A", A).u64("B", B)
        .u64("recovered_private", r.x).boolean("verified", powmod(g, r.x, p) == A)
        .u64("shared_secret", secret).obj("kdf", kdf_json(secret))
        .u64("baby_steps", r.baby_steps).u64("giant_steps", r.giant_steps)
        .u64("brute_force_worst_case", p - 1).dump();
}

static int popcount8(uint8_t x) { int n = 0; while (x) { n += x & 1; x >>= 1; } return n; }

// Flip one bit of the plaintext (target="plaintext") or key (target="key"),
// then compare the two encryptions round by round (avalanche effect).
std::string api_avalanche(const std::string& key_hex, const std::string& plain_hex,
                          const std::string& target, int bit) {
    Block key, pt;
    if (!block_from_hex(key_hex, key)) return err("key must be 32 hex characters (16 bytes)");
    if (!block_from_hex(plain_hex, pt)) return err("plaintext must be 32 hex characters (16 bytes)");
    if (bit < 0 || bit > 127) return err("bit must be between 0 and 127");
    if (target != "plaintext" && target != "key") return err("target must be 'plaintext' or 'key'");
    Block key2 = key, pt2 = pt;
    if (target == "key") key2[bit / 8] ^= (uint8_t)(0x80 >> (bit % 8));
    else pt2[bit / 8] ^= (uint8_t)(0x80 >> (bit % 8));

    std::vector<Trace> ta, tb;
    Block ca = encrypt_block(pt, expand_key(key), &ta);
    Block cb = encrypt_block(pt2, expand_key(key2), &tb);

    J::Arr rounds;
    for (size_t i = 0; i < ta.size(); i++) {
        if (ta[i].op != "AddRoundKey") continue;   // one snapshot at the end of every round
        int d = 0;
        for (int k = 0; k < 16; k++) d += popcount8(ta[i].state[k] ^ tb[i].state[k]);
        rounds.obj(J::Obj().num("round", ta[i].round).str("state_a", to_hex(ta[i].state))
                       .str("state_b", to_hex(tb[i].state)).num("diff_bits", d));
    }
    int total = 0;
    J::Arr diffmap;
    for (int k = 0; k < 16; k++) {
        total += popcount8(ca[k] ^ cb[k]);
        diffmap.num(ca[k] ^ cb[k]);
    }
    return J::Obj().str("target", target).num("bit", bit)
        .str("key_a", to_hex(key)).str("key_b", to_hex(key2))
        .str("plain_a", to_hex(pt)).str("plain_b", to_hex(pt2))
        .str("cipher_a", to_hex(ca)).str("cipher_b", to_hex(cb))
        .num("total_diff_bits", total).arr("cipher_xor_bytes", diffmap).arr("rounds", rounds).dump();
}

// Encrypt raw image bytes with ECB and CBC (no padding is returned) so the UI
// can show why ECB leaks structure.
std::string api_ecb_image(const std::string& pixels_hex, const std::string& key_hex, const std::string& iv_hex) {
    Block key, iv;
    if (!block_from_hex(key_hex, key)) return err("key must be 32 hex characters (16 bytes)");
    if (!block_from_hex(iv_hex, iv)) return err("iv must be 32 hex characters (16 bytes)");
    std::vector<uint8_t> px;
    if (!from_hex(pixels_hex, px) || px.empty()) return err("pixels must be non-empty hex");
    auto ecb = encrypt_message(px, key, Mode::ECB, iv);
    auto cbc = encrypt_message(px, key, Mode::CBC, iv);
    ecb.resize(px.size());
    cbc.resize(px.size());
    return J::Obj().num("length", (long long)px.size()).str("ecb_hex", to_hex(ecb)).str("cbc_hex", to_hex(cbc)).dump();
}


// ---------- DES (Feistel) ----------

static std::string hex_n(uint64_t v, int digits) {
    static const char* d = "0123456789abcdef";
    std::string o(digits, '0');
    for (int i = digits - 1; i >= 0; i--) { o[i] = d[v & 15]; v >>= 4; }
    return o;
}

static bool hex64(const std::string& h, uint64_t& out) {
    if (h.size() != 16) return false;
    uint64_t v = 0;
    for (char c : h) {
        int x = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (x < 0) return false;
        v = (v << 4) | (uint64_t)x;
    }
    out = v;
    return true;
}

std::string api_des_block(bool encrypt, const std::string& key_hex, const std::string& block_hex) {
    uint64_t key, in;
    if (!hex64(key_hex, key)) return err("DES key must be 16 hex characters (8 bytes)");
    if (!hex64(block_hex, in)) return err("block must be 16 hex characters (8 bytes)");
    DesTrace tr;
    uint64_t out = des_crypt(in, key, encrypt, &tr);
    J::Arr rounds;
    for (auto& r : tr.rounds)
        rounds.obj(J::Obj().num("round", r.round).str("L", hex_n(r.L, 8)).str("R", hex_n(r.R, 8))
                       .str("subkey", hex_n(r.subkey, 12)).str("expanded", hex_n(r.expanded, 12))
                       .str("xored", hex_n(r.xored, 12)).str("f", hex_n(r.f, 8)));
    return J::Obj().str("direction", encrypt ? "encrypt" : "decrypt").str("key", hex_n(key, 16))
        .str("input", hex_n(in, 16)).str("output", hex_n(out, 16)).str("after_ip", hex_n(tr.after_ip, 16))
        .str("preoutput", hex_n(tr.preoutput, 16)).arr("rounds", rounds).dump();
}

}  // namespace cl
