// What the loading screen shows (it is there so that all players start in step and the world can be built in
// full): the map, both teams with their figures and every player's progress, then the
// countdown to the match clock. Pure: the screen (loadingView.ts) only draws this.
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"
#include "sim/content/data.h"

namespace cl::client {

/** The models' bytes since the match began to load (downloads.ts). */
struct LoadBytes {
  /** Arrived over the network. */
  double received;
  /** Announced by the downloads started so far. */
  double expected;
  /** Taken from the copies kept on this computer. */
  double kept;
};
CL_FIELDS(LoadBytes, received, expected, kept);

struct LoadPartsModels {
  double done;
  double total;
};
CL_FIELDS(LoadPartsModels, done, total);

struct LoadPartsFrames {
  double done;
  double total;
};
CL_FIELDS(LoadPartsFrames, done, total);

/** How far the own client has got, by part (matchLoader.ts). */
struct LoadParts {
  base::Ref<LoadBytes> bytes;
  /** Models built (world parts and figures that arrived or failed), of all the match needs. */
  base::Ref<LoadPartsModels> models;
  bool sounds;
  /** The world view is built with the whole kit. */
  bool built;
  /** Frames drawn behind the screen, of those the warm-up needs. */
  base::Ref<LoadPartsFrames> frames;
  /** Nothing is loading any more for the start view (buildings and fixtures stream by what the camera sees). */
  bool settled;
};
CL_FIELDS(LoadParts, bytes, models, sounds, built, frames, settled);

/** The own progress, 0 to 1; 1 only when every part is done. */
double loadProgress(base::Ref<LoadParts> p);

/** The own loading in words: what is downloaded, how fast, what came from this computer, what is built. */
std::string loadDetail(base::Ref<LoadParts> p, double rate);

CL_ENUM(LoadingSeatState, bot, loading, ready, late);

struct LoadingSeat {
  double seat;
  std::string name;
  protocol::FigureId figure;
  bool you;
  /** "bot": ready by nature; "late": the clock runs without this player, who joins when loaded. */
  LoadingSeatState state;
  /** 0 to 100. */
  double percent;
  std::string label;
};
CL_FIELDS(LoadingSeat, seat, name, figure, you, state, percent, label);

struct LoadingTeam {
  sim::TeamName team;
  std::string title;
  bool own;
  base::Array<base::Ref<LoadingSeat>> seats;
};
CL_FIELDS(LoadingTeam, team, title, own, seats);

struct LoadingScreen {
  /** False once the own client is ready and the server counts down or runs the clock. */
  bool visible;
  /** The map's id, for its key image. */
  std::string mapId;
  std::string map;
  std::string mode;
  /** The own team first. */
  base::Array<base::Ref<LoadingTeam>> teams;
  std::string status;
  /** Seconds left in the countdown, shown over the match; null outside it. */
  base::Null<double> countdown;
};
CL_FIELDS(LoadingScreen, visible, mapId, map, mode, teams, status, countdown);

struct OwnLoading {
  double progress;
  bool ready;
  /** The own loading in words (loadDetail). */
  std::string detail;
};
CL_FIELDS(OwnLoading, progress, ready, detail);

/** `status` with `statusAt`: the server's last word and when it came (performance.now()); `now` the same clock. */
base::Ref<LoadingScreen> loadingScreen(base::Ref<protocol::MatchStart> match, base::Null<base::Ref<protocol::MatchLoading>> status, double statusAt,
                                       base::Ref<OwnLoading> own, double now);

}  // namespace cl::client
