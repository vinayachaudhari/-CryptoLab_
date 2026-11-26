#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>

#include "http.h"

// Fetch a string parameter (empty if missing).
inline std::string get_str(const http::Params& p, const std::string& k, const std::string& def = "") {
    auto it = p.find(k);
    return it == p.end() ? def : it->second;
}

// Parse an unsigned 64-bit decimal parameter. Returns false (and sets err) if
// it is missing, not purely digits, or out of range.
inline bool get_u64(const http::Params& p, const std::string& k, uint64_t& out, std::string& err) {
    auto it = p.find(k);
    if (it == p.end() || it->second.empty()) { err = "missing parameter '" + k + "'"; return false; }
    const std::string& s = it->second;
    if (s.size() > 20) { err = "'" + k + "' is too large"; return false; }
    uint64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') { err = "'" + k + "' must be a non-negative whole number"; return false; }
        uint64_t d = (uint64_t)(c - '0');
        if (v > (UINT64_MAX - d) / 10) { err = "'" + k + "' does not fit in 64 bits"; return false; }
        v = v * 10 + d;
    }
    out = v;
    return true;
}
