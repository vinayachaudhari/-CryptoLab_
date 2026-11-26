#include "aes.h"

namespace cl {

// ---------- GF(2^8) arithmetic and S-box (generated, not typed in) ----------

static uint8_t gmul(uint8_t a, uint8_t b) {
    uint8_t p = 0;
    for (int i = 0; i < 8; i++) {
        if (b & 1) p ^= a;
        bool hi = a & 0x80;
        a <<= 1;
        if (hi) a ^= 0x1b;  // reduce by x^8 + x^4 + x^3 + x + 1
        b >>= 1;
    }
    return p;
}

static inline uint8_t rotl8(uint8_t x, int n) { return (uint8_t)((x << n) | (x >> (8 - n))); }

struct Tables {
    uint8_t s[256], inv[256];
    Tables() {
        for (int x = 0; x < 256; x++) {
            uint8_t b = 0;  // multiplicative inverse in GF(2^8); 0 maps to 0
            if (x) {
                for (int y = 1; y < 256; y++)
                    if (gmul((uint8_t)x, (uint8_t)y) == 1) { b = (uint8_t)y; break; }
            }
            uint8_t v = b ^ rotl8(b, 1) ^ rotl8(b, 2) ^ rotl8(b, 3) ^ rotl8(b, 4) ^ 0x63;
            s[x] = v;
            inv[v] = (uint8_t)x;
        }
    }
};
static const Tables& T() { static const Tables t; return t; }

uint8_t sbox(uint8_t x) { return T().s[x]; }
uint8_t inv_sbox(uint8_t x) { return T().inv[x]; }

// ---------- Key expansion ----------

static uint32_t sub_word(uint32_t w) {
    return (uint32_t)sbox((uint8_t)(w >> 24)) << 24 | (uint32_t)sbox((uint8_t)(w >> 16)) << 16 |
           (uint32_t)sbox((uint8_t)(w >> 8)) << 8 | (uint32_t)sbox((uint8_t)w);
}
static uint32_t rot_word(uint32_t w) { return (w << 8) | (w >> 24); }

KeySchedule expand_key(const Block& key) {
    KeySchedule ks;
    ks.words.resize(44);
    for (int i = 0; i < 4; i++)
        ks.words[i] = (uint32_t)key[4 * i] << 24 | (uint32_t)key[4 * i + 1] << 16 |
                      (uint32_t)key[4 * i + 2] << 8 | key[4 * i + 3];
    uint8_t rc = 1;
    for (int i = 4; i < 44; i++) {
        KeyStep st{};
        st.index = i;
        st.prev = ks.words[i - 1];
        uint32_t temp = st.prev;
        if (i % 4 == 0) {
            st.rot = rot_word(temp);
            st.sub = sub_word(st.rot);
            st.rcon = (uint32_t)rc << 24;
            temp = st.sub ^ st.rcon;
            rc = gmul(rc, 2);
            st.note = "RotWord, SubWord, XOR Rcon, XOR w[i-4]";
        } else {
            st.note = "XOR w[i-1] with w[i-4]";
        }
        ks.words[i] = ks.words[i - 4] ^ temp;
        st.word = ks.words[i];
        ks.steps.push_back(st);
    }
    for (int r = 0; r < 11; r++)
        for (int c = 0; c < 4; c++)
            for (int k = 0; k < 4; k++)
                ks.round_keys[r][4 * c + k] = (uint8_t)(ks.words[4 * r + c] >> (24 - 8 * k));
    return ks;
}

// ---------- Round transformations ----------

static void add_round_key(Block& s, const Block& k) { for (int i = 0; i < 16; i++) s[i] ^= k[i]; }
static void sub_bytes(Block& s) { for (auto& b : s) b = sbox(b); }
static void inv_sub_bytes(Block& s) { for (auto& b : s) b = inv_sbox(b); }

static void shift_rows(Block& s) {
    Block t = s;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) s[r + 4 * c] = t[r + 4 * ((c + r) % 4)];
}
static void inv_shift_rows(Block& s) {
    Block t = s;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) s[r + 4 * ((c + r) % 4)] = t[r + 4 * c];
}

static void mix_columns(Block& s) {
    for (int c = 0; c < 4; c++) {
        uint8_t a0 = s[4 * c], a1 = s[4 * c + 1], a2 = s[4 * c + 2], a3 = s[4 * c + 3];
        s[4 * c]     = gmul(a0, 2) ^ gmul(a1, 3) ^ a2 ^ a3;
        s[4 * c + 1] = a0 ^ gmul(a1, 2) ^ gmul(a2, 3) ^ a3;
        s[4 * c + 2] = a0 ^ a1 ^ gmul(a2, 2) ^ gmul(a3, 3);
        s[4 * c + 3] = gmul(a0, 3) ^ a1 ^ a2 ^ gmul(a3, 2);
    }
}
static void inv_mix_columns(Block& s) {
    for (int c = 0; c < 4; c++) {
        uint8_t a0 = s[4 * c], a1 = s[4 * c + 1], a2 = s[4 * c + 2], a3 = s[4 * c + 3];
        s[4 * c]     = gmul(a0, 14) ^ gmul(a1, 11) ^ gmul(a2, 13) ^ gmul(a3, 9);
        s[4 * c + 1] = gmul(a0, 9) ^ gmul(a1, 14) ^ gmul(a2, 11) ^ gmul(a3, 13);
        s[4 * c + 2] = gmul(a0, 13) ^ gmul(a1, 9) ^ gmul(a2, 14) ^ gmul(a3, 11);
        s[4 * c + 3] = gmul(a0, 11) ^ gmul(a1, 13) ^ gmul(a2, 9) ^ gmul(a3, 14);
    }
}

