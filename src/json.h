// Tiny JSON builder (no external dependency).
// 64-bit integers are emitted as JSON *strings* so JavaScript does not lose
// precision (JS numbers are exact only up to 2^53).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

namespace J {

inline std::string esc(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        switch (c) {
            case '"':  o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n";  break;
            case '\r': o += "\\r";  break;
            case '\t': o += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof buf, "\\u%04x", c);
                    o += buf;
                } else {
                    o += (char)c;
                }
        }
    }
    return o;
}

class Arr;

class Obj {
    std::string body_;
    bool first_ = true;
    void key(const std::string& k) {
        if (!first_) body_ += ',';
        first_ = false;
        body_ += '"' + esc(k) + "\":";
    }
public:
    Obj& str(const std::string& k, const std::string& v) { key(k); body_ += '"' + esc(v) + '"'; return *this; }
    Obj& u64(const std::string& k, uint64_t v) { key(k); body_ += '"' + std::to_string(v) + '"'; return *this; }
    Obj& num(const std::string& k, long long v) { key(k); body_ += std::to_string(v); return *this; }
    Obj& boolean(const std::string& k, bool v) { key(k); body_ += v ? "true" : "false"; return *this; }
    Obj& raw(const std::string& k, const std::string& json) { key(k); body_ += json; return *this; }
    Obj& obj(const std::string& k, const Obj& o) { key(k); body_ += o.dump(); return *this; }
    Obj& arr(const std::string& k, const Arr& a);
    std::string dump() const { return "{" + body_ + "}"; }
};

class Arr {
    std::string body_;
    bool first_ = true;
    void sep() { if (!first_) body_ += ','; first_ = false; }
public:
    Arr& str(const std::string& v) { sep(); body_ += '"' + esc(v) + '"'; return *this; }
    Arr& u64(uint64_t v) { sep(); body_ += '"' + std::to_string(v) + '"'; return *this; }
    Arr& num(long long v) { sep(); body_ += std::to_string(v); return *this; }
    Arr& obj(const Obj& o) { sep(); body_ += o.dump(); return *this; }
    Arr& raw(const std::string& json) { sep(); body_ += json; return *this; }
    std::string dump() const { return "[" + body_ + "]"; }
};

inline Obj& Obj::arr(const std::string& k, const Arr& a) { key(k); body_ += a.dump(); return *this; }

}  // namespace J
