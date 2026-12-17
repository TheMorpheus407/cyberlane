// Addresses of servers: `ws://127.0.0.1:8787/ws`, `wss://play.example.org/ws`, `http://127.0.0.1:8790/api/ticket`.
//
//   new URL(text)                 net::parseUrl(text)          (throws base::Error for what is not such an address)
//   url.hostname, url.port        u->hostname, u->port         (the port filled in from the scheme when absent)
#pragma once

#include <string>

#include "base/base.h"

namespace cl::net {

/** An absolute address of the four schemes the game uses. */
struct Url {
  /** "ws", "wss", "http" or "https". */
  std::string scheme;
  /** Host name or address as written, without the brackets of an IPv6 address. */
  std::string hostname;
  /** The port: as written, else 80 for ws and http, 443 for wss and https. */
  double port;
  /** Path and query, at least "/". */
  std::string path;
  /** True for wss and https. */
  bool secure;
};
CL_FIELDS(Url, scheme, hostname, port, path, secure);

/** Reads an address; fails with base::Error on another scheme, a missing host, a bad port or user info. */
base::Ref<Url> parseUrl(const std::string& text);

/** `host:port` as it goes into a Host header and into URLs (an IPv6 address in brackets, the default port left out). */
std::string hostHeader(base::Ref<Url> url);

}  // namespace cl::net
