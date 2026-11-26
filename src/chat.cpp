#include "chat.h"

#include <random>

#include "json.h"
#include "params.h"
#include "sha256.h"

using namespace cl;

static std::string err(const std::string& m) { return J::Obj().str("error", m).dump(); }

static Block random_block() {
    static std::random_device rd;
    Block b;
    for (auto& x : b) x = (uint8_t)(rd() & 0xff);
    return b;
}

static Block key_from_secret(u64 s) {
    auto k = derive_aes_key(s);
    Block b;
    for (int i = 0; i < 16; i++) b[i] = k[i];
    return b;
}

static std::string text_of(const std::vector<uint8_t>& v) { return std::string(v.begin(), v.end()); }

std::string ChatManager::start(const http::Params& pr) {
    std::string e;
    u64 p, g, a, b, m = 0;
    if (!get_u64(pr, "p", p, e) || !get_u64(pr, "g", g, e) || !get_u64(pr, "a", a, e) || !get_u64(pr, "b", b, e)) return err(e);
    bool mitm = get_str(pr, "mitm") == "1";
    if (mitm && !get_u64(pr, "m", m, e)) return err(e);
    std::string mode = get_str(pr, "mode", "cbc");
    if (mode != "ecb" && mode != "cbc") return err("mode must be 'ecb' or 'cbc'");
    if (!is_prime(p) || p < 5) return err("p must be a prime of at least 5");
    if (g < 2 || g >= p) return err("g must satisfy 2 <= g < p");
    if (a < 2 || a > p - 2 || b < 2 || b > p - 2 || (mitm && (m < 2 || m > p - 2)))
        return err("private keys must satisfy 2 <= key <= p-2");

    Session s;
    s.p = p; s.g = g; s.mitm = mitm;
    s.mode = mode == "ecb" ? Mode::ECB : Mode::CBC;
    u64 A = powmod(g, a, p), B = powmod(g, b, p), M = mitm ? powmod(g, m, p) : 0;
    u64 secret_alice, secret_bob;
    if (mitm) {                              // each side unknowingly agrees a key with Mallory
        secret_alice = powmod(M, a, p);
        secret_bob = powmod(M, b, p);
    } else {
        secret_alice = powmod(B, a, p);
        secret_bob = powmod(A, b, p);
    }
    s.key_alice = key_from_secret(secret_alice);
    s.key_bob = key_from_secret(secret_bob);

    long id = store_.next_id("sessions");
    sessions_[id] = s;

    // Database rows: public data only. No private keys, no shared secrets, no AES keys.
    store_.insert("sessions", J::Obj().num("id", id).u64("p", p).u64("g", g).u64("alice_public", A).u64("bob_public", B)
                                  .str("mode", mode).boolean("mitm", mitm).dump());
    store_.insert("users", J::Obj().num("id", store_.next_id("users")).num("session", id).str("name", "Alice").u64("public_value", A).dump());
    store_.insert("users", J::Obj().num("id", store_.next_id("users")).num("session", id).str("name", "Bob").u64("public_value", B).dump());

    J::Arr wire;
    if (mitm) {
        wire.obj(J::Obj().str("from", "Alice").str("to", "Bob").u64("sent", A).u64("delivered", M).str("note", "Mallory replaces A with M"));
        wire.obj(J::Obj().str("from", "Bob").str("to", "Alice").u64("sent", B).u64("delivered", M).str("note", "Mallory replaces B with M"));
    } else {
        wire.obj(J::Obj().str("from", "Alice").str("to", "Bob").u64("sent", A).u64("delivered", A).str("note", ""));
        wire.obj(J::Obj().str("from", "Bob").str("to", "Alice").u64("sent", B).u64("delivered", B).str("note", ""));
    }
    J::Obj o;
    o.num("session", id).u64("p", p).u64("g", g).str("mode", mode).boolean("mitm", mitm)
     .u64("alice_public", A).u64("bob_public", B).arr("wire", wire)
     .u64("alice_secret", secret_alice).u64("bob_secret", secret_bob)
     .str("alice_key_hex", to_hex(s.key_alice)).str("bob_key_hex", to_hex(s.key_bob))
     .boolean("keys_equal", s.key_alice == s.key_bob);
    if (mitm) o.u64("mallory_public", M);
    return o.dump();
}

