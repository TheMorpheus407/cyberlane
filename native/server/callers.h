// Who a connection comes from, for the limits that hold per address: one person or one broken script must not lock
// everybody else out. A household or a party in one room shares an address, so the limits are set for eight players.
#pragma once

#include <string>

#include "base/base.h"
#include "net/http.h"

namespace cl::server {

/**
 * What an address counts as: an IPv4 address itself (also written as IPv6, "::ffff:192.0.2.1"), an IPv6 address its
 * /64 ("2001:db8:1:2::/64"), because one connection to the internet has all addresses of that. Reads the forms of
 * X-Forwarded-For too ("192.0.2.1:4711", "[2001:db8::1]:4711"). Empty if the text is no address.
 */
std::string addressGroup(std::string text);

/** The machine itself: 127.0.0.0/8 or ::1. */
bool isLoopback(std::string address);

/**
 * The address a request counts for. `trustProxy`: the last entry of X-Forwarded-For, the one the operator's own proxy
 * wrote (what stands before it came from the caller and can say anything); without one the socket's address.
 */
std::string callerAddress(base::Ref<net::HttpRequest> req, bool trustProxy);

/** A token bucket: `burst` at once, `perMinute` sustained. A bucket with 0 per minute has no limit. */
class Bucket {
 public:
  Bucket(double perMinute, double burst);
  /** Takes `cost` tokens; false, and nothing taken, if there are not as many. */
  bool take(double cost = 1);
  /** Whether `take` would succeed. */
  bool has(double cost = 1);
  /** As many as a new bucket has: nothing would be forgotten with it. */
  bool full();

 private:
  void refill();

  double perMinute;
  double burst;
  double tokens;
  double at;
};

/** The limits that hold for one address; 0 switches one off. */
struct CallerLimits {
  double newConnectionsPerMinute;
  double newSessionsPerMinute;
  double wrongCodesPerMinute;
  double roomChangesPerMinute;
  /** Bytes of messages: sustained, within a few seconds, and in one go (back a fifth of a second later). */
  double bytesPerMinute;
  double bytesBurst;
  double bytesAtOnce;
};
CL_FIELDS(CallerLimits, newConnectionsPerMinute, newSessionsPerMinute, wrongCodesPerMinute, roomChangesPerMinute, bytesPerMinute, bytesBurst,
          bytesAtOnce);

/** What the server knows of one address while it is in use. */
class Caller {
 public:
  Caller(std::string address, base::Ref<CallerLimits> limits);

  const std::string address;
  /** Open WebSockets. */
  double connections = 0;
  Bucket newConnections;
  Bucket newSessions;
  Bucket wrongCodes;
  /** Messages every member of a room is told about, and starts of matches. */
  Bucket roomChanges;
  /** Bytes of messages to read and, if they are builds, to price: a share of the server's time, and no large part of it in one go. */
  Bucket bytes;
  Bucket bytesAtOnce;
  /** At most one line about refused connections a minute. */
  Bucket refusalLines;

  /** Nothing is held against this address and nothing is open. */
  bool idle();
};

class Callers {
 public:
  explicit Callers(base::Ref<CallerLimits> limits);
  /** The record of an address, made on first use. */
  base::Ref<Caller> of(std::string address);
  /** Forgets every address that is idle. */
  void forgetIdle();
  double size();

 private:
  base::Ref<CallerLimits> limits;
  base::Map<std::string, base::Ref<Caller>> known;
};

}  // namespace cl::server
