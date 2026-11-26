#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "util.h"

namespace cl {

// State layout follows FIPS-197: byte i of the block sits at row (i % 4),
// column (i / 4), i.e. the 4x4 grid is filled column by column.

struct KeyStep {            // one row of the key-expansion table
    int index;              // word number i (4..43)
    std::string note;       // what was done
    uint32_t prev;          // w[i-1]
    uint32_t rot;           // RotWord(prev)   (only when i % 4 == 0)
    uint32_t sub;           // SubWord(rot)    (only when i % 4 == 0)
    uint32_t rcon;          // Rcon xor        (only when i % 4 == 0)
    uint32_t word;          // resulting w[i]
};

struct KeySchedule {
    std::array<Block, 11> round_keys;
    std::vector<uint32_t> words;     // w[0..43]
    std::vector<KeyStep> steps;      // for w[4..43]
};

struct Trace {                       // one state snapshot in the round-by-round view
    int round;                       // 0..10
    std::string op;                  // input, AddRoundKey, SubBytes, ShiftRows, MixColumns, ...
    Block state;                     // state AFTER the operation
    bool has_key = false;
    Block round_key{};               // for AddRoundKey
};

enum class Mode { ECB, CBC };

struct MsgBlock {
    Block input;      // plaintext block (encrypt) or ciphertext block (decrypt)
    Block mixed;      // after XOR with IV / previous ciphertext (CBC); same as input for ECB
    Block output;     // ciphertext block (encrypt) or plaintext block before unpadding (decrypt)
};

uint8_t sbox(uint8_t x);
uint8_t inv_sbox(uint8_t x);

KeySchedule expand_key(const Block& key);
Block encrypt_block(const Block& in, const KeySchedule& ks, std::vector<Trace>* trace = nullptr);
Block decrypt_block(const Block& in, const KeySchedule& ks, std::vector<Trace>* trace = nullptr);

std::vector<uint8_t> pkcs7_pad(const std::vector<uint8_t>& data);
bool pkcs7_unpad(std::vector<uint8_t>& data);

std::vector<uint8_t> encrypt_message(const std::vector<uint8_t>& plain, const Block& key, Mode mode,
                                     const Block& iv, std::vector<MsgBlock>* blocks = nullptr);
// Returns false if the ciphertext length or padding is invalid.
bool decrypt_message(const std::vector<uint8_t>& cipher, const Block& key, Mode mode, const Block& iv,
                     std::vector<uint8_t>& plain, std::vector<MsgBlock>* blocks = nullptr);

}  // namespace cl
