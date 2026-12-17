// What the loading screen shows (it is there so that all players start in step and the world can be built in
// full): the map, both teams with their figures and every player's progress, then the
// countdown to the match clock. Pure: the screen (loadingView.ts) only draws this.
#include "client/game/loading/loadingModel.h"
#include "client/menu/playModel.h"

namespace cl::client {

namespace {
struct Weights;
struct ShareP;
}  // namespace

static base::Ref<Weights> WEIGHTS();
static double share(base::Ref<ShareP> p);
static double downloaded(base::Ref<LoadParts> p);
static std::string megabytes(double bytes);

// Shares of the bar: at the quality Meshy delivers the download is most of the wait, building the models next.
namespace {
struct Weights {
  double download;
  double models;
  double sounds;
  double built;
  double frames;
  double settled;
};
CL_FIELDS(Weights, download, models, sounds, built, frames, settled);
}  // namespace

static base::Ref<Weights> WEIGHTS() {
  static thread_local const auto value =
      base::make<Weights>({.download = 0.45, .models = 0.25, .sounds = 0.05, .built = 0.05, .frames = 0.1, .settled = 0.1});
  return value;
}

namespace {
struct ShareP {
  double done;
  double total;
};
CL_FIELDS(ShareP, done, total);
}  // namespace

static double share(base::Ref<ShareP> p) {
  return p->total > 0 ? base::min(1, p->done / p->total) : 1;
}

/** What has arrived of what was announced, a kept copy counting as arrived; all of it once every model is built. */
static double downloaded(base::Ref<LoadParts> p) {
  if (p->models->done >= p->models->total) return 1;
  const auto all = p->bytes->expected + p->bytes->kept;
  return all > 0 ? base::min(1, (p->bytes->received + p->bytes->kept) / all) : 0;
}

/** The own progress, 0 to 1; 1 only when every part is done. */
double loadProgress(base::Ref<LoadParts> p) {
  const auto sum =
      WEIGHTS()->download * downloaded(p) + WEIGHTS()->models * share(base::make<ShareP>({.done = p->models->done, .total = p->models->total})) +
      WEIGHTS()->sounds * (p->sounds ? 1 : 0) + WEIGHTS()->built * (p->built ? 1 : 0) +
      WEIGHTS()->frames * share(base::make<ShareP>({.done = p->frames->done, .total = p->frames->total})) + WEIGHTS()->settled * (p->settled ? 1 : 0);
  return base::min(1, base::max(0, base::round(sum * 1000) / 1000));
}

/** Megabytes as the screen writes them: whole above ten, one decimal below. */
static std::string megabytes(double bytes) {
  const auto mb = bytes / 1e6;
  return mb >= 10 ? base::str(base::round(mb)) : base::toFixed(mb, 1);
}

/** The own loading in words: what is downloaded, how fast, what came from this computer, what is built. */
std::string loadDetail(base::Ref<LoadParts> p, double rate) {
  const auto models = base::cat("building ", p->models->done, " of ", p->models->total, " models");
  if (p->models->done < p->models->total) {
    const auto kept = p->bytes->kept > 0 ? base::cat(" · ", megabytes(p->bytes->kept), " MB from this computer") : "";
    if (p->bytes->expected == 0)
      return p->bytes->kept > 0 ? base::cat("Loading from this computer · ", megabytes(p->bytes->kept), " MB · ", models)
                                : base::cat("Starting the downloads · ", models);
    const auto speed = rate > 0 ? base::cat(" · ", megabytes(rate), " MB/s") : "";
    return base::cat("Downloading ", megabytes(p->bytes->received), " of ", megabytes(p->bytes->expected), " MB", speed, kept, " · ", models);
  }
  return p->settled ? "Ready" : "Drawing the match";
}

/** `status` with `statusAt`: the server's last word and when it came (performance.now()); `now` the same clock. */
base::Ref<LoadingScreen> loadingScreen(base::Ref<protocol::MatchStart> match, base::Null<base::Ref<protocol::MatchLoading>> status, double statusAt,
                                       base::Ref<OwnLoading> own, double now) {
  const auto phase = status ? status->phase : protocol::MatchLoadingPhase::loading;
  const auto left = status ? base::max(0, status->ms - (now - statusAt)) : 0;
  const auto seats = match->roster.map([&](base::Ref<protocol::RosterEntry> r) {
    const auto you = r->seat == match->seat;
    const auto ready = you ? own->ready : (status ? status->ready.get(r->seat).orElse(r->bot != base::none) : r->bot != base::none);
    const auto progress = you ? own->progress : (status ? status->progress.get(r->seat).orElse(0) : 0);
    const auto state = r->bot != base::none                            ? LoadingSeatState::bot
                       : ready                                         ? LoadingSeatState::ready
                       : phase == protocol::MatchLoadingPhase::loading ? LoadingSeatState::loading
                                                                       : LoadingSeatState::late;
    const auto percent = state == LoadingSeatState::bot || state == LoadingSeatState::ready ? 100 : base::min(99, base::floor(progress * 100));
    const auto label = state == LoadingSeatState::bot     ? "Bot"
                       : state == LoadingSeatState::ready ? "Ready"
                       : state == LoadingSeatState::late  ? base::cat("Joins late · ", percent, " %")
                                                          : base::cat(percent, " %");
    return base::make<LoadingSeat>(
        {.seat = r->seat, .name = r->name, .figure = r->figure, .you = you, .state = state, .percent = percent, .label = label});
  });
  const auto teams = base::Array<sim::TeamName>{sim::TeamName::A, sim::TeamName::B}.map([&](sim::TeamName team) {
    return base::make<LoadingTeam>({
        .team = team,
        .title = team == match->team ? "Your team" : "Enemy team",
        .own = team == match->team,
        .seats = seats.filter([&](base::Ref<LoadingSeat> s) { return match->roster[s->seat]->team == team; }),
    });
  });
  if (teams[1]->own) teams.reverse();
  const auto waiting = seats.filter([&](base::Ref<LoadingSeat> s) { return s->state == LoadingSeatState::loading && !s->you; }).length();
  const auto seconds = base::ceil(left / 1000);
  std::string statusText;
  if (!own->ready)
    statusText = phase == protocol::MatchLoadingPhase::loading ? base::cat(base::min(99, base::floor(own->progress * 100)), " % · ", own->detail)
                                                               : base::cat("The match has started · you join when loaded · ", own->detail);
  else if (phase != protocol::MatchLoadingPhase::loading)
    statusText = "Everybody is in";
  else
    statusText = base::cat("Waiting for ", waiting, " ", waiting == 1 ? "player" : "players", " · the match starts at the latest in ", seconds, " s");
  return base::make<LoadingScreen>({
      .visible = !(own->ready && phase != protocol::MatchLoadingPhase::loading),
      .mapId = match->mapId,
      .map = mapLabel(match->mapId),
      .mode = modeLabel(match->modeId),
      .teams = teams,
      .status = statusText,
      .countdown = own->ready && phase == protocol::MatchLoadingPhase::countdown && left > 0 ? base::Null<double>(base::max(1, seconds)) : base::none,
  });
}

}  // namespace cl::client
