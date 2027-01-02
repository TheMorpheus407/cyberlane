// Sockets of the operating system: BSD sockets on Linux, Winsock on Windows. Everything here is non-blocking except
// the name lookup.
#include <cerrno>
#include <cstring>
#include <mutex>
#include <random>

#include "net/detail.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace cl::net::detail {

namespace {

#ifdef _WIN32
using Native = SOCKET;
#define ADDRLEN(n) static_cast<int>(n)
Native native(Fd fd) {
  return static_cast<SOCKET>(fd);
}
int lastError() {
  return WSAGetLastError();
}
bool wouldBlock(int e) {
  return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEINTR;
}
bool connecting(int e) {
  return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
bool exhausted(int e) {
  return e == WSAEMFILE || e == WSAENOBUFS;
}
void setNonBlocking(Native s) {
  u_long on = 1;
  ioctlsocket(s, static_cast<long>(FIONBIO), &on);
}
#else
using Native = int;
#define ADDRLEN(n) (n)
Native native(Fd fd) {
  return static_cast<int>(fd);
}
int lastError() {
  return errno;
}
bool wouldBlock(int e) {
  return e == EAGAIN || e == EWOULDBLOCK || e == EINTR;
}
bool connecting(int e) {
  return e == EINPROGRESS || e == EINTR;
}
bool exhausted(int e) {
  return e == EMFILE || e == ENFILE || e == ENOBUFS || e == ENOMEM;
}
void setNonBlocking(Native s) {
  const int flags = fcntl(s, F_GETFL, 0);
  fcntl(s, F_SETFL, flags | O_NONBLOCK);
  fcntl(s, F_SETFD, FD_CLOEXEC);
}
#endif

void setNoDelay(Native s) {
  int on = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&on), sizeof on);
}

std::string errorText(int e) {
#ifdef _WIN32
  char buffer[256] = {0};
  FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, static_cast<DWORD>(e), 0, buffer, sizeof buffer, nullptr);
  std::string text(buffer);
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ' || text.back() == '.')) text.pop_back();
  return text + " (" + std::to_string(e) + ")";
#else
  return std::string(std::strerror(e)) + " (" + std::to_string(e) + ")";
#endif
}

std::string addressText(const sockaddr* sa) {
  char buffer[INET6_ADDRSTRLEN] = {0};
  if (sa->sa_family == AF_INET) {
    const auto* in = reinterpret_cast<const sockaddr_in*>(sa);
    inet_ntop(AF_INET, &in->sin_addr, buffer, sizeof buffer);
  } else if (sa->sa_family == AF_INET6) {
    const auto* in6 = reinterpret_cast<const sockaddr_in6*>(sa);
    inet_ntop(AF_INET6, &in6->sin6_addr, buffer, sizeof buffer);
  }
  return buffer;
}

struct AddrInfo {
  addrinfo* list = nullptr;
  ~AddrInfo() {
    if (list != nullptr) freeaddrinfo(list);
  }
};

void resolve(const std::string& host, int port, bool passive, AddrInfo& out) {
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = IPPROTO_TCP;
  if (passive) hints.ai_flags = AI_PASSIVE;
  const std::string service = std::to_string(port);
  const int rc = getaddrinfo(host.empty() ? nullptr : host.c_str(), service.c_str(), &hints, &out.list);
  if (rc != 0 || out.list == nullptr) {
#ifdef _WIN32
    base::fail("cannot resolve " + host + ": " + errorText(rc));
#else
    base::fail("cannot resolve " + host + ": " + gai_strerror(rc));
#endif
  }
}

}  // namespace

void startSockets() {
#ifdef _WIN32
  static std::once_flag once;
  std::call_once(once, [] {
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) base::fail("cannot start Winsock");
  });
#endif
}

std::string lastSocketError() {
  return errorText(lastError());
}

