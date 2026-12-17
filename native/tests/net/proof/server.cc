// The server end of native/net against TypeScript clients that use the `ws` package (as the TypeScript server's tests
// and tools do). It serves what native/tests/net/proof/interop.mjs asks of it, exactly as the reference server in
// that script does with `ws` and node:http, so the script can hold the two against each other:
//
//   GET /healthz            200 "ok\n"
//   any other request       404 "Cyberlane match server. WebSocket at /ws\n"
//   upgrade on another path destroyed;  with ?refuse=<status>  refused with that status
//   /ws                     text: echoed, except "close:<code>" (closes with it), "terminate", "ping" (a ping is sent and
//                           "pong" is answered when it comes back); binary: answered with the text "binary <length>"
//   maxPayload 56 KiB, as the match server's limit.
//
// usage: proof_server <port file>       listens on a free port of 127.0.0.1, writes the port into the file, runs until
//                                       SIGTERM or SIGINT
#include <cstdio>
#include <fstream>
#include <string>

#include "net/http.h"
#include "net/loop.h"
#include "net/websocket.h"

using namespace cl;

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: proof_server <port file>\n");
    return 2;
  }
  const auto http = net::createServer();
  http->onRequest([](base::Ref<net::HttpRequest> req, base::Ref<net::HttpResponse> res) {
    const std::string path = req->url.substr(0, req->url.find('?'));
    if (path == "/healthz") {
      res->writeHead(200, {{"content-type", "text/plain"}});
      res->end("ok\n");
      return;
    }
    res->writeHead(404, {{"content-type", "text/plain"}});
    res->end("Cyberlane match server. WebSocket at /ws\n");
  });
  http->onUpgrade([](base::Ref<net::HttpRequest> req, base::Ref<net::Upgrade> up) {
    const std::size_t q = req->url.find('?');
    const std::string path = req->url.substr(0, q);
    if (path != "/ws") {
      up->destroy();
      return;
    }
    if (q != std::string::npos && req->url.compare(q + 1, 7, "refuse=") == 0) {
      up->refuse(std::stod(req->url.substr(q + 8)));
      return;
    }
    up->accept(
        [](base::Ref<net::WebSocket> ws) {
          ws->onMessage([ws](std::string data, bool isBinary) {
            if (isBinary) {
              ws->send("binary " + std::to_string(data.size()));
            } else if (data.rfind("close:", 0) == 0) {
              ws->close(std::stod(data.substr(6)), "closed by request");
            } else if (data == "terminate") {
              ws->terminate();
            } else if (data == "ping") {
              ws->ping();
            } else {
              ws->send(data);
            }
          });
          ws->onPong([ws] { ws->send("pong"); });
          ws->onError([](std::string message) { std::fprintf(stderr, "proof_server: %s\n", message.c_str()); });
        },
        base::make<net::WebSocketOptions>({.maxPayload = 56.0 * 1024}));
  });
  http->listen(0, "127.0.0.1");
  {
    std::ofstream out(argv[1]);
    out << static_cast<int>(http->port()) << "\n";
  }
  net::onInterrupt([http] {
    http->close();
    http->closeAllConnections();
    net::stop();
  });
  net::run();
  return 0;
}
