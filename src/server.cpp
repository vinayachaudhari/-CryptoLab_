// CryptoLab web server: maps HTTP routes to the C++ crypto core and serves ./web.
//   cryptolab_server [port] [web_dir]        (defaults: 8080, ./web)
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>

#include "api.h"
#include "chat.h"
#include "http.h"
#include "json.h"
#include "params.h"
#include "store.h"

static std::string err(const std::string& m) { return J::Obj().str("error", m).dump(); }

static bool file_exists(const std::string& path) { std::ifstream f(path); return f.good(); }

static std::string content_type(const std::string& path) {
    auto ends = [&](const char* ext) {
        std::string e = ext;
        return path.size() >= e.size() && path.compare(path.size() - e.size(), e.size(), e) == 0;
    };
    if (ends(".html")) return "text/html; charset=utf-8";
    if (ends(".css")) return "text/css; charset=utf-8";
    if (ends(".js")) return "application/javascript; charset=utf-8";
    if (ends(".svg")) return "image/svg+xml";
    if (ends(".png")) return "image/png";
    if (ends(".ico")) return "image/x-icon";
    return "application/octet-stream";
}

int main(int argc, char** argv) {
    int port = argc > 1 ? atoi(argv[1]) : 8080;
    std::string web = argc > 2 ? argv[2] : "";
    if (web.empty()) {
        for (const char* c : {"web", "../web", "../../web"})
            if (file_exists(std::string(c) + "/index.html")) { web = c; break; }
        if (web.empty()) { fprintf(stderr, "Cannot find the web/ folder. Run from the project folder or pass its path.\n"); return 1; }
    }

    Store store("cryptolab_data.txt");
    ChatManager chat(store);
    std::mutex mu;   // one request at a time keeps the demo state simple and safe

    auto handler = [&](const http::Request& rq) -> http::Response {
        std::lock_guard<std::mutex> lock(mu);
        http::Response res;
        const http::Params& P = rq.params;
        const std::string& path = rq.path;

        if (path.rfind("/api/", 0) == 0) {
            std::string e;
            uint64_t p = 0, g = 0, a = 0, b = 0, m = 0, y = 0, A = 0, B = 0, s = 0;
            auto fail = [&]() { res.status = 400; res.body = err(e); return res; };

            if (path == "/api/dh") {
                if (!get_u64(P, "p", p, e) || !get_u64(P, "g", g, e) || !get_u64(P, "a", a, e) || !get_u64(P, "b", b, e)) return fail();
                res.body = cl::api_dh(p, g, a, b);
            } else if (path == "/api/mitm") {
                if (!get_u64(P, "p", p, e) || !get_u64(P, "g", g, e) || !get_u64(P, "a", a, e) ||
                    !get_u64(P, "b", b, e) || !get_u64(P, "m", m, e)) return fail();
                res.body = cl::api_mitm(p, g, a, b, m);
            } else if (path == "/api/bsgs") {
                if (!get_u64(P, "p", p, e) || !get_u64(P, "g", g, e) || !get_u64(P, "y", y, e)) return fail();
                res.body = cl::api_bsgs(p, g, y);
            } else if (path == "/api/eve") {
                if (!get_u64(P, "p", p, e) || !get_u64(P, "g", g, e) || !get_u64(P, "A", A, e) || !get_u64(P, "B", B, e)) return fail();
                res.body = cl::api_eve_crack(p, g, A, B);
            } else if (path == "/api/kdf") {
                if (!get_u64(P, "secret", s, e)) return fail();
                res.body = cl::api_kdf(s);
            } else if (path == "/api/aes/block") {
                res.body = cl::api_aes_block(get_str(P, "dir", "enc") == "enc", get_str(P, "key"), get_str(P, "block"));
            } else if (path == "/api/aes/message") {
                res.body = cl::api_aes_message(get_str(P, "dir", "enc") == "enc", get_str(P, "mode", "cbc"),
                                               get_str(P, "key"), get_str(P, "iv"), get_str(P, "input"));
            } else if (path == "/api/des") {
                res.body = cl::api_des_block(get_str(P, "dir", "enc") == "enc", get_str(P, "key"), get_str(P, "block"));
            } else if (path == "/api/avalanche") {
                res.body = cl::api_avalanche(get_str(P, "key"), get_str(P, "plain"), get_str(P, "target", "plaintext"),
                                             atoi(get_str(P, "bit", "0").c_str()));
            } else if (path == "/api/ecb_image") {
                res.body = cl::api_ecb_image(get_str(P, "pixels"), get_str(P, "key"), get_str(P, "iv"));
            } else if (path == "/api/chat/start") {
                res.body = chat.start(P);
            } else if (path == "/api/chat/send") {
                res.body = chat.send(P);
            } else if (path == "/api/db") {
                res.body = store.dump_json();
            } else if (path == "/api/db/clear" && rq.method == "POST") {
                store.clear();
                res.body = "{\"ok\":true}";
            } else {
                res.status = 404; res.body = err("unknown API route");
            }
            if (res.body.rfind("{\"error\"", 0) == 0) res.status = 400;
            return res;
        }

        // Static files from the web folder.
        std::string rel = path == "/" ? "/index.html" : path;
        if (rel.find("..") != std::string::npos || rel.find('\\') != std::string::npos) {
            res.status = 400; res.body = err("bad path"); return res;
        }
        std::ifstream f(web + rel, std::ios::binary);
        if (!f) { res.status = 404; res.content_type = "text/plain"; res.body = "Not found"; return res; }
        std::stringstream ss;
        ss << f.rdbuf();
        res.content_type = content_type(rel);
        res.body = ss.str();
        return res;
    };

    return http::serve(port, handler);
}
