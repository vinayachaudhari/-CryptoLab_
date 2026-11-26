// DES (FIPS 46-3), written from scratch for teaching. DES is broken for real use
// (56-bit key); it is here to show the Feistel structure and why AES replaced it.
#pragma once
#include <cstdint>
#include <vector>

namespace cl {

struct DesRound {
    int round;           // 1..16
    uint32_t L, R;       // halves AFTER this round
    uint64_t subkey;     // 48-bit round key K_round
    uint64_t expanded;   // E(R_before): 48 bits
    uint64_t xored;      // E(R_before) xor K_round: 48 bits
    uint32_t f;          // f(R_before, K_round): 32 bits after S-boxes and P
};

struct DesTrace {
    uint64_t after_ip = 0;           // block after the initial permutation (L0 | R0)
    std::vector<DesRound> rounds;    // 16 rounds (for decryption the subkeys run in reverse)
    uint64_t preoutput = 0;          // R16 | L16 (halves swapped) before the final permutation
};

uint64_t des_crypt(uint64_t block, uint64_t key, bool encrypt, DesTrace* trace = nullptr);

}  // namespace cl
