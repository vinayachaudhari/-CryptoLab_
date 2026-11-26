#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cl {

// SHA-256 implemented from scratch (FIPS 180-4). Used by the key derivation.
std::array<uint8_t, 32> sha256(const uint8_t* data, size_t len);
std::array<uint8_t, 32> sha256(const std::string& s);

// KDF used by CryptoLab: AES-128 key = first 16 bytes of SHA-256(decimal string
// of the DH shared secret). Educational only -- real systems use HKDF.
std::array<uint8_t, 16> derive_aes_key(uint64_t shared_secret);

}  // namespace cl