std::string ChatManager::send(const http::Params& pr) {
    std::string e;
    u64 sid;
    if (!get_u64(pr, "session", sid, e)) return err(e);
    auto it = sessions_.find((long)sid);
    if (it == sessions_.end()) return err("unknown session: start a new chat first (sessions live in memory)");
    Session& s = it->second;
    std::string from = get_str(pr, "from"), text = get_str(pr, "text"), tamper = get_str(pr, "tamper");
    if (from != "alice" && from != "bob") return err("from must be 'alice' or 'bob'");
    if (text.empty()) return err("message is empty");
    if (text.size() > 2000) return err("message too long (max 2000 characters)");

    bool a2b = from == "alice";
    const Block& key_sender = a2b ? s.key_alice : s.key_bob;
    const Block& key_receiver = a2b ? s.key_bob : s.key_alice;
    std::string sender_name = a2b ? "Alice" : "Bob", receiver_name = a2b ? "Bob" : "Alice";

    auto enc = [&](const std::string& t, const Block& k, Block& iv) {
        iv = random_block();
        return encrypt_message(std::vector<uint8_t>(t.begin(), t.end()), k, s.mode, iv);
    };
    auto store_msg = [&](const std::string& f, const std::string& t, const Block& iv, const std::vector<uint8_t>& c) {
        store_.insert("messages", J::Obj().num("id", store_.next_id("messages")).num("session", (long long)sid)
                                      .str("from", f).str("to", t).str("iv", s.mode == Mode::CBC ? to_hex(iv) : "")
                                      .str("ciphertext", to_hex(c)).dump());
    };

    Block iv1, iv2;
    std::vector<uint8_t> c1 = enc(text, key_sender, iv1);
    J::Arr legs;
    J::Obj o;
    o.num("session", (long long)sid).str("from", sender_name).str("to", receiver_name).str("text", text);

    std::vector<uint8_t> deliver = c1;
    Block deliver_iv = iv1;
    if (!s.mitm) {
        store_msg(sender_name, receiver_name, iv1, c1);
        legs.obj(J::Obj().str("from", sender_name).str("to", receiver_name).str("iv", to_hex(iv1)).str("ciphertext_hex", to_hex(c1)));
    } else {
        store_msg(sender_name, "Mallory", iv1, c1);
        legs.obj(J::Obj().str("from", sender_name).str("to", "Mallory").str("iv", to_hex(iv1)).str("ciphertext_hex", to_hex(c1)));
        // Mallory decrypts with the key she shares with the sender, then re-encrypts for the receiver.
        std::vector<uint8_t> read;
        bool ok = decrypt_message(c1, key_sender, s.mode, iv1, read);
        std::string mallory_read = ok ? text_of(read) : "";
        std::string forward = (!tamper.empty()) ? tamper : mallory_read;
        deliver = enc(forward, key_receiver, iv2);
        deliver_iv = iv2;
        store_msg("Mallory", receiver_name, iv2, deliver);
        legs.obj(J::Obj().str("from", "Mallory").str("to", receiver_name).str("iv", to_hex(iv2)).str("ciphertext_hex", to_hex(deliver)));
        o.str("mallory_read", mallory_read).boolean("tampered", !tamper.empty());
    }
    std::vector<uint8_t> got;
    bool ok = decrypt_message(deliver, key_receiver, s.mode, deliver_iv, got);
    o.arr("legs", legs).str("received", ok ? text_of(got) : "(decryption failed)");
    return o.dump();
}
