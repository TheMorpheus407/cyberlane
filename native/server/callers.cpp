// Who a connection comes from, and the limits per address (callers.h).
#include "server/callers.h"

namespace cl::server {

static base::Array<double> ipv4Bytes(std::string text);
static base::Array<double> ipv6Groups(std::string text);
static base::Array<double> hexGroups(std::string text);

/** The four bytes of a dotted IPv4 address; empty if it is none. */
static base::Array<double> ipv4Bytes(std::string text) {
  static thread_local const base::RegExp part("^(0|[1-9][0-9]{0,2})$");
  const auto parts = base::split(text, ".");
  if (parts.length() != 4 || !parts.every([](const std::string& p) { return part.test(p); })) return {};
  const auto bytes = parts.map([](const std::string& p) { return base::toNumber(p); });
  return bytes.every([](double b) { return b <= 255; }) ? bytes : base::Array<double>{};
}

/** The groups of one side of an IPv6 address's "::", an IPv4 tail as two; one group of -1 if a part is no group. */
static base::Array<double> hexGroups(std::string text) {
  static thread_local const base::RegExp group("^[0-9a-fA-F]{1,4}$");
  const base::Array<double> out;
  if (text.empty()) return out;
  const auto parts = base::split(text, ":");
  for (double i = 0; i < parts.length(); i++) {
    const auto tail = i == parts.length() - 1 ? ipv4Bytes(parts[i]) : base::Array<double>{};
    if (tail.length() == 4) {
      out.push(tail[0] * 256 + tail[1]);
      out.push(tail[2] * 256 + tail[3]);
    } else if (group.test(parts[i])) {
      out.push(base::parseInt(parts[i], 16));
    } else {
      return {-1};
    }
  }
  return out;
}

/** The eight groups of an IPv6 address; empty if it is none. */
static base::Array<double> ipv6Groups(std::string text) {
  const auto halves = base::split(text, "::");
  if (halves.length() > 2) return {};
  const auto head = hexGroups(halves[0]);
  const auto tail = halves.length() == 2 ? hexGroups(halves[1]) : base::Array<double>{};
  if (head.includes(-1) || tail.includes(-1)) return {};
  const double missing = 8 - head.length() - tail.length();
  if (halves.length() == 2 ? missing < 1 : missing != 0) return {};
  return head.concat(base::Array<double>::filled(missing, 0)).concat(tail);
}

std::string addressGroup(std::string text) {
  // The longest address there is: anything longer is not worth reading.
  constexpr double LONGEST = 80;
  std::string address = base::trim(text);
  if (base::length(address) > LONGEST) return "";
  if (base::startsWith(address, "[")) {
    const double end = base::indexOf(address, "]");
    if (end == -1) return "";
    address = base::slice(address, 1, end);
  } else if (const auto parts = base::split(address, ":"); parts.length() == 2) {
    address = parts[0];
  }
  address = base::split(address, "%")[0];
  const auto v4 = ipv4Bytes(address);
  if (v4.length() == 4) return address;
  const auto g = ipv6Groups(address);
  if (g.length() != 8) return "";
  if (g[5] == 0xffff && g.slice(0, 5).every([](double x) { return x == 0; })) {
    return base::cat(base::floor(g[6] / 256), ".", base::mod(g[6], 256), ".", base::floor(g[7] / 256), ".", base::mod(g[7], 256));
  }
  if (g[7] == 1 && g.slice(0, 7).every([](double x) { return x == 0; })) return "::1";
  return g.slice(0, 4).map([](double x) { return base::toString(x, 16); }).join(":") + "::/64";
}

bool isLoopback(std::string address) {
  const std::string group = addressGroup(address);
  return group == "::1" || base::startsWith(group, "127.");
}

std::string callerAddress(base::Ref<net::HttpRequest> req, bool trustProxy) {
  if (trustProxy) {
    const auto entries = base::split(req->headers.get("x-forwarded-for").orElse(""), ",");
    const std::string forwarded = addressGroup(entries[entries.length() - 1]);
    if (!forwarded.empty()) return forwarded;
  }
  const std::string direct = addressGroup(req->remoteAddress);
  return direct.empty() ? "unknown" : direct;
}

Bucket::Bucket(double perMinute, double burst) : perMinute(perMinute), burst(burst), tokens(burst), at(base::nowMs()) {}

void Bucket::refill() {
  const double now = base::nowMs();
  tokens = base::min(burst, tokens + (base::max(0, now - at) / 60000) * perMinute);
  at = now;
}

bool Bucket::has(double cost) {
  if (perMinute <= 0) return true;
  refill();
  return tokens >= cost;
}

bool Bucket::take(double cost) {
  if (!has(cost)) return false;
  if (perMinute > 0) tokens -= cost;
  return true;
}

bool Bucket::full() {
  return has(burst);
}

// A minute's worth at once: eight players who arrive together do not wait for each other. Changes of a room come in
// quick runs (a player who tries Operatives and seats), but a minute's worth of them at once would be a flood.
Caller::Caller(std::string address, base::Ref<CallerLimits> limits)
    : address(address),
      newConnections(limits->newConnectionsPerMinute, limits->newConnectionsPerMinute),
      newSessions(limits->newSessionsPerMinute, limits->newSessionsPerMinute),
      wrongCodes(limits->wrongCodesPerMinute, limits->wrongCodesPerMinute),
      roomChanges(limits->roomChangesPerMinute, limits->roomChangesPerMinute / 10),
      bytes(limits->bytesPerMinute, limits->bytesBurst),
      bytesAtOnce(limits->bytesAtOnce * 5 * 60, limits->bytesAtOnce),
      refusalLines(1, 1) {}

bool Caller::idle() {
  return connections == 0 && newConnections.full() && newSessions.full() && wrongCodes.full() && roomChanges.full() && bytes.full() &&
         bytesAtOnce.full() && refusalLines.full();
}

Callers::Callers(base::Ref<CallerLimits> limits) : limits(limits) {}

base::Ref<Caller> Callers::of(std::string address) {
  const auto found = known.get(address);
  if (found.has()) return *found;
  const auto made = base::create<Caller>(address, limits);
  known.set(address, made);
  return made;
}

void Callers::forgetIdle() {
  for (const auto& caller : known.values().toArray())
    if (caller->idle()) known.del(caller->address);
}

double Callers::size() {
  return known.size();
}

}  // namespace cl::server
