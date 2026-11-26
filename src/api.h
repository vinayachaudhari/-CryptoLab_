// JSON-returning facade over the crypto core. The web server (Phase 2) only has
// to map HTTP routes to these functions. Every function returns a JSON string;
// on bad input it returns {"error": "..."}. 64-bit numbers are JSON strings.
#pragma once
#include <cstdint>
#include <string>

namespace cl {

std::string api_dh(uint64_t p, uint64_t g, uint64_t a, uint64_t b);
std::string api_mitm(uint64_t p, uint64_t g, uint64_t a, uint64_t b, uint64_t m);
std::string api_bsgs(uint64_t p, uint64_t g, uint64_t y);
std::string api_kdf(uint64_t shared_secret);

// Single 16-byte block with the full round-by-round trace and key expansion.
std::string api_aes_block(bool encrypt, const std::string& key_hex, const std::string& block_hex);

// Whole message. mode = "ecb" | "cbc". Encrypt: `input` is UTF-8 text.
// Decrypt: `input` is ciphertext hex. iv_hex is ignored for ECB.
std::string api_aes_message(bool encrypt, const std::string& mode, const std::string& key_hex,
                            const std::string& iv_hex, const std::string& input);

// Eve breaks a small-prime exchange with baby-step giant-step.
std::string api_eve_crack(uint64_t p, uint64_t g, uint64_t A, uint64_t B);

// Avalanche effect: flip one bit of plaintext or key and compare every round.
std::string api_avalanche(const std::string& key_hex, const std::string& plain_hex,
                          const std::string& target, int bit);

// Encrypt raw pixel bytes with ECB and CBC for the "penguin" demo.
std::string api_ecb_image(const std::string& pixels_hex, const std::string& key_hex,
                          const std::string& iv_hex);

// DES block (8 bytes, hex) with all 16 Feistel rounds.
std::string api_des_block(bool encrypt, const std::string& key_hex, const std::string& block_hex);

}  // namespace cl
