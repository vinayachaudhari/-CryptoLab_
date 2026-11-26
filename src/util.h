#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cl {

using Block = std::array<uint8_t, 16>;

inline std::string to_hex(const uint8_t* d, size_t n) {
    static const char* H = "0123456789abcdef";
    std::string s;
    s.reserve(n * 2);
    for (size_t i = 0; i < n; i++) { s += H[d[i] >> 4]; s += H[d[i] & 15]; }
    return s;
}
inline std::string to_hex(const Block& b) { return to_hex(b.data(), b.size()); }
inline std::string to_hex(const std::vector<uint8_t>& v) { return to_hex(v.data(), v.size()); }

inline int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Decode a hex string (spaces allowed). Returns false on bad input.
inline bool from_hex(const std::string& in, std::vector<uint8_t>& out) {
    out.clear();
    int hi = -1;
    for (char c : in) {
        if (c == ' ' || c == '\n' || c == '\t') continue;
        int v = hex_val(c);
        if (v < 0) return false;
        if (hi < 0) hi = v;
        else { out.push_back((uint8_t)(hi * 16 + v)); hi = -1; }
    }
    return hi < 0;
}

inline bool block_from_hex(const std::string& in, Block& b) {
    std::vector<uint8_t> v;
    if (!from_hex(in, v) || v.size() != 16) return false;
    for (int i = 0; i < 16; i++) b[i] = v[i];
    return true;
}

}  // namespace cl
