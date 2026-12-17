// The local network: which address this machine has in it, and short announcements sent to everybody in it (UDP
// broadcast). A game that hosts for the local network announces itself once a second; a game that looks for hosts
// listens. Nothing here waits: a listener is asked for what arrived, like the client's socket.
//
// Only the listening side needs an open port in its firewall (UDP, the announcement port); the announcing side only
// sends. A machine whose firewall drops the announcements still joins by typing the host's address.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::net {

/** The port a hosted game listens on (TCP) and is announced on (UDP), unless the host says otherwise. */
inline constexpr double LAN_PORT = 8777;

/**
 * This machine's IPv4 address in the local network: the one its traffic to other machines leaves from (the interface
 * of the default route), else the first address of an interface that is up and not the loopback. Empty without a
 * network. No packet is sent to find it.
 */
std::string lanAddress();

/** One announcement as it arrived: the sender's address and the text it sent. */
struct LanAnnouncement {
  std::string address;
  std::string text;
};
CL_FIELDS(LanAnnouncement, address, text);

/** Sends announcements to every machine of the local network. */
class LanAnnouncer {
 public:
  virtual ~LanAnnouncer() = default;
  /** Sends `text` (at most 1200 bytes) to `port` on every interface's broadcast address. Returns how many went out. */
  virtual double announce(const std::string& text, double port) = 0;
};

/** Receives announcements on one port. Several programs of one machine may listen on the same port. */
class LanListener {
 public:
  virtual ~LanListener() = default;
  /** Everything that arrived since the last call, in order; never waits. */
  virtual base::Array<base::Ref<LanAnnouncement>> receive() = 0;
};

/** Fails with base::Error if the machine gives no socket. */
base::Ref<LanAnnouncer> createLanAnnouncer();
/** Fails with base::Error if the port cannot be listened on. */
base::Ref<LanListener> createLanListener(double port);

}  // namespace cl::net
