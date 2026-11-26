#include "http.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
static void close_sock(sock_t s) { closesocket(s); }
static const sock_t BAD_SOCK = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
static void close_sock(sock_t s) { close(s); }
static const sock_t BAD_SOCK = -1;
#endif

namespace http {

static const size_t MAX_BODY = 4 * 1024 * 1024;

static std::string url_decode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() + 0 && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else o += s[i];
    }
    return o;
}

static void parse_form(const std::string& s, Params& out) {
    size_t i = 0;
    while (i <= s.size()) {
        size_t amp = s.find('&', i);
        if (amp == std::string::npos) amp = s.size();
        std::string kv = s.substr(i, amp - i);
        if (!kv.empty()) {
            size_t eq = kv.find('=');
            if (eq == std::string::npos) out[url_decode(kv)] = "";
            else out[url_decode(kv.substr(0, eq))] = url_decode(kv.substr(eq + 1));
        }
        i = amp + 1;
    }
}

static std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }

static const char* status_text(int s) {
    switch (s) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        default: return "Internal Server Error";
    }
}

static void send_all(sock_t c, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        int n = (int)send(c, data.data() + sent, (int)(data.size() - sent), 0);
        if (n <= 0) return;
        sent += (size_t)n;
    }
}

static void handle_client(sock_t c, const Handler& handler) {
    std::string buf;
    char tmp[8192];
    size_t header_end = std::string::npos;
    while (header_end == std::string::npos) {
        int n = (int)recv(c, tmp, sizeof tmp, 0);
        if (n <= 0) { close_sock(c); return; }
        buf.append(tmp, (size_t)n);
        header_end = buf.find("\r\n\r\n");
        if (buf.size() > 64 * 1024 && header_end == std::string::npos) { close_sock(c); return; }
    }
    std::string head = buf.substr(0, header_end);
    std::string body = buf.substr(header_end + 4);

    Request req;
    size_t line_end = head.find("\r\n");
    std::string request_line = head.substr(0, line_end);
    size_t sp1 = request_line.find(' '), sp2 = request_line.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) { close_sock(c); return; }
    req.method = request_line.substr(0, sp1);
    std::string target = request_line.substr(sp1 + 1, sp2 - sp1 - 1);

    size_t content_length = 0;
    size_t pos = line_end;
    while (pos != std::string::npos && pos < head.size()) {
        size_t next = head.find("\r\n", pos + 2);
        std::string line = head.substr(pos + 2, next == std::string::npos ? std::string::npos : next - pos - 2);
        size_t colon = line.find(':');
        if (colon != std::string::npos && lower(line.substr(0, colon)) == "content-length")
            content_length = (size_t)strtoull(line.c_str() + colon + 1, nullptr, 10);
        pos = next;
    }
    Response res;
    if (content_length > MAX_BODY) {
        res.status = 400; res.body = "{\"error\":\"request body too large\"}";
    } else {
        while (body.size() < content_length) {
            int n = (int)recv(c, tmp, sizeof tmp, 0);
            if (n <= 0) break;
            body.append(tmp, (size_t)n);
        }
        size_t q = target.find('?');
        req.path = url_decode(target.substr(0, q));
        if (q != std::string::npos) parse_form(target.substr(q + 1), req.params);
        if (req.method == "POST") parse_form(body, req.params);
        try { res = handler(req); }
        catch (...) { res.status = 500; res.body = "{\"error\":\"internal error\"}"; }
    }
    std::string out = "HTTP/1.1 " + std::to_string(res.status) + " " + status_text(res.status) + "\r\n" +
                      "Content-Type: " + res.content_type + "\r\n" +
                      "Content-Length: " + std::to_string(res.body.size()) + "\r\n" +
                      "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
    send_all(c, out);
    send_all(c, res.body);
    close_sock(c);
}

int serve(int port, Handler handler) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { fprintf(stderr, "WSAStartup failed\n"); return 1; }
#endif
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == BAD_SOCK) { fprintf(stderr, "socket() failed\n"); return 1; }
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof yes);
    sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // local only: this is a classroom demo
    if (bind(s, (sockaddr*)&addr, sizeof addr) != 0) { fprintf(stderr, "bind() failed: is port %d already in use?\n", port); return 1; }
    if (listen(s, 32) != 0) { fprintf(stderr, "listen() failed\n"); return 1; }
    printf("CryptoLab running at http://localhost:%d  (Ctrl+C to stop)\n", port);
    fflush(stdout);
    for (;;) {
        sock_t c = accept(s, nullptr, nullptr);
        if (c == BAD_SOCK) continue;
        std::thread([c, &handler] { handle_client(c, handler); }).detach();
    }
}

}  // namespace http
