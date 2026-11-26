// Minimal dependency-free HTTP/1.1 server (POSIX sockets or Winsock).
// Enough for a local demo: GET/POST, query string + urlencoded body, static files.
#pragma once
#include <functional>
#include <map>
#include <string>

namespace http {

using Params = std::map<std::string, std::string>;

struct Request {
    std::string method;
    std::string path;     // URL path without query string
    Params params;        // query string + urlencoded body merged
};

struct Response {
    int status = 200;
    std::string content_type = "application/json";
    std::string body;
};

using Handler = std::function<Response(const Request&)>;

// Listens on 127.0.0.1:port and blocks forever. Returns non-zero on startup failure.
int serve(int port, Handler handler);

}  // namespace http
