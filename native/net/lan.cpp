// The local network (lan.h): UDP sockets of the operating system, never blocking.
#include "net/lan.h"

#include <cstring>
#include <vector>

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

#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace cl::net {

namespace {

#ifdef _WIN32
using Native = SOCKET;
bool valid(Native s) {
  return s != INVALID_SOCKET;
}
void closeNative(Native s) {
  closesocket(s);
}
void setNonBlocking(Native s) {
  u_long on = 1;
  ioctlsocket(s, static_cast<long>(FIONBIO), &on);
}
#else
using Native = int;
bool valid(Native s) {
  return s >= 0;
}
void closeNative(Native s) {
  close(s);
}
void setNonBlocking(Native s) {
  const int flags = fcntl(s, F_GETFL, 0);
  fcntl(s, F_SETFL, flags | O_NONBLOCK);
  fcntl(s, F_SETFD, FD_CLOEXEC);
}
#endif

// Winsock counts bytes in int, POSIX in size_t.
#ifdef _WIN32
using Count = int;
#else
using Count = std::size_t;
#endif

void setOption(Native s, int name) {
  int on = 1;
  setsockopt(s, SOL_SOCKET, name, reinterpret_cast<const char*>(&on), sizeof on);
}

std::string textOf(const in_addr& address) {
  char buffer[INET_ADDRSTRLEN] = {0};
  inet_ntop(AF_INET, &address, buffer, sizeof buffer);
  return buffer;
}

sockaddr_in addressOf(std::uint32_t hostOrder, int port) {
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(static_cast<std::uint16_t>(port));
  to.sin_addr.s_addr = htonl(hostOrder);
  return to;
}

/** The broadcast address of every interface that is up, has one and is not the loopback; the first of them is `first`. */
std::vector<in_addr> interfaces(bool broadcast) {
  std::vector<in_addr> out;
#ifndef _WIN32
  ifaddrs* list = nullptr;
  if (getifaddrs(&list) != 0) return out;
  for (ifaddrs* it = list; it != nullptr; it = it->ifa_next) {
    if (it->ifa_addr == nullptr || it->ifa_addr->sa_family != AF_INET) continue;
    if ((it->ifa_flags & IFF_UP) == 0 || (it->ifa_flags & IFF_LOOPBACK) != 0) continue;
    if (broadcast) {
      if ((it->ifa_flags & IFF_BROADCAST) == 0 || it->ifa_broadaddr == nullptr) continue;
      out.push_back(reinterpret_cast<const sockaddr_in*>(it->ifa_broadaddr)->sin_addr);
    } else {
      out.push_back(reinterpret_cast<const sockaddr_in*>(it->ifa_addr)->sin_addr);
    }
  }
  freeifaddrs(list);
#else
  // The addresses of every adapter that is up; an address's broadcast address is itself with the host bits set.
  ULONG size = 16 * 1024;
  std::vector<unsigned char> memory;
  ULONG result = ERROR_BUFFER_OVERFLOW;
  for (int tries = 0; tries < 3 && result == ERROR_BUFFER_OVERFLOW; tries++) {
    memory.resize(size);
    result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr,
                                  reinterpret_cast<IP_ADAPTER_ADDRESSES*>(memory.data()), &size);
  }
  if (result != NO_ERROR) return out;
  for (const IP_ADAPTER_ADDRESSES* it = reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(memory.data()); it != nullptr; it = it->Next) {
    if (it->OperStatus != IfOperStatusUp || it->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
    for (const IP_ADAPTER_UNICAST_ADDRESS* a = it->FirstUnicastAddress; a != nullptr; a = a->Next) {
      if (a->Address.lpSockaddr == nullptr || a->Address.lpSockaddr->sa_family != AF_INET) continue;
      in_addr address = reinterpret_cast<const sockaddr_in*>(a->Address.lpSockaddr)->sin_addr;
      if (broadcast) {
        const unsigned prefix = a->OnLinkPrefixLength;
        if (prefix == 0 || prefix >= 31) continue;
        address.s_addr |= htonl(0xFFFFFFFFu >> prefix);
      }
      out.push_back(address);
    }
  }
#endif
  return out;
}

class Announcer : public LanAnnouncer {
 public:
  Announcer() {
    detail::startSockets();
    socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (!valid(socket_)) base::fail("cannot make a socket for announcements: " + detail::lastSocketError());
    setNonBlocking(socket_);
    setOption(socket_, SO_BROADCAST);
  }
  ~Announcer() override { closeNative(socket_); }
  Announcer(const Announcer&) = delete;
  Announcer& operator=(const Announcer&) = delete;

