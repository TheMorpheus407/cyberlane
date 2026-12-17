// Reading ws://, wss://, http:// and https:// addresses.
#include "net/url.h"

#include "net/detail.h"

namespace cl::net {

base::Ref<Url> parseUrl(const std::string& text) {
  const std::size_t colon = text.find("://");
  if (colon == std::string::npos) base::fail("not an address: " + text);
  const std::string scheme = detail::lower(text.substr(0, colon));
  double defaultPort = 0;
  if (scheme == "ws" || scheme == "http") {
    defaultPort = 80;
  } else if (scheme == "wss" || scheme == "https") {
    defaultPort = 443;
  } else {
    base::fail("not a ws, wss, http or https address: " + text);
  }
  const std::size_t hostStart = colon + 3;
  std::size_t pathStart = text.find_first_of("/?#", hostStart);
  if (pathStart == std::string::npos) pathStart = text.size();
  const std::string authority = text.substr(hostStart, pathStart - hostStart);
  if (authority.find('@') != std::string::npos) base::fail("an address with user info is not accepted: " + text);
  std::string hostname;
  std::string portText;
  if (!authority.empty() && authority[0] == '[') {
    const std::size_t close = authority.find(']');
    if (close == std::string::npos) base::fail("bad IPv6 address in " + text);
    hostname = authority.substr(1, close - 1);
    if (close + 1 < authority.size()) {
      if (authority[close + 1] != ':') base::fail("bad address: " + text);
      portText = authority.substr(close + 2);
    }
  } else {
    const std::size_t portColon = authority.find(':');
    hostname = authority.substr(0, portColon);
    if (portColon != std::string::npos) portText = authority.substr(portColon + 1);
  }
  if (hostname.empty()) base::fail("no host in " + text);
  double port = defaultPort;
  if (!portText.empty()) {
    double value = 0;
    for (const char c : portText) {
      if (c < '0' || c > '9') base::fail("bad port in " + text);
      value = value * 10 + (c - '0');
      if (value > 65535) base::fail("bad port in " + text);
    }
    port = value;
  }
  std::string path = text.substr(pathStart);
  const std::size_t hash = path.find('#');
  if (hash != std::string::npos) path = path.substr(0, hash);
  if (path.empty() || path[0] != '/') path = "/" + path;
  return base::make<Url>({.scheme = scheme, .hostname = detail::lower(hostname), .port = port, .path = path, .secure = defaultPort == 443});
}

std::string hostHeader(base::Ref<Url> url) {
  const std::string host = url->hostname.find(':') != std::string::npos ? "[" + url->hostname + "]" : url->hostname;
  const double defaultPort = url->secure ? 443 : 80;
  if (url->port == defaultPort) return host;
  return host + ":" + std::to_string(static_cast<int>(url->port));
}

}  // namespace cl::net
