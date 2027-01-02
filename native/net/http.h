// HTTP/1.1 as the game needs it: a server for a few plain requests and for the upgrade to a WebSocket, and a client
// for JSON requests to another service. Bodies are held whole in memory; nothing here streams. The server faces whoever
// reaches its port: what one connection can make it hold, and for how long, has a limit (`HttpServerOptions`).
//
// Server, as node:http is used by the TypeScript match server:
//
//   const http = createServer((req, res) => ...)        const auto http = net::createServer();
//                                                        http->onRequest([=](base::Ref<net::HttpRequest> req, base::Ref<net::HttpResponse> res) { ... });
//   req.url, req.method, req.headers.origin              req->url, req->method, req->headers.get("origin")
//   res.writeHead(200, { "content-type": "text/plain" }).end("ok\n")
//                                                        res->writeHead(200, {{"content-type", "text/plain"}}); res->end("ok\n");
//   http.on("upgrade", (req, socket, head) => ...)       http->onUpgrade([=](base::Ref<net::HttpRequest> req, base::Ref<net::Upgrade> up) { ... });
//   wss.handleUpgrade(req, socket, head, (ws) => ...)    up->accept([=](base::Ref<net::WebSocket> ws) { ... }, options);
//   socket.end("HTTP/1.1 403 Forbidden\r\n...")          up->refuse(403);
//   socket.destroy()                                     up->destroy();
//   http.listen(port, host, cb); http.address().port     http->listen(port, host); http->port()   (synchronous)
//
// Client, as `fetch` is used:
//
//   fetch(url, { method: "POST", headers, body }).then(...)    net::fetch(url, init, [=](base::Ref<net::FetchResponse> r) { ... }, [=](std::string error) { ... })
//   const r = await fetch(url, init)                           const auto r = net::awaitFetch(url, init);   (runs the loop until it is there)
//   r.status, r.ok, await r.text(), r.headers.get(name)        r->status, r->ok, r->body, r->headers.get(name)
#pragma once

#include <string>

#include "base/base.h"
#include "net/websocket.h"

