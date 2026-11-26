// Command-line front end for trying the core before the web UI exists.
//   cryptolab dh <p> <g> <a> <b>
//   cryptolab mitm <p> <g> <a> <b> <m>
//   cryptolab bsgs <p> <g> <y>
//   cryptolab kdf <secret>
//   cryptolab aes-block enc|dec <key32hex> <block32hex>
//   cryptolab aes-msg enc|dec ecb|cbc <key32hex> <iv32hex> <text-or-cipherhex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "api.h"

static unsigned long long N(const char* s) { return strtoull(s, nullptr, 10); }

int main(int argc, char** argv) {
    auto usage = [] {
        puts("usage:\n  cryptolab dh <p> <g> <a> <b>\n  cryptolab mitm <p> <g> <a> <b> <m>\n"
             "  cryptolab bsgs <p> <g> <y>\n  cryptolab kdf <secret>\n"
             "  cryptolab aes-block enc|dec <key32hex> <block32hex>\n"
             "  cryptolab aes-msg enc|dec ecb|cbc <key32hex> <iv32hex> <text-or-cipherhex>");
        return 1;
    };
    if (argc < 2) return usage();
    std::string c = argv[1];
    std::string out;
    if (c == "dh" && argc == 6) out = cl::api_dh(N(argv[2]), N(argv[3]), N(argv[4]), N(argv[5]));
    else if (c == "mitm" && argc == 7) out = cl::api_mitm(N(argv[2]), N(argv[3]), N(argv[4]), N(argv[5]), N(argv[6]));
    else if (c == "bsgs" && argc == 5) out = cl::api_bsgs(N(argv[2]), N(argv[3]), N(argv[4]));
    else if (c == "kdf" && argc == 3) out = cl::api_kdf(N(argv[2]));
    else if (c == "aes-block" && argc == 5) out = cl::api_aes_block(!strcmp(argv[2], "enc"), argv[3], argv[4]);
    else if (c == "aes-msg" && argc == 7) out = cl::api_aes_message(!strcmp(argv[2], "enc"), argv[3], argv[4], argv[5], argv[6]);
    else return usage();
    puts(out.c_str());
    return 0;
}
