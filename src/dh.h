#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cl {

using u64 = uint64_t;

// (a * b) mod m without overflow. Uses __int128 on GCC/Clang/MinGW and a
// portable double-and-add fallback elsewhere (e.g. MSVC).
u64 mulmod(u64 a, u64 b, u64 m);
u64 powmod(u64 base, u64 exp, u64 mod);

// One line of the square-and-multiply table shown in the UI.
struct PowStep {
    int bit_index;      // position of the exponent bit being processed (MSB first)
    int bit;            // value of that bit
    std::string op;     // "start", "square" or "multiply"
    u64 value;          // running result after this operation
};

struct PowResult {
    u64 result;
    std::vector<int> bits;          // binary expansion of the exponent, MSB first
    std::vector<PowStep> steps;
};

PowResult powmod_steps(u64 base, u64 exp, u64 mod);

// Deterministic Miller-Rabin, correct for every 64-bit input.
bool is_prime(u64 n);

enum class GenCheck { Yes, No, Unknown };
// Is g a generator (primitive root) of the multiplicative group mod prime p?
// Factors p-1 by trial division (up to 10^7), so Unknown is possible for
// huge primes whose p-1 has two large prime factors.
GenCheck is_generator(u64 g, u64 p);

// Baby-step giant-step discrete log: find x with g^x = y (mod p).
struct BsgsResult {
    bool found = false;
    u64 x = 0;
    u64 m = 0;               // block size, ceil(sqrt(p-1))
    u64 baby_steps = 0;      // table entries built
    u64 giant_steps = 0;     // giant steps taken before the match
    std::string error;
};
BsgsResult bsgs(u64 g, u64 y, u64 p);

// Largest prime for which bsgs() will run (keeps memory/time reasonable).
constexpr u64 BSGS_MAX_P = 1000000000000ULL;  // 10^12

}  // namespace cl
