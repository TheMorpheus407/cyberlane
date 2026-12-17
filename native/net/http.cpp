// HTTP/1.1: the server (requests read whole, kept-alive connections, the upgrade to a WebSocket) and the client.
#include "net/http.h"

#include <cctype>
#include <utility>

#include "net/detail.h"
#include "net/stream.h"

namespace cl::net {

namespace detail {

namespace {

constexpr double DEFAULT_MAX_HEADER = 16 * 1024;
constexpr double DEFAULT_MAX_BODY = 1024 * 1024;
constexpr double DEFAULT_REQUEST_TIMEOUT = 30000;
constexpr double DEFAULT_KEEP_ALIVE = 5000;
/** The longest chunk-size line, and the longest trailer section, either end takes. */
constexpr std::size_t MAX_CHUNK_LINE = 16 * 1024;

std::string trim(std::string text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.erase(0, 1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.pop_back();
  return text;
}

/** Splits a head (without the empty line) into its first line and its headers; false if a line is malformed. */
bool parseHead(const std::string& head, std::string& first, base::Record<std::string> headers) {
  std::size_t lineEnd = head.find("\r\n");
  first = head.substr(0, lineEnd);
  std::size_t at = lineEnd == std::string::npos ? head.size() : lineEnd + 2;
  while (at < head.size()) {
    std::size_t next = head.find("\r\n", at);
    if (next == std::string::npos) next = head.size();
    const std::string line = head.substr(at, next - at);
    const std::size_t colon = line.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    const std::string name = lower(line.substr(0, colon));
    if (name.find_first_of(" \t") != std::string::npos) return false;
    const std::string value = trim(line.substr(colon + 1));
    const auto previous = headers.get(name);
    headers.set(name, previous.has() ? *previous + ", " + value : value);
    at = next + 2;
  }
  return true;
}

/** A Content-Length value: digits only (no sign, exponent, hexadecimal or second value); false if it is anything else. */
bool parseLength(const std::string& text, double& length) {
  if (text.empty()) return false;
  length = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
    length = length * 10 + (c - '0');
  }
  return true;
}

/**
 * Reads a body framed by chunked transfer coding from `in` at `pos`. Returns 1 and the body when it is complete, 0 if
 * more bytes are needed, -1 if it is malformed (a chunk-size line or the trailers longer than MAX_CHUNK_LINE included),
 * -2 if it is larger than `limit`.
 */
int readChunked(const std::string& in, std::size_t& pos, std::string& body, double limit) {
  std::size_t at = pos;
  std::string out;
  for (;;) {
    const std::size_t lineEnd = in.find("\r\n", at);
    if ((lineEnd == std::string::npos ? in.size() : lineEnd) - at > MAX_CHUNK_LINE) return -1;
    if (lineEnd == std::string::npos) return 0;
    // Hexadecimal digits, then nothing, an extension (";name=value") or white space before one.
    double size = 0;
    std::size_t i = at;
    for (; i < lineEnd && std::isxdigit(static_cast<unsigned char>(in[i])) != 0; i++) {
      const int c = in[i];
      size = size * 16 + (c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
    }
    if (i == at || (i < lineEnd && in[i] != ';' && in[i] != ' ' && in[i] != '\t')) return -1;
    at = lineEnd + 2;
    if (static_cast<double>(out.size()) + size > limit) return -2;
    if (size == 0) {
      // Trailers, then the empty line.
      const std::size_t trailers = at;
      for (;;) {
        const std::size_t trailerEnd = in.find("\r\n", at);
        if ((trailerEnd == std::string::npos ? in.size() : trailerEnd) - trailers > MAX_CHUNK_LINE) return -1;
        if (trailerEnd == std::string::npos) return 0;
        const bool empty = trailerEnd == at;
        at = trailerEnd + 2;
        if (empty) break;
      }
      pos = at;
      body = std::move(out);
      return 1;
    }
    const auto n = static_cast<std::size_t>(size);
    if (in.size() < at + n + 2) return 0;
    if (in.compare(at + n, 2, "\r\n") != 0) return -1;
    out.append(in, at, n);
    at += n + 2;
  }
}

class HttpServerImpl;

// ---- the server's connections -------------------------------------------------------------------------------------

class HttpConn : public Stream {
 public:
  HttpConn(base::Ref<HttpServerImpl> server, std::string remote);
  void start(Fd fd);
  /** The answer to the request in progress is complete. */
  void responded(bool keepAlive);
  /** The answer as bytes, written now. */
  void send(const std::string& bytes) { write(bytes); }
  /** Answers a broken request with `status` and closes. */
  void refuse(int status);
  void close() { destroy(); }
  /** Hands the socket and what was read after the request to a WebSocket. */
  Fd takeSocket(std::string& leftover) {
    leftover = std::move(in_);
    in_.clear();
    return detach();
  }
  [[nodiscard]] const std::string& remote() const { return remote_; }
  [[nodiscard]] bool busy() const { return busy_; }
  bool wantsRead() override { return !busy_ && Stream::wantsRead(); }

 protected:
  void onInput() override;
  void onClosed() override;

 private:
  void armTimer(double ms);

  base::Ref<HttpServerImpl> server_;
  bool busy_ = false;
  /** Between two requests of a kept-alive connection: the next byte starts a request, and its one timer. */
  bool idle_ = false;
  base::Ref<Timer> timer_;
};

class HttpResponseImpl : public HttpResponse {
 public:
  HttpResponseImpl(base::Ref<HttpConn> conn, bool keepAlive, bool head) : conn_(std::move(conn)), keepAlive_(keepAlive), head_(head) {}
  void writeHead(double status, base::Record<std::string> headers) override {
    if (sent_) return;
    status_ = static_cast<int>(status);
    headers_ = std::move(headers);
    headSet_ = true;
  }
  void end(const std::string& body) override {
    if (sent_) return;
    sent_ = true;
    std::string out = "HTTP/1.1 " + std::to_string(status_) + " " + statusText(status_) + "\r\n";
    bool hasLength = false;
    if (headSet_) {
      for (const auto& [name, value] : headers_.entries()) {
        if (lower(name) == "content-length") hasLength = true;
        if (lower(name) == "connection") continue;
        out += name + ": " + value + "\r\n";
      }
    }
    if (!hasLength) out += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    out += keepAlive_ ? "Connection: keep-alive\r\n\r\n" : "Connection: close\r\n\r\n";
    if (!head_) out += body;
    if (conn_->isOpen()) {
      conn_->send(out);
      conn_->responded(keepAlive_);
    }
  }
  bool headersSent() override { return sent_; }

 private:
  base::Ref<HttpConn> conn_;
  bool keepAlive_;
  bool head_;
  int status_ = 200;
  base::Record<std::string> headers_;
  bool headSet_ = false;
  bool sent_ = false;
};

class UpgradeImpl : public Upgrade {
 public:
  UpgradeImpl(base::Ref<HttpConn> conn, base::Ref<HttpRequest> req) : conn_(std::move(conn)), req_(std::move(req)) {}

  void accept(base::Fn<void(base::Ref<WebSocket>)> onConnection, base::Opt<base::Ref<WebSocketOptions>> options) override {
    if (done_ || !conn_->isOpen()) return;
    done_ = true;
    const auto headers = req_->headers;
    const std::string key = headers.get("sec-websocket-key").orElse("");
    const std::string version = headers.get("sec-websocket-version").orElse("");
    bool validKey = key.size() == 24 && key.compare(22, 2, "==") == 0;
    for (std::size_t i = 0; validKey && i < 22; i++) {
      const char c = key[i];
      validKey = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/';
    }
    if (req_->method != "GET" || lower(headers.get("upgrade").orElse("")) != "websocket" || !validKey || (version != "13" && version != "8")) {
      std::string answer = "HTTP/1.1 400 Bad Request\r\nConnection: close\r\nContent-Type: text/html\r\nContent-Length: 11\r\n";
      if (version != "13" && version != "8") answer += "Sec-WebSocket-Version: 13, 8\r\n";
      answer += "\r\nBad Request";
      conn_->send(answer);
      conn_->responded(false);
      return;
    }
    conn_->send("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + acceptKey(key) +
                "\r\n\r\n");
    // The socket changes hands only with the 101 written whole: a connection that broke meanwhile, or that cannot take
    // the answer now, is closed instead of handed over.
    if (conn_->buffered() > 0) conn_->close();
    if (!conn_->isOpen()) return;
    std::string leftover;
    const std::string remote = conn_->remote();
    const Fd fd = conn_->takeSocket(leftover);
    const auto opts = options.has() ? *options : base::make<WebSocketOptions>({});
    const auto ws = adoptServerSocket(fd, std::move(leftover), remote, opts);
    onConnection(ws);
  }

  void refuse(double status) override {
    if (done_) return;
    done_ = true;
    const int code = static_cast<int>(status);
    conn_->send("HTTP/1.1 " + std::to_string(code) + " " + statusText(code) + "\r\nConnection: close\r\n\r\n");
    conn_->responded(false);
  }

  void destroy() override {
    if (done_) return;
    done_ = true;
    conn_->close();
  }

 private:
  base::Ref<HttpConn> conn_;
  base::Ref<HttpRequest> req_;
  bool done_ = false;
};

// ---- the server -------------------------------------------------------------------------------------------------------

class Listener : public Pollable {
 public:
  Listener(Fd fd, base::Fn<void(Fd, std::string)> accepted) : fd_(fd), accepted_(std::move(accepted)) {}
  ~Listener() override { closeSocket(fd_); }
  Fd fd() override { return fd_; }
  bool wantsWrite() override { return false; }
  void ready(bool /*readable*/, bool /*writable*/, bool /*failed*/) override {
    for (;;) {
      std::string address;
      const Fd conn = acceptTcp(fd_, address);
      if (conn == NO_FD) return;
      accepted_(conn, address);
    }
  }

 private:
  Fd fd_;
  base::Fn<void(Fd, std::string)> accepted_;
};

class HttpServerImpl : public HttpServer, public base::Self {
 public:
  explicit HttpServerImpl(base::Ref<HttpServerOptions> options)
      : maxHeader(options->maxHeaderBytes.orElse(DEFAULT_MAX_HEADER)),
        maxBody(options->maxBodyBytes.orElse(DEFAULT_MAX_BODY)),
        requestTimeout(options->requestTimeout.orElse(DEFAULT_REQUEST_TIMEOUT)),
        keepAliveTimeout(options->keepAliveTimeout.orElse(DEFAULT_KEEP_ALIVE)) {}

  void onRequest(base::Fn<void(base::Ref<HttpRequest>, base::Ref<HttpResponse>)> fn) override { requestHandler = std::move(fn); }
  void onUpgrade(base::Fn<void(base::Ref<HttpRequest>, base::Ref<Upgrade>)> fn) override { upgradeHandler = std::move(fn); }

  void listen(double port, const std::string& host) override {
    if (listener_) base::fail("the server is listening already");
    int bound = 0;
    const Fd fd = listenTcp(host, static_cast<int>(port), bound);
    port_ = bound;
    const auto self = base::self(this);
    listener_ = base::create<Listener>(fd, [self](Fd conn, std::string address) {
      const auto c = base::create<HttpConn>(self, std::move(address));
      self->conns_.push_back(c);
      c->start(conn);
    });
    watch(listener_);
  }

  double port() override { return port_; }

  void close() override {
    if (!listener_) return;
    unwatch(&*listener_);
    listener_ = nullptr;
  }

  void closeAllConnections() override {
    const auto conns = conns_;
    for (const auto& c : conns) c->close();
    conns_.clear();
  }

  void forget(HttpConn* conn) {
    for (std::size_t i = 0; i < conns_.size(); i++) {
      if (&*conns_[i] == conn) {
        conns_.erase(conns_.begin() + static_cast<std::ptrdiff_t>(i));
        return;
      }
    }
  }

  double maxHeader;
  double maxBody;
  double requestTimeout;
  double keepAliveTimeout;
  base::Fn<void(base::Ref<HttpRequest>, base::Ref<HttpResponse>)> requestHandler;
  base::Fn<void(base::Ref<HttpRequest>, base::Ref<Upgrade>)> upgradeHandler;

 private:
  base::Ref<Listener> listener_;
  double port_ = 0;
  std::vector<base::Ref<HttpConn>> conns_;
};

HttpConn::HttpConn(base::Ref<HttpServerImpl> server, std::string remote) : server_(std::move(server)) {
  remote_ = std::move(remote);
}

void HttpConn::start(Fd fd) {
  begin(fd, false);
  armTimer(server_->requestTimeout);
}

void HttpConn::armTimer(double ms) {
  clearTimeout(timer_);
  const auto keep = base::self(this);
  timer_ = setTimeout([keep] { keep->destroy(); }, ms);
  timer_->unref();
}

void HttpConn::refuse(int status) {
  busy_ = true;
  write("HTTP/1.1 " + std::to_string(status) + " " + statusText(status) + "\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
  endAfterFlush();
}

void HttpConn::responded(bool keepAlive) {
  if (!keepAlive) {
    busy_ = true;
    endAfterFlush();
    return;
  }
  busy_ = false;
  idle_ = true;
  armTimer(server_->keepAliveTimeout);
  if (!in_.empty()) {
    const auto keep = base::self(this);
    setImmediate([keep] {
      if (keep->isOpen() && !keep->busy()) keep->onInput();
    });
  }
}

void HttpConn::onInput() {
  if (busy_) return;
  if (idle_) {
    idle_ = false;
    armTimer(server_->requestTimeout);
  }
  const std::size_t end = in_.find("\r\n\r\n");
  if (end == std::string::npos) {
    if (static_cast<double>(in_.size()) > server_->maxHeader) refuse(431);
    return;
  }
  if (static_cast<double>(end) > server_->maxHeader) {
    refuse(431);
    return;
  }
  std::string first;
  const base::Record<std::string> headers;
  if (!parseHead(in_.substr(0, end), first, headers)) {
    refuse(400);
    return;
  }
  const std::size_t sp1 = first.find(' ');
  const std::size_t sp2 = sp1 == std::string::npos ? std::string::npos : first.find(' ', sp1 + 1);
  if (sp2 == std::string::npos || first.compare(sp2 + 1, 5, "HTTP/") != 0) {
    refuse(400);
    return;
  }
  const std::string method = first.substr(0, sp1);
  const std::string url = first.substr(sp1 + 1, sp2 - sp1 - 1);
  const std::string version = first.substr(sp2 + 1);
  const auto req = base::make<HttpRequest>({.method = method, .url = url, .headers = headers, .body = "", .remoteAddress = remote_});
  const auto self = base::self(this);
  const bool upgrade = headers.has("upgrade") && hasToken(headers.get("connection").orElse(""), "upgrade");
  if (upgrade) {
    in_.erase(0, end + 4);
    busy_ = true;
    clearTimeout(timer_);
    if (!server_->upgradeHandler) {
      destroy();
      return;
    }
    server_->upgradeHandler(req, base::create<UpgradeImpl>(self, req));
    return;
  }
  std::size_t pos = end + 4;
  std::string body;
  if (hasToken(headers.get("transfer-encoding").orElse(""), "chunked")) {
    const int r = readChunked(in_, pos, body, server_->maxBody);
    if (r == 0) return;
    if (r < 0) {
      refuse(r == -2 ? 413 : 400);
      return;
    }
  } else if (headers.has("content-length")) {
    double length = 0;
    if (!parseLength(*headers.get("content-length"), length)) {
      refuse(400);
      return;
    }
    if (length > server_->maxBody) {
      refuse(413);
      return;
    }
    if (static_cast<double>(in_.size() - pos) < length) return;
    body = in_.substr(pos, static_cast<std::size_t>(length));
    pos += static_cast<std::size_t>(length);
  }
  in_.erase(0, pos);
  req->body = std::move(body);
  const std::string connection = headers.get("connection").orElse("");
  const bool keepAlive = version == "HTTP/1.0" ? hasToken(connection, "keep-alive") : !hasToken(connection, "close");
  busy_ = true;
  const auto res = base::create<HttpResponseImpl>(self, keepAlive, method == "HEAD");
  if (!server_->requestHandler) {
    res->writeHead(404, {});
    res->end("");
    return;
  }
  server_->requestHandler(req, res);
}

void HttpConn::onClosed() {
  clearTimeout(timer_);
  server_->forget(this);
}

// ---- the client -------------------------------------------------------------------------------------------------------

class FetchConn : public Stream {
 public:
  FetchConn(base::Fn<void(base::Ref<FetchResponse>)> done, base::Fn<void(std::string)> failed) : done_(std::move(done)), failed_(std::move(failed)) {}

  void start(const std::string& url, base::Ref<FetchInit> init) {
    const auto keep = base::self(this);
    base::Ref<Url> u;
    try {
      u = parseUrl(url);
    } catch (const base::Error& e) {
      later(e.message());
      return;
    }
    if (u->scheme != "http" && u->scheme != "https") {
      later("not an http address: " + url);
      return;
    }
    if (u->secure) {
      later("https:// needs TLS, which native/net does not have yet");
      return;
    }
    const std::string method = init->method.orElse("GET");
    head_ = method == "HEAD";
    std::string request = method + " " + u->path + " HTTP/1.1\r\nHost: " + hostHeader(u) + "\r\nConnection: close\r\n";
    bool hasLength = false;
    if (init->headers.has()) {
      for (const auto& [name, value] : init->headers->entries()) {
        if (lower(name) == "content-length") hasLength = true;
        if (lower(name) == "connection" || lower(name) == "host") continue;
        request += name + ": " + value + "\r\n";
      }
    }
    const std::string body = init->body.orElse("");
    if (!hasLength && (init->body.has() || method == "POST" || method == "PUT")) request += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    request += "\r\n" + body;
    request_ = std::move(request);
    timer_ = setTimeout([keep] { keep->finish(nullptr, "the request timed out"); }, init->timeoutMs.orElse(30000));
    try {
      std::string address;
      const Fd fd = connectTcp(u->hostname, static_cast<int>(u->port), address);
      remote_ = address;
      begin(fd, true);
    } catch (const base::Error& e) {
      finish(nullptr, e.message());
    }
  }

 protected:
  void onConnected() override { write(request_); }
  void onConnectFailed(const std::string& why) override { finish(nullptr, why); }
  void onInput() override { parse(false); }
  void onEndOfInput(bool broken) override {
    if (!broken) parse(true);
    finish(nullptr, broken ? "the connection broke" : "the connection closed before the answer was complete");
  }
  void onClosed() override { finish(nullptr, "the connection closed before the answer was complete"); }

 private:
  void later(const std::string& why) {
    const auto keep = base::self(this);
    setImmediate([keep, why] { keep->finish(nullptr, why); });
  }

  void parse(bool ended) {
    if (finished_) return;
    if (!response_) {
      const std::size_t end = in_.find("\r\n\r\n");
      if (end == std::string::npos) return;
      std::string first;
      const base::Record<std::string> headers;
      if (!parseHead(in_.substr(0, end), first, headers) || first.compare(0, 5, "HTTP/") != 0 || first.size() < 12) {
        finish(nullptr, "a broken answer");
        return;
      }
      const double status = std::atoi(first.c_str() + 9);
      in_.erase(0, end + 4);
      if (status >= 100 && status < 200) return parse(ended);  // an interim answer
      response_ = base::make<FetchResponse>({.status = status, .ok = status >= 200 && status <= 299, .headers = headers, .body = ""});
    }
    const auto headers = response_->headers;
    if (head_ || response_->status == 204 || response_->status == 304) {
      finish(response_, "");
      return;
    }
    if (hasToken(headers.get("transfer-encoding").orElse(""), "chunked")) {
      std::size_t pos = 0;
      std::string body;
      const int r = readChunked(in_, pos, body, 1e15);
      if (r < 0) {
        finish(nullptr, "a broken chunked answer");
      } else if (r > 0) {
        response_->body = std::move(body);
        finish(response_, "");
      }
      return;
    }
    if (headers.has("content-length")) {
      double length = 0;
      if (!parseLength(*headers.get("content-length"), length)) {
        finish(nullptr, "a broken answer");
        return;
      }
      if (static_cast<double>(in_.size()) >= length) {
        response_->body = in_.substr(0, static_cast<std::size_t>(length));
        finish(response_, "");
      }
      return;
    }
    if (ended) {
      response_->body = std::move(in_);
      finish(response_, "");
    }
  }

  void finish(base::Ref<FetchResponse> response, const std::string& why) {
    if (finished_) return;
    finished_ = true;
    const auto keep = base::self(this);
    clearTimeout(timer_);
    destroy();
    if (response) {
      done_(response);
    } else {
      failed_(why);
    }
  }

  base::Fn<void(base::Ref<FetchResponse>)> done_;
  base::Fn<void(std::string)> failed_;
  std::string request_;
  bool head_ = false;
  bool finished_ = false;
  base::Ref<FetchResponse> response_;
  base::Ref<Timer> timer_;
};

}  // namespace

}  // namespace detail

base::Ref<HttpServer> createServer(base::Opt<base::Ref<HttpServerOptions>> options) {
  return base::create<detail::HttpServerImpl>(options.has() ? *options : base::make<HttpServerOptions>({}));
}

void fetch(const std::string& url, base::Opt<base::Ref<FetchInit>> init, base::Fn<void(base::Ref<FetchResponse>)> done,
           base::Fn<void(std::string)> failed) {
  const auto conn = base::create<detail::FetchConn>(std::move(done), std::move(failed));
  conn->start(url, init.has() ? *init : base::make<FetchInit>({}));
}

base::Ref<FetchResponse> awaitFetch(const std::string& url, base::Opt<base::Ref<FetchInit>> init) {
  base::Ref<FetchResponse> result;
  std::string error;
  bool done = false;
  fetch(
      url, init,
      [&](base::Ref<FetchResponse> r) {
        result = r;
        done = true;
      },
      [&](std::string why) {
        error = std::move(why);
        done = true;
      });
  const double limit = init.has() ? (*init)->timeoutMs.orElse(30000) : 30000;
  runUntil([&] { return done; }, limit + 1000);
  if (!done) base::fail("fetch " + url + ": no answer");
  if (!result) base::fail("fetch " + url + ": " + error);
  return result;
}

}  // namespace cl::net