  double announce(const std::string& text, double port) override {
    if (text.size() > 1200) return 0;
    double sent = 0;
    // Every interface's own broadcast address (a machine with several networks reaches each of them), and the
    // limited broadcast for a machine whose interfaces could not be listed.
    std::vector<in_addr> targets = interfaces(true);
    in_addr all{};
    all.s_addr = htonl(INADDR_BROADCAST);
    targets.push_back(all);
    for (const in_addr& target : targets) {
      const sockaddr_in to = addressOf(ntohl(target.s_addr), static_cast<int>(port));
      const auto n = sendto(socket_, text.data(), static_cast<Count>(text.size()), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
      if (n >= 0) sent += 1;
    }
    return sent;
  }

 private:
  Native socket_;
};

class Listener : public LanListener {
 public:
  explicit Listener(double port) {
    detail::startSockets();
    socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (!valid(socket_)) base::fail("cannot make a socket for announcements: " + detail::lastSocketError());
    setNonBlocking(socket_);
    // Two games on one machine both hear the announcements.
    setOption(socket_, SO_REUSEADDR);
#ifdef SO_REUSEPORT
    setOption(socket_, SO_REUSEPORT);
#endif
    const sockaddr_in any = addressOf(INADDR_ANY, static_cast<int>(port));
    if (bind(socket_, reinterpret_cast<const sockaddr*>(&any), sizeof any) != 0) {
      const std::string why = detail::lastSocketError();
      closeNative(socket_);
      base::fail("cannot listen for announcements on port " + std::to_string(static_cast<int>(port)) + ": " + why);
    }
  }
  ~Listener() override { closeNative(socket_); }
  Listener(const Listener&) = delete;
  Listener& operator=(const Listener&) = delete;

  base::Array<base::Ref<LanAnnouncement>> receive() override {
    const base::Array<base::Ref<LanAnnouncement>> out = {};
    char buffer[1500];
    // At most a handful per call: a flood from the network never holds a frame up.
    for (int i = 0; i < 64; i++) {
      sockaddr_in from{};
      socklen_t length = sizeof from;
      const auto n = recvfrom(socket_, buffer, static_cast<Count>(sizeof buffer), 0, reinterpret_cast<sockaddr*>(&from), &length);
      if (n <= 0) break;
      out.push(base::make<LanAnnouncement>({.address = textOf(from.sin_addr), .text = std::string(buffer, static_cast<std::size_t>(n))}));
    }
    return out;
  }

 private:
  Native socket_;
};

}  // namespace

std::string lanAddress() {
  detail::startSockets();
  // A UDP socket "connected" to an address outside sends nothing; the system only chooses the route, and with it the
  // local address that traffic to other machines leaves from. 192.0.2.1 is an address reserved for examples.
  const Native s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (valid(s)) {
    const sockaddr_in to = addressOf(0xC0000201u, 9);
    sockaddr_in local{};
    socklen_t length = sizeof local;
    const bool found = connect(s, reinterpret_cast<const sockaddr*>(&to), sizeof to) == 0 &&
                       getsockname(s, reinterpret_cast<sockaddr*>(&local), &length) == 0 && local.sin_addr.s_addr != 0 &&
                       ntohl(local.sin_addr.s_addr) >> 24 != 127;
    closeNative(s);
    if (found) return textOf(local.sin_addr);
  }
  const std::vector<in_addr> own = interfaces(false);
  return own.empty() ? std::string() : textOf(own.front());
}

base::Ref<LanAnnouncer> createLanAnnouncer() {
  return base::create<Announcer>();
}

base::Ref<LanListener> createLanListener(double port) {
  return base::create<Listener>(port);
}

}  // namespace cl::net