namespace cl::net {

/** A request as the server received it, its body read whole. */
struct HttpRequest {
  std::string method;
  /** Path and query as sent ("/api/info?x=1"). */
  std::string url;
  /** Header names in lower case; a header sent more than once has its values joined with ", " (as Node does). */
  base::Record<std::string> headers;
  std::string body;
  /** The address of the connection's other end (the proxy's, behind a reverse proxy). */
  std::string remoteAddress;
};
CL_FIELDS(HttpRequest, method, url, headers, body, remoteAddress);

/** The answer to one request. Written once: `writeHead`, then `end`; `end` alone answers 200. */
class HttpResponse {
 public:
  virtual ~HttpResponse() = default;
  virtual void writeHead(double status, base::Record<std::string> headers = {}) = 0;
  /** Sends the body (with its Content-Length) and finishes the answer. May be called later than the handler returned.
   * The other side has `HttpServerOptions::requestTimeout` to take it, and `keepAliveTimeout` on a connection kept alive. */
  virtual void end(const std::string& body = "") = 0;
  virtual bool headersSent() = 0;
};

/** A request to switch to the WebSocket protocol. The handler decides: accept, refuse or destroy (or later). */
class Upgrade {
 public:
  virtual ~Upgrade() = default;
  /**
   * Answers 101 and hands the open connection to `onConnection` before it returns (`wss.handleUpgrade`). A request that
   * is no valid handshake (method, key, version) is answered 400 and closed instead, and one that breaks before the 101
   * is written is closed; `onConnection` is not called then.
   */
  virtual void accept(base::Fn<void(base::Ref<WebSocket> ws)> onConnection, base::Opt<base::Ref<WebSocketOptions>> options = base::none) = 0;
  /** Answers with this status and `Connection: close`, then closes. */
  virtual void refuse(double status) = 0;
  /** Drops the connection without an answer. */
  virtual void destroy() = 0;
};

struct HttpServerOptions {
  /**
   * Largest request line plus headers; above it, or with more than 100 header lines, 431 and the connection closes.
   * Default 16 KiB (Node's).
   */
  base::Opt<double> maxHeaderBytes = base::none;
  /** Largest request body; above it 413 and the connection closes. Default 0: a server that reads bodies says so. */
  base::Opt<double> maxBodyBytes = base::none;
  /** Milliseconds a connection may take to send the request line and the headers; then it is closed. Default 10000. */
  base::Opt<double> headerTimeout = base::none;
  /**
   * Milliseconds the rest of a request may take after its headers, the body and the handler's answer (or its decision
   * on an upgrade); then the connection is closed. Also the most `headerTimeout` can be. Default 30000.
   */
  base::Opt<double> requestTimeout = base::none;
  /** Milliseconds an idle kept-alive connection stays open. Default 5000 (Node's). */
  base::Opt<double> keepAliveTimeout = base::none;
  /**
   * Most HTTP connections open at once. For one more, the oldest is closed that has not sent a whole request or has got
   * its last answer; the new one itself if there is none. A WebSocket handed out by `accept` does not count any more:
   * whoever takes it counts it. Keep both together well below the process's limit on open files. Default 256.
   */
  base::Opt<double> maxConnections = base::none;
  /**
   * Most of them from one address (HttpRequest::remoteAddress, IPv6 addresses compared whole). Default: no limit of its
   * own, since behind a reverse proxy every connection comes from the proxy's address.
   */
  base::Opt<double> maxConnectionsPerAddress = base::none;
};
CL_FIELDS(HttpServerOptions, maxHeaderBytes, maxBodyBytes, headerTimeout, requestTimeout, keepAliveTimeout, maxConnections, maxConnectionsPerAddress);

class HttpServer {
 public:
  virtual ~HttpServer() = default;
  /** Every request that is not an upgrade. Without a handler the answer is 404. */
  virtual void onRequest(base::Fn<void(base::Ref<HttpRequest> req, base::Ref<HttpResponse> res)> fn) = 0;
  /** Every request with `Upgrade: websocket`. Without a handler the connection is dropped. */
  virtual void onUpgrade(base::Fn<void(base::Ref<HttpRequest> req, base::Ref<Upgrade> up)> fn) = 0;
  /** Binds and listens; port 0 picks a free one. Fails with base::Error (address in use, bad host). */
  virtual void listen(double port, const std::string& host) = 0;
  /** The port it listens on. */
  virtual double port() = 0;
  /** The HTTP connections open now (not the WebSockets handed out by `accept`). */
  virtual double connections() = 0;
  /** Stops accepting connections; open ones go on until they end. */
  virtual void close() = 0;
  /** Ends every open HTTP connection at once (not the WebSockets handed out by `accept`). */
  virtual void closeAllConnections() = 0;
};

base::Ref<HttpServer> createServer(base::Opt<base::Ref<HttpServerOptions>> options = base::none);

struct FetchInit {
  /** Default "GET". */
  base::Opt<std::string> method = base::none;
  base::Opt<base::Record<std::string>> headers = base::none;
  base::Opt<std::string> body = base::none;
  /** Milliseconds until the request fails. Default 30000. */
  base::Opt<double> timeoutMs = base::none;
};
CL_FIELDS(FetchInit, method, headers, body, timeoutMs);

struct FetchResponse {
  double status;
  /** status 200 to 299. */
  bool ok;
  /** Names in lower case, as in HttpRequest. */
  base::Record<std::string> headers;
  std::string body;
};
CL_FIELDS(FetchResponse, status, ok, headers, body);

/**
 * Sends one request to an http:// address and calls `done` with the whole answer, or `failed` with why there is none
 * (no connection, timeout, broken answer). Exactly one of the two is called, later, from the loop.
 */
void fetch(const std::string& url, base::Opt<base::Ref<FetchInit>> init, base::Fn<void(base::Ref<FetchResponse> response)> done,
           base::Fn<void(std::string error)> failed);

/** `await fetch(...)`: runs the loop until the answer is there. Fails with base::Error where `fetch` calls `failed`. */
base::Ref<FetchResponse> awaitFetch(const std::string& url, base::Opt<base::Ref<FetchInit>> init = base::none);

}  // namespace cl::net
