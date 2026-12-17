// The frame of the client's logic (one JSON value per drawn frame, as port/client/headless writes it) laid into the
// seam's typed view (client/view/frame.h). The match parts (clock, map, players, self, entities, structures, zones,
// objectives, fog, events) are written in the seam's own shape and are read field for field; the interface parts
// (hud, shop, editor, audio, orders, home, room) are the output of the browser client's models and are translated:
// the sheet's model becomes the three flat panels of rows, teams become relations, the client's milliseconds become
// seconds of the display clock.
//
// Everything the returned frame hands out (spans, string views) is owned by this object and lives until the next
// `fill`.
#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "base/json.h"
#include "client/match/match.h"
#include "client/view/frame.h"

namespace cl::client {

/**
 * Puts the instants the client's logic stamps on its own clock (milliseconds since the program started: a cast, an
 * order, a ping, a banner, a kill line, a notice) on the frame's display clock (`Frame::now`, match seconds), so that
 * every time a frame hands out can be held against `now`.
 *
 * An instant is placed at `now + (instant - clientNow) / 1000`: its age on the display clock is its age on the client's
 * clock in the frame it is first seen. While the display clock runs (a match), an instant keeps the time it got then,
 * so that a time compared from frame to frame (a new order, a new notice) stays the same although the display clock
 * follows the server's ticks and not the client's milliseconds. Where the display clock stands still (the menus with
 * `now` 0, the countdown before the match clock starts) or jumps by more than a second, every instant is placed anew in
 * every frame, which keeps its age right. 0 stays 0: the client writes 0 for "never".
 */
class DisplayClock {
 public:
  /** Before a frame is laid: the frame's display time, whether the frame has one at all, the client's clock. */
  void begin(double frameNow, bool hasNow, std::optional<double> clientNowMs);
  /** An instant of the client's clock in milliseconds on the display clock (without a client clock: its seconds). */
  [[nodiscard]] double place(double ms);

 private:
  struct Placed {
    double display = 0;
    double seenMs = 0;
  };
  std::unordered_map<double, Placed> placed_;
  std::optional<double> clientNowMs_;
  double frameNow_ = 0;
  bool running_ = false;
  bool linked_ = false;
  double lastFrameNow_ = 0;
  double lastClientMs_ = 0;
};

class SeamFrame {
 public:
  /** Lays `frame` into the view and returns it; the frame returned before is gone. */
  const view::Frame& fill(const base::Json& frame);
  /** Lays `frame` into the view together with the live match's map geometry (`Frame::world`), fog values (`Frame::fog`)
   *  and, when given, the client's clock in ms, by which every time the client stamped is put on `Frame::now`
   *  (`DisplayClock`). */
  const view::Frame& fill(const base::Json& frame, const base::Null<base::Ref<Match>>& match, std::optional<double> clientNowMs = std::nullopt);
  /** The frame `fill` returned last (an empty frame of screen Boot before the first). */
  [[nodiscard]] const view::Frame& last() const { return frame_; }

 private:
  void attachMatch(const Match& match);

  view::Frame frame_;
  DisplayClock clock_;
  /** The texts behind the frame's string views: a deque, so that none moves while the frame is filled. */
  std::deque<std::string> strings_;
  /** The lists behind the frame's spans, each a `std::vector` of its element type. */
  std::vector<std::shared_ptr<void>> lists_;

  // Persistent map layout backing `Frame::world` (rebuilt only when a new match map loads) and eased fog buffer.
  view::World world_;
  const void* worldMapIdentity_ = nullptr;
  std::uint32_t worldRevision_ = 0;
  std::string worldId_;
  std::string worldName_;
  std::vector<std::uint8_t> worldOpen_;
  std::vector<view::BrushBed> worldBrush_;
  std::vector<std::vector<view::Vec2>> worldLanePoints_;
  std::vector<view::LanePath> worldLanes_;
  std::vector<view::BaseArea> worldBases_;

  const void* fogIdentity_ = nullptr;
  double fogVersion_ = -1;
  std::uint32_t fogRevision_ = 0;
  std::vector<float> fogValues_;
};

}  // namespace cl::client
