// What the replayer asks of the thing it checks. One Core is one match of a rules core; a Player is whoever answers
// a seat's views with commands (a built-in bot, a script package in the script host).
//
// Everything crosses this line as JSON text or as plain numbers, never as a type of the core: the replayer then
// knows nothing about the core's types and cannot share a mistake with them. The adapter that puts the translated
// rules core behind this interface is native/oracle/sim_core.cpp (written when native/sim exists; README.md says
// which six functions it calls); toy_core.cpp is the stand-in the replayer is tested with.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "json.h"

namespace cl::oracle {

class Player {
 public:
  virtual ~Player() = default;
  /** The seat's view as JSON; returns the commands it answers with, a JSON array. */
  virtual std::string onWindow(std::string_view viewJson) = 0;
  /**
   * Script seats: a ping or a team message of a team mate's script, as JSON; it reaches the script with the next
   * window. Only the replay of a stream calls this (in a whole match the core's own session carries them).
   */
  virtual void deliver(std::string_view eventJson) { (void)eventJson; }
};

class Core {
 public:
  virtual ~Core() = default;

  virtual int seats() const = 0;
  virtual int windowTicks() const = 0;
  virtual int64_t tick() const = 0;
  /** "" while the match runs, then "A", "B" or "draw". */
  virtual std::string winner() const = 0;

  /** A command as a seat sent it, untrusted JSON: the core checks, stamps and buffers it, or drops it (submitCommand). */
  virtual void submit(int seat, std::string_view commandJson) = 0;
  /** One tick (step). */
  virtual void step() = 0;
  /** The state hash, 16 hex digits (hashWorld). */
  virtual std::string hash() = 0;
  /** The words the state hash is made of, in the order they are fed. Explains a divergence; may be slow. */
  virtual std::vector<uint32_t> hashWords() = 0;
  /** What the seat may know now, as JSON (buildPlayerView). */
  virtual std::string view(int seat) = 0;
  /** The authoritative events of the window so far, a JSON array (world.events). */
  virtual std::string events() = 0;

  /**
   * The player of a seat as the recording's header describes it (`spec` is the seat's entry of "players"), or null
   * if this core cannot make it; such a seat is replayed from its recorded commands only.
   */
  virtual std::unique_ptr<Player> player(int seat, const Value& spec) = 0;
};

/** Makes the core of a recording from its header (map, mode, seed, patches). Throws std::runtime_error if it cannot. */
using CoreFactory = std::unique_ptr<Core> (*)(const Value& header);

/** The command line of a replayer built around `factory`; `coreName` is what the header's "core" must say. */
int replayMain(int argc, char** argv, const char* coreName, CoreFactory factory);

}  // namespace cl::oracle
