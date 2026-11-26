#include "dh.h"

#include <cmath>
#include <unordered_map>

namespace cl {

u64 mulmod(u64 a, u64 b, u64 m) {
#ifdef __SIZEOF_INT128__
    return (u64)((unsigned __int128)a * b % m);
#else
    // Portable fallback: binary multiplication with overflow-safe modular add.
    a %= m;
    b %= m;
    u64 r = 0;
    while (b) {
        if (b & 1) r = (r >= m - a) ? r - (m - a) : r + a;
        a = (a >= m - a) ? a - (m - a) : a + a;
        b >>= 1;
    }
    return r;
#endif
}

u64 powmod(u64 base, u64 exp, u64 mod) {
    if (mod == 1) return 0;
    u64 result = 1;
    base %= mod;
    while (exp) {
        if (exp & 1) result = mulmod(result, base, mod);
        base = mulmod(base, base, mod);
        exp >>= 1;
    }
    return result;
}

PowResult powmod_steps(u64 base, u64 exp, u64 mod) {
    PowResult r;
    base %= mod;
    if (exp == 0) {
        r.bits = {0};
        r.result = 1 % mod;
        r.steps.push_back({0, 0, "start", r.result});
        return r;
    }
    int top = 63;
    while (!((exp >> top) & 1)) top--;
    for (int i = top; i >= 0; i--) r.bits.push_back((int)((exp >> i) & 1));

    u64 result = 1 % mod;
    bool first = true;
    for (int i = top; i >= 0; i--) {
        int bit = (int)((exp >> i) & 1);
        if (first) {
            // The leading bit is always 1: result = 1 * base.
            result = base;
            r.steps.push_back({i, bit, "start", result});
            first = false;
            continue;
        }
        result = mulmod(result, result, mod);
        r.steps.push_back({i, bit, "square", result});
        if (bit) {
            result = mulmod(result, base, mod);
            r.steps.push_back({i, bit, "multiply", result});
        }
    }
    r.result = result;
    return r;
}

bool is_prime(u64 n) {
    if (n < 2) return false;
    static const u64 small[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
    for (u64 p : small) {
        if (n == p) return true;
        if (n % p == 0) return false;
    }
    u64 d = n - 1;
    int s = 0;
    while ((d & 1) == 0) { d >>= 1; s++; }
    for (u64 a : small) {
        u64 x = powmod(a, d, n);
        if (x == 1 || x == n - 1) continue;
        bool composite = true;
        for (int i = 1; i < s; i++) {
            x = mulmod(x, x, n);
            if (x == n - 1) { composite = false; break; }
        }
        if (composite) return false;
    }
    return true;
}

GenCheck is_generator(u64 g, u64 p) {
    if (!is_prime(p) || g < 2 || g >= p) return GenCheck::No;
    u64 n = p - 1;
    std::vector<u64> factors;
    u64 i = 2;
    for (; i <= 10000000ULL && i * i <= n; i++) {
        if (n % i == 0) {
            factors.push_back(i);
            while (n % i == 0) n /= i;
        }
    }
    if (n > 1) {
        // Either n is prime, or trial division stopped early.
        if (i * i > n || is_prime(n)) factors.push_back(n);
        else return GenCheck::Unknown;
    }
    for (u64 q : factors)
        if (powmod(g, (p - 1) / q, p) == 1) return GenCheck::No;
    return GenCheck::Yes;
}

BsgsResult bsgs(u64 g, u64 y, u64 p) {
    BsgsResult r;
    if (p < 3 || !is_prime(p)) { r.error = "p must be a prime"; return r; }
    if (p > BSGS_MAX_P) {
        r.error = "p is too large for baby-step giant-step in this demo (limit 10^12)";
        return r;
    }
    u64 n = p - 1;
    u64 m = (u64)std::ceil(std::sqrt((double)n));
    while (m * m < n) m++;
    r.m = m;

    // Baby steps: store g^j -> j for j = 0 .. m-1.
    std::unordered_map<u64, u64> table;
    table.reserve((size_t)m * 2);
    u64 cur = 1;
    for (u64 j = 0; j < m; j++) {
        table.emplace(cur, j);  // keep the smallest j on collisions
        cur = mulmod(cur, g, p);
    }
    r.baby_steps = m;

    // Giant steps: y * (g^-m)^i, look for a hit in the table.
    u64 factor = powmod(powmod(g, m, p), p - 2, p);  // g^(-m) by Fermat
    u64 gamma = y % p;
    for (u64 i = 0; i <= m; i++) {
        auto it = table.find(gamma);
        if (it != table.end()) {
            r.found = true;
            r.x = i * m + it->second;
            r.giant_steps = i + 1;
            return r;
        }
        gamma = mulmod(gamma, factor, p);
    }
    r.giant_steps = m + 1;
    r.error = "no discrete log found (is g a generator and y in its subgroup?)";
    return r;
}

}  // namespace cl