static void snap(std::vector<Trace>* t, int round, const char* op, const Block& s,
                 const Block* key = nullptr) {
    if (!t) return;
    Trace e;
    e.round = round;
    e.op = op;
    e.state = s;
    if (key) { e.has_key = true; e.round_key = *key; }
    t->push_back(e);
}

Block encrypt_block(const Block& in, const KeySchedule& ks, std::vector<Trace>* trace) {
    Block s = in;
    snap(trace, 0, "Input", s);
    add_round_key(s, ks.round_keys[0]);
    snap(trace, 0, "AddRoundKey", s, &ks.round_keys[0]);
    for (int r = 1; r <= 10; r++) {
        sub_bytes(s);   snap(trace, r, "SubBytes", s);
        shift_rows(s);  snap(trace, r, "ShiftRows", s);
        if (r != 10) { mix_columns(s); snap(trace, r, "MixColumns", s); }  // skipped in last round
        add_round_key(s, ks.round_keys[r]);
        snap(trace, r, "AddRoundKey", s, &ks.round_keys[r]);
    }
    return s;
}

Block decrypt_block(const Block& in, const KeySchedule& ks, std::vector<Trace>* trace) {
    Block s = in;
    snap(trace, 10, "Input", s);
    add_round_key(s, ks.round_keys[10]);
    snap(trace, 10, "AddRoundKey", s, &ks.round_keys[10]);
    for (int r = 9; r >= 0; r--) {
        inv_shift_rows(s); snap(trace, r, "InvShiftRows", s);
        inv_sub_bytes(s);  snap(trace, r, "InvSubBytes", s);
        add_round_key(s, ks.round_keys[r]);
        snap(trace, r, "AddRoundKey", s, &ks.round_keys[r]);
        if (r != 0) { inv_mix_columns(s); snap(trace, r, "InvMixColumns", s); }
    }
    return s;
}

// ---------- Padding and modes ----------

std::vector<uint8_t> pkcs7_pad(const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out = data;
    uint8_t pad = (uint8_t)(16 - data.size() % 16);  // 1..16, never 0
    out.insert(out.end(), pad, pad);
    return out;
}

bool pkcs7_unpad(std::vector<uint8_t>& data) {
    if (data.empty() || data.size() % 16) return false;
    uint8_t pad = data.back();
    if (pad < 1 || pad > 16 || pad > data.size()) return false;
    for (size_t i = data.size() - pad; i < data.size(); i++)
        if (data[i] != pad) return false;
    data.resize(data.size() - pad);
    return true;
}

std::vector<uint8_t> encrypt_message(const std::vector<uint8_t>& plain, const Block& key, Mode mode,
                                     const Block& iv, std::vector<MsgBlock>* blocks) {
    KeySchedule ks = expand_key(key);
    std::vector<uint8_t> padded = pkcs7_pad(plain), out;
    Block prev = iv;
    for (size_t off = 0; off < padded.size(); off += 16) {
        MsgBlock mb;
        for (int i = 0; i < 16; i++) mb.input[i] = padded[off + i];
        mb.mixed = mb.input;
        if (mode == Mode::CBC) for (int i = 0; i < 16; i++) mb.mixed[i] ^= prev[i];
        mb.output = encrypt_block(mb.mixed, ks);
        prev = mb.output;
        out.insert(out.end(), mb.output.begin(), mb.output.end());
        if (blocks) blocks->push_back(mb);
    }
    return out;
}

bool decrypt_message(const std::vector<uint8_t>& cipher, const Block& key, Mode mode, const Block& iv,
                     std::vector<uint8_t>& plain, std::vector<MsgBlock>* blocks) {
    if (cipher.empty() || cipher.size() % 16) return false;
    KeySchedule ks = expand_key(key);
    Block prev = iv;
    plain.clear();
    for (size_t off = 0; off < cipher.size(); off += 16) {
        MsgBlock mb;
        for (int i = 0; i < 16; i++) mb.input[i] = cipher[off + i];
        Block d = decrypt_block(mb.input, ks);
        mb.mixed = d;                                   // block cipher output before the CBC XOR
        mb.output = d;
        if (mode == Mode::CBC) for (int i = 0; i < 16; i++) mb.output[i] ^= prev[i];
        prev = mb.input;
        plain.insert(plain.end(), mb.output.begin(), mb.output.end());
        if (blocks) blocks->push_back(mb);
    }
    return pkcs7_unpad(plain);
}

}  // namespace cl
