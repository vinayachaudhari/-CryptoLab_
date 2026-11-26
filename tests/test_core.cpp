// Self-checking tests: known-answer vectors from FIPS-197, FIPS 180-4 and NIST SP 800-38A.
#include <cstdio>
#include <string>

#include "../src/aes.h"
#include "../src/api.h"
#include "../src/dh.h"
#include "../src/sha256.h"

#include "../src/des.h"

using namespace cl;

static int failed = 0, passed = 0;
#define CHECK(cond, name)                                  \
    do {                                                   \
        if (cond) { passed++; }                            \
        else { failed++; printf("FAIL: %s\n", name); }     \
    } while (0)

static Block B(const char* hex) { Block b; block_from_hex(hex, b); return b; }
static std::string H(const std::array<uint8_t, 32>& d) { return to_hex(d.data(), 32); }

int main() {
    // ---- DES (classic worked example + NIST variable-plaintext vector) ----
    CHECK(des_crypt(0x0123456789ABCDEFULL, 0x133457799BBCDFF1ULL, true) == 0x85E813540F0AB405ULL, "DES encrypt known answer");
    CHECK(des_crypt(0x85E813540F0AB405ULL, 0x133457799BBCDFF1ULL, false) == 0x0123456789ABCDEFULL, "DES decrypt known answer");
    CHECK(des_crypt(0x8000000000000000ULL, 0x0101010101010101ULL, true) == 0x95F8A5E5DD31D900ULL, "DES NIST vector (plain 8000..)");
    CHECK(des_crypt(0x0000000000000000ULL, 0x8001010101010101ULL, true) == 0x95A8D72813DAA94DULL, "DES NIST vector (key 8001..)");

    // ---- S-box (generated) ----
    CHECK(sbox(0x00) == 0x63 && sbox(0x01) == 0x7c && sbox(0x53) == 0xed && sbox(0xff) == 0x16, "sbox known values");
    bool inv_ok = true;
    for (int i = 0; i < 256; i++) inv_ok &= inv_sbox(sbox((uint8_t)i)) == i;
    CHECK(inv_ok, "inv_sbox inverts sbox");

    // ---- AES-128 FIPS-197 Appendix B ----
    {
        Block key = B("2b7e151628aed2a6abf7158809cf4f3c"), pt = B("3243f6a8885a308d313198a2e0370734");
        KeySchedule ks = expand_key(key);
        CHECK(to_hex(ks.round_keys[1]) == "a0fafe1788542cb123a339392a6c7605", "FIPS-197 B round key 1");
        CHECK(to_hex(ks.round_keys[10]) == "d014f9a8c9ee2589e13f0cc8b6630ca6", "FIPS-197 B round key 10");
        std::vector<Trace> tr;
        Block ct = encrypt_block(pt, ks, &tr);
        CHECK(to_hex(ct) == "3925841d02dc09fbdc118597196a0b32", "FIPS-197 B ciphertext");
        CHECK(to_hex(tr[1].state) == "193de3bea0f4e22b9ac68d2ae9f84808", "FIPS-197 B state after initial AddRoundKey");
        CHECK(tr.size() == 1 + 1 + 9 * 4 + 3, "trace length (input + 1 + 9 full rounds + final round)");
        CHECK(to_hex(decrypt_block(ct, ks)) == to_hex(pt), "FIPS-197 B decrypt");
    }
    // ---- AES-128 FIPS-197 Appendix C.1 ----
    {
        Block key = B("000102030405060708090a0b0c0d0e0f"), pt = B("00112233445566778899aabbccddeeff");
        KeySchedule ks = expand_key(key);
        Block ct = encrypt_block(pt, ks);
        CHECK(to_hex(ct) == "69c4e0d86a7b0430d8cdb78070b4c55a", "FIPS-197 C.1 ciphertext");
        CHECK(to_hex(decrypt_block(ct, ks)) == to_hex(pt), "FIPS-197 C.1 decrypt");
    }
    // ---- Modes: NIST SP 800-38A (first block; our PKCS7 adds one extra block) ----
    {
        Block key = B("2b7e151628aed2a6abf7158809cf4f3c"), iv = B("000102030405060708090a0b0c0d0e0f");
        Block pb = B("6bc1bee22e409f96e93d7e117393172a");
        std::vector<uint8_t> pt(pb.begin(), pb.end());
        auto ecb = encrypt_message(pt, key, Mode::ECB, iv);
        auto cbc = encrypt_message(pt, key, Mode::CBC, iv);
        CHECK(ecb.size() == 32 && cbc.size() == 32, "PKCS7 adds a full block when input is block-aligned");
        CHECK(to_hex(ecb.data(), 16) == "3ad77bb40d7a3660a89ecaf32466ef97", "SP800-38A ECB block 1");
        CHECK(to_hex(cbc.data(), 16) == "7649abac8119b246cee98e9b12e9197d", "SP800-38A CBC block 1");
        std::vector<uint8_t> back;
        CHECK(decrypt_message(ecb, key, Mode::ECB, iv, back) && back == pt, "ECB round trip");
        CHECK(decrypt_message(cbc, key, Mode::CBC, iv, back) && back == pt, "CBC round trip");

        std::string msg = "Hello Bob, this message is longer than one AES block!";
        std::vector<uint8_t> m(msg.begin(), msg.end());
        auto c2 = encrypt_message(m, key, Mode::CBC, iv);
        CHECK(decrypt_message(c2, key, Mode::CBC, iv, back) && std::string(back.begin(), back.end()) == msg, "CBC long message round trip");
        Block wrong = key; wrong[0] ^= 1;
        std::vector<uint8_t> junk;
        bool ok = decrypt_message(c2, wrong, Mode::CBC, iv, junk);
        CHECK(!ok || std::string(junk.begin(), junk.end()) != msg, "wrong key does not recover plaintext");

        // ECB leaks repetition, CBC does not.
        std::vector<uint8_t> rep(32, 'A');
        auto e = encrypt_message(rep, key, Mode::ECB, iv), cb = encrypt_message(rep, key, Mode::CBC, iv);
        CHECK(std::equal(e.begin(), e.begin() + 16, e.begin() + 16), "ECB: identical blocks give identical ciphertext");
        CHECK(!std::equal(cb.begin(), cb.begin() + 16, cb.begin() + 16), "CBC: identical blocks give different ciphertext");
    }
    // ---- SHA-256 ----
    CHECK(H(sha256("")) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "SHA-256 empty");
    CHECK(H(sha256("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 abc");
    CHECK(H(sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "SHA-256 two-block message");
    CHECK(derive_aes_key(18).size() == 16, "KDF returns 16 bytes");

    // ---- Diffie-Hellman ----
    CHECK(powmod(5, 4, 23) == 4 && powmod(5, 3, 23) == 10 && powmod(10, 4, 23) == 18, "DH p=23 g=5 worked example");
    CHECK(powmod(2, 1000, 1000000007ULL) == 688423210ULL, "powmod known value");
    CHECK(powmod(5, 12345678901234ULL, 2305843009213693951ULL) == powmod(5, 12345678901234ULL % 2305843009213693950ULL, 2305843009213693951ULL), "powmod Fermat reduction (2^61-1)");
    {
        PowResult r = powmod_steps(5, 13, 23);  // 13 = 1101b
        CHECK(r.result == powmod(5, 13, 23) && r.bits == std::vector<int>({1, 1, 0, 1}), "powmod_steps bits/result");
        CHECK(r.steps.front().op == "start" && r.steps.size() == 1 + 2 * 3 - 1, "powmod_steps step count");
    }
    CHECK(is_prime(23) && !is_prime(21) && is_prime(2305843009213693951ULL) && !is_prime(2305843009213693953ULL), "Miller-Rabin");
    CHECK(is_prime(18446744073709551557ULL), "Miller-Rabin largest 64-bit prime");
    CHECK(is_generator(5, 23) == GenCheck::Yes && is_generator(2, 23) == GenCheck::No && is_generator(7, 23) == GenCheck::Yes, "is_generator p=23");
    CHECK(mulmod(18446744073709551557ULL - 1, 18446744073709551557ULL - 1, 18446744073709551557ULL) == 1, "mulmod near 2^64");
    {
        BsgsResult r = bsgs(5, 8, 23);
        CHECK(r.found && powmod(5, r.x, 23) == 8, "BSGS small");
        BsgsResult big = bsgs(5, powmod(5, 123456789, 1000000007ULL), 1000000007ULL);
        CHECK(big.found && powmod(5, big.x, 1000000007ULL) == powmod(5, 123456789, 1000000007ULL), "BSGS p ~ 10^9");
        CHECK(!bsgs(5, 8, 2305843009213693951ULL).found, "BSGS refuses huge p");
    }
    // ---- API layer ----
    {
        std::string j = api_dh(23, 5, 4, 3);
        CHECK(j.find("\"alice_public\":\"4\"") != std::string::npos && j.find("\"bob_public\":\"10\"") != std::string::npos &&
                  j.find("\"alice_secret\":\"18\"") != std::string::npos && j.find("\"match\":true") != std::string::npos,
              "api_dh p=23 example");
        CHECK(api_dh(24, 5, 4, 3).find("error") != std::string::npos, "api_dh rejects non-prime p");
        CHECK(api_dh(23, 5, 1, 3).find("error") != std::string::npos, "api_dh rejects weak private key");
        std::string m = api_mitm(23, 5, 6, 15, 13);
        CHECK(m.find("\"alice_mallory_match\":true") != std::string::npos && m.find("\"bob_mallory_match\":true") != std::string::npos, "MITM: Mallory shares a key with each side");
        CHECK(api_aes_block(true, "zz", "00").find("error") != std::string::npos, "api_aes_block rejects bad hex");
        std::string e = api_aes_message(true, "cbc", "2b7e151628aed2a6abf7158809cf4f3c", "000102030405060708090a0b0c0d0e0f", "hi \"quote\"");
        CHECK(e.find("ciphertext_hex") != std::string::npos, "api_aes_message encrypts");
    }

    printf("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