Fd listenTcp(const std::string& host, int port, int& boundPort) {
  startSockets();
  AddrInfo info;
  resolve(host, port, true, info);
  std::string firstError;
  for (addrinfo* ai = info.list; ai != nullptr; ai = ai->ai_next) {
    const Native s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
#ifdef _WIN32
    if (s == INVALID_SOCKET) continue;
    // Windows lets two sockets bind one port with SO_REUSEADDR; exclusive use is what a server wants.
    int exclusive = 1;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof exclusive);
#else
    if (s < 0) continue;
    int reuse = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif
    if (bind(s, ai->ai_addr, ADDRLEN(ai->ai_addrlen)) != 0 || listen(s, 511) != 0) {
      if (firstError.empty()) firstError = errorText(lastError());
#ifdef _WIN32
      closesocket(s);
#else
      close(s);
#endif
      continue;
    }
    setNonBlocking(s);
    sockaddr_storage bound{};
    socklen_t length = sizeof bound;
    getsockname(s, reinterpret_cast<sockaddr*>(&bound), &length);
    boundPort = bound.ss_family == AF_INET6 ? ntohs(reinterpret_cast<sockaddr_in6*>(&bound)->sin6_port)
                                            : ntohs(reinterpret_cast<sockaddr_in*>(&bound)->sin_port);
    return static_cast<Fd>(s);
  }
  base::fail("cannot listen on " + host + ":" + std::to_string(port) + ": " + (firstError.empty() ? "no address" : firstError));
}

Fd acceptTcp(Fd listener, std::string& address) {
  sockaddr_storage peer{};
  socklen_t length = sizeof peer;
  const Native s = accept(native(listener), reinterpret_cast<sockaddr*>(&peer), &length);
#ifdef _WIN32
  if (s == INVALID_SOCKET) return NO_FD;
#else
  if (s < 0) return NO_FD;
#endif
  setNonBlocking(s);
  setNoDelay(s);
  address = addressText(reinterpret_cast<sockaddr*>(&peer));
  return static_cast<Fd>(s);
}

bool outOfSockets() {
  return exhausted(lastError());
}

Fd connectTcp(const std::string& host, int port, std::string& address) {
  startSockets();
  AddrInfo info;
  resolve(host, port, false, info);
  std::string firstError;
  for (addrinfo* ai = info.list; ai != nullptr; ai = ai->ai_next) {
    const Native s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
#ifdef _WIN32
    if (s == INVALID_SOCKET) continue;
#else
    if (s < 0) continue;
#endif
    setNonBlocking(s);
    setNoDelay(s);
    if (connect(s, ai->ai_addr, ADDRLEN(ai->ai_addrlen)) == 0 || connecting(lastError())) {
      address = addressText(ai->ai_addr);
      return static_cast<Fd>(s);
    }
    if (firstError.empty()) firstError = errorText(lastError());
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
  }
  base::fail("cannot connect to " + host + ":" + std::to_string(port) + ": " + (firstError.empty() ? "no address" : firstError));
}

int connectResult(Fd fd) {
  int error = 0;
  socklen_t length = sizeof error;
  if (getsockopt(native(fd), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length) != 0) return lastError();
  return error;
}

std::string connectFailure(int error) {
#ifdef _WIN32
  if (error == WSAECONNREFUSED) return "refused";
  if (error == WSAEHOSTUNREACH || error == WSAENETUNREACH || error == WSAEHOSTDOWN || error == WSAENETDOWN) return "unreachable";
  if (error == WSAETIMEDOUT) return "timed out";
#else
  if (error == ECONNREFUSED) return "refused";
  if (error == EHOSTUNREACH || error == ENETUNREACH || error == EHOSTDOWN || error == ENETDOWN) return "unreachable";
  if (error == ETIMEDOUT) return "timed out";
#endif
  return "failed";
}

std::ptrdiff_t readSome(Fd fd, char* into, std::size_t size) {
#ifdef _WIN32
  const int n = recv(native(fd), into, static_cast<int>(size), 0);
#else
  const ssize_t n = recv(native(fd), into, size, 0);
#endif
  if (n > 0) return n;
  if (n == 0) return 0;
  return wouldBlock(lastError()) ? -1 : -2;
}

std::ptrdiff_t writeSome(Fd fd, const char* from, std::size_t size) {
#ifdef _WIN32
  const int n = send(native(fd), from, static_cast<int>(size), 0);
#else
  const ssize_t n = send(native(fd), from, size, MSG_NOSIGNAL);
#endif
  if (n >= 0) return n;
  return wouldBlock(lastError()) ? -1 : -2;
}

void shutdownWrite(Fd fd) {
#ifdef _WIN32
  shutdown(native(fd), SD_SEND);
#else
  shutdown(native(fd), SHUT_WR);
#endif
}

void closeSocket(Fd fd) {
  if (fd == NO_FD) return;
#ifdef _WIN32
  closesocket(native(fd));
#else
  close(native(fd));
#endif
}

std::string randomBytes(std::size_t n) {
  static thread_local std::random_device device;
  std::string out(n, '\0');
  for (std::size_t i = 0; i < n; i++) out[i] = static_cast<char>(device() & 0xff);
  return out;
}

}  // namespace cl::net::detail
