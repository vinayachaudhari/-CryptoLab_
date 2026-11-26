// Secure-chat simulation: Alice and Bob run Diffie-Hellman, derive an AES key,
// and exchange AES-encrypted messages. Optionally Mallory sits in the middle.
#pragma once
#include <map>
#include <string>

#include "aes.h"
#include "dh.h"
#include "http.h"
#include "store.h"

class ChatManager {
public:
    explicit ChatManager(Store& store) : store_(store) {}
    std::string start(const http::Params& p);   // params: p g a b m mode mitm
    std::string send(const http::Params& p);    // params: session from text [tamper]
private:
    struct Session {
        cl::u64 p = 0, g = 0;
        cl::Block key_alice{}, key_bob{};       // Alice's / Bob's AES keys (differ when MITM is on)
        cl::Mode mode = cl::Mode::CBC;
        bool mitm = false;
    };
    Store& store_;
    std::map<long, Session> sessions_;          // private keys live in memory only, never in the store
};
