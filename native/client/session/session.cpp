// The client's life outside the picture of a match: the reference of native/client/session/session and loading.
// What packages/client/src/main.ts, lobby.ts and game/loading/matchLoader.ts do between them, without a page:
// which screen is up, home and room, the start of a match, loading with the common start of protocol 9, the
// reconnect into a running match, the way back to the room.
//
// Loading differs from the browser on purpose. The browser counts bytes it downloads; an installed game has none
// to download. The drawing side says how far it is with the LoadingProgress intent (models and sounds in memory,
// the world built, frames warmed, frame times settled), and the bar is loadingModel.ts's loadProgress over those
// parts with the download's share following the models. The words to the server are matchLoader.ts's: progress at
// most every 250 ms and only when the whole percent changed, `ready` repeated until the server has it, the clock
// anchored on the end of the countdown.
#include "client/session/session.h"

#include "base/inexact.h"
#include "client/frame/interface.h"
#include "client/frame/orders.h"
#include "client/game/predict.h"
#include "client/menu/operativeModel.h"
#include "client/menu/playModel.h"
#include "client/menu/roomModel.h"
#include "client/scripts/center.h"
#include "client/scripts/panel.h"
#include "client/session/client.h"

namespace cl::client {

namespace {

class ConnectionMatchLink : public MatchLink {
 public:
  explicit ConnectionMatchLink(base::Ref<Connection> net) : net(net) {}

  double command(sim::Command cmd) override { return net->command(cmd); }
  double reserve() override { return net->reserve(); }
  void commandAs(double n, sim::Command cmd) override { net->commandAs(n, cmd); }

 private:
  const base::Ref<Connection> net;
};

/** guide/guideProgress.ts: a step of the guides, remembered in the store under the browser's key and in this session. */
class StoredProgress : public GuideProgress {
 private:
  const base::Ref<Store> store;
  const std::string key;
  bool completedHere = false;

 public:
  StoredProgress(base::Ref<Store> store, std::string key) : store(store), key(key) {}

  bool completed() override {
    if (completedHere) return true;
    return store->get(key) == "1";
  }

  void complete() override {
    completedHere = true;
    store->set(key, "1");
  }
};

}  // namespace

static base::Record<std::string> ERRORS();

static constexpr auto figurePicker = operativeModel;

/** Which intent it is: the name of its struct in intents.h. */
std::string intentType(PlayerIntent i) {
  return base::str(i.get("type").orElse(base::Json{}));
}

/** Frames behind the screen before it may end (matchLoader.ts WARM_FRAMES). */
constexpr double WARM_FRAMES = 12;
/** The own progress goes to the server at most this often (matchLoader.ts REPORT_MS). */
constexpr double REPORT_MS = 250;

static base::Record<std::string> ERRORS() {
  static thread_local const base::Record<std::string> value = {
      {"unknownRoom", "There is no room with this code."},
      {"roomFull", "This room is full."},
      {"serverFull", "The server is full."},
      {"seatTaken", "That seat is taken."},
      {"notHost", "Only the host can do that."},
      {"noHumans", "Take a seat before you start."},
      {"notInLobby", "The match is already running."},
      {"version", "This game is older than the server. Update it."},
      {"queueRoom", "This match was made by the queue. Its seats are fixed."},
      {"scriptLevel", "This room’s automation level does not permit that script package."},
  };
  return value;
}

Session::Session(base::Ref<Connection> net, base::Ref<Store> store, base::Opt<base::Ref<LanOptions>> lan)
    : net(net),
      store(store),
      desk(base::create<SettingsDesk>(store)),
      settings(base::make<MatchSettings>({.attackMoveClick = desk->settings()->attackMoveClick, .lastHitMarker = desk->settings()->lastHitMarker})),
      sound(base::make<AudioSettings>(*desk->settings())),
      orders{base::create<BuildOrders>(store, base::none)},
      moveGuideProgress(base::create<StoredProgress>(store, MOVE_GUIDE_KEY)),
      firstCastProgress(base::create<StoredProgress>(store, FIRST_CAST_GUIDE_KEY)),
      scripts(base::create<ScriptCenter>(store, [net](protocol::ClientMessage message) { net->send(message); })),
      scriptsTile(base::create<ScriptsTileModel>(scripts)),
      lan(base::create<LanDesk>(lan.has() ? *lan : base::make<LanOptions>({}))),
      lanGiven(lan.has()),
      homeUrl(net->url) {
  const auto desk = this->desk;
  setKeyLabels([desk](std::string action) { return desk->label(action); });
  // lobby.ts `get figure()`: the Operative picked in an earlier visit, if it is one.
  const auto picked = store->get(FIGURE_KEY);
  if (picked.has() && base::enumFrom<protocol::FigureId>(*picked).has()) this->figure = *picked;
  this->followFigure();
  // The name of the last visit; an emptied one leaves the usual "Player".
  const auto named = store->get(NAME_KEY);
  if (named.has() && !base::trim(*named).empty()) this->name = *named;
  // Build orders saved while the menu knew no Operative were in force for none; the first that fits is, once.
  this->orders->adoptUnchosen();
}

void Session::followFigure() {
  base::Null<std::string> next = this->figure;
  if (!next.has() && this->room && this->room->you.has()) {
    const double you = *this->room->you;
    if (const auto seat = this->room->seats.find([&](base::Ref<protocol::SeatInfo> s) { return s->seat == you; })) next = base::str((*seat)->figure);
  }
  if (!next.has()) next = base::str(protocol::FIGURES()[0]);
  this->orders->setFigure(next);
}

void Session::applySettings() {
  const auto s = this->desk->settings();
  this->settings->attackMoveClick = s->attackMoveClick;
  this->settings->lastHitMarker = s->lastHitMarker;
  static_cast<AudioSettings&>(*this->sound) = *s;
  if (this->iface) {
    this->iface->damageNumbers = s->damageNumbers;
    this->iface->reducedMotion = s->reducedMotion;
    this->iface->ultimateCutIn = s->ultimateCutIn;
  }
}

/** main.ts, the listener on the connection: every message of the server, in order. */
void Session::onMessage(protocol::ServerMessage msg, double now) {
  if (const auto msgStart = msg.tryAs<protocol::ServerMessageStart>()) {
    const auto g = this->match;
    if (g && !g->ended && g->match->seat == msgStart->match->seat && g->match->mapId == msgStart->match->mapId)
      g->onMessage(msg, now);  // reconnect into the same match
    else
      this->startMatch(msgStart->match);
  } else if (const auto msgLoading = msg.tryAs<protocol::ServerMessageLoading>()) {
    this->loading = msgLoading->loading;
    this->loadingAt = now;
    this->sawLoading = true;
  } else if (msg.is<protocol::ViewMessage>() || msg.is<protocol::ServerMessageAck>() ||
             (msg.is<protocol::ServerMessageError>() && msg.as<protocol::ServerMessageError>()->n.has())) {
    if (this->match) this->match->onMessage(msg, now);
    if (const auto ack = msg.tryAs<protocol::ServerMessageAck>()) {
      if (this->iface) this->iface->onAck(ack->n, ack->q);
    } else if (const auto error = msg.tryAs<protocol::ServerMessageError>(); error && error->n.has()) {
      if (this->iface) this->iface->onRefused(*error->n, now);
    }
  }
  this->lobby(msg);
}

/** lobby.ts onMessage. */
void Session::lobby(protocol::ServerMessage msg) {
  switch (CL_GET(msg, t)) {
    case protocol::ServerMessageTag::welcome: {
      const auto welcome = msg.as<protocol::ServerMessageWelcome>();
      this->modes = welcome->modes;
      // Welcomed as somebody new: the server was started again or gave the seat up. It says nothing about the room
      // and the match it no longer has. (A game in the network watches over its host by itself, lanStep.)
      if (this->lan->state == LanState::Off && this->welcomedAs.has() && *this->welcomedAs != welcome->token) {
        if (this->serverLostAt.has() && (this->match ? !this->match->ended : this->room.has())) {
          this->serverStopped();
        } else if (this->room && (!this->match || this->match->ended)) {
          this->room = base::none;
          this->scripts->roomChanged(base::none);
          this->followFigure();
          this->figureSentTo = base::none;
          if (this->screen == Screen::Room) this->screen = Screen::Home;
        }
      }
      this->welcomedAs = welcome->token;
      if (this->screen == Screen::Boot) this->screen = Screen::Home;
      this->scripts->welcomed();
      if (!this->figure.orElse("").empty() && !this->room)
        this->net->send(base::make<protocol::ClientMessageFigure>({.figure = *base::enumFrom<protocol::FigureId>(*this->figure)}));
      break;
    }
    case protocol::ServerMessageTag::room: {
      const auto msgRoom = msg.as<protocol::ServerMessageRoom>();
      const bool changed = !this->room || this->room->code != msgRoom->room->code;
      this->room = msgRoom->room;
      this->scripts->roomChanged(msgRoom->room);
      this->followFigure();
      this->status = "";
      if (changed)
        this->quickStarting =
            this->pending == SessionPending::quick && msgRoom->room->isHost && msgRoom->room->state == protocol::RoomInfoState::lobby;
      // Home -> Loading directly for a quick match: its room is started at once and is not meant to be seen.
      if (!this->quickStarting && (this->screen == Screen::Home || this->screen == Screen::Boot)) this->screen = Screen::Room;
      const auto figure = this->figure;
      if (!figure.orElse("").empty() && msgRoom->room->state == protocol::RoomInfoState::lobby && this->figureSentTo != msgRoom->room->code) {
        this->figureSentTo = msgRoom->room->code;
        this->net->send(base::make<protocol::ClientMessageFigure>({.figure = *base::enumFrom<protocol::FigureId>(*figure)}));
      }
      if (changed) {
        if (this->quickStarting) this->net->send(base::make<protocol::ClientMessageStart>({}));
        this->pending = base::none;
      }
      break;
    }
    case protocol::ServerMessageTag::lobby:
      this->room = base::none;
      this->quickStarting = false;
      this->scripts->roomChanged(base::none);
      this->followFigure();
      this->figureSentTo = base::none;
      this->status = "";
      if (this->screen == Screen::Room) this->screen = Screen::Home;
      // Out of the room of a game in the network: that game is over for this player (lanStep goes home).
      if (this->lan->state == LanState::Hosting || this->lan->state == LanState::Joined) this->lanLeft = true;
      break;
    case protocol::ServerMessageTag::error: {
      const auto error = msg.as<protocol::ServerMessageError>();
      if (error->n.has()) return;
      this->pending = base::none;
      // A quick match that could not start: its room is the player's now.
      if (this->quickStarting && this->room && this->screen == Screen::Home) this->screen = Screen::Room;
      this->quickStarting = false;
      if (this->lan->state == LanState::Joining) {
        if (error->code == protocol::ErrorCode::roomFull) this->lanRefused = "full";
        if (error->code == protocol::ErrorCode::version) this->lanRefused = "version";
      }
      const auto specific = ERRORS().get(base::str(error->code));
      this->status = specific.has() ? *specific : error->detail.orElse(base::str(error->code));
      break;
    }
    default:
      return;
  }
}

/** main.ts startGame. */
void Session::startMatch(base::Ref<protocol::MatchStart> start) {
  this->start = start;
  this->match = base::create<Match>(start, base::create<ConnectionMatchLink>(this->net), this->settings);
  this->match->marksRouteEnd = this->marksRouteEnd;
  this->match->guides =
      base::create<Guides>(start->map, start->team, this->match->nav, this->moveGuideProgress, this->firstCastProgress, this->desk->label("shop"));
  this->builder = base::create<FrameBuilder>(start);
  const auto entry = start->roster.get(start->seat);
  this->orders->setFigure(entry ? base::Null<std::string>(base::str(entry->figure)) : base::none);
  this->iface = base::create<Interface>(start, *this->match, this->orders, this->sound);
  this->applySettings();
  this->beginScripts();
  this->quickStarting = false;
  this->screen = Screen::Loading;
  this->loading = base::none;
  this->own->progress = 0;
  this->own->ready = false;
  this->own->detail = "";
  this->parts = base::none;
  this->reportedAt = -base::Infinity;
  this->readySent = false;
  this->clockSet = false;
  this->sawLoading = false;
}

void Session::syncScriptKeys() {
  if (this->scripts->revision() == this->scriptKeysAt) return;
  this->scriptKeysAt = this->scripts->revision();
  const auto chosen = this->scripts->chosenKeys();
  if (chosen)
    this->desk->setScript((*chosen)->name, (*chosen)->actions);
  else
    this->desk->setScript(base::none, {});
}

void Session::beginScripts() {
  const auto start = *this->start;
  // The keys of the package that is about to be locked are its keys for this whole match.
  this->scriptKeysAt = -1;
  this->syncScriptKeys();
  const auto hooks = base::make<ScriptGameHooks>({
      .submit = [this](sim::Command command) -> base::Null<double> {
        if (!this->match) return base::none;
        return this->match->foreignCommand(command, ForeignCommandOrigin::script, clientNow());
      },
      .resume =
          [this](sim::Command command) {
            if (this->match) (void)this->match->foreignCommand(command, ForeignCommandOrigin::resume, clientNow());
          },
      .toast =
          [this](std::string text) {
            if (this->iface) this->iface->scriptToast(text, clientNow());
          },
      .halted =
          [this](std::string text) {
            if (this->iface) this->iface->scriptHalted(text, clientNow());
          },
  });
  const auto side = this->scripts->beginMatch(start, this->desk->scriptKeys(), hooks, this->desk->label("pauseScripts"));
  if (side->selection) (*this->match)->scripts = base::Ref<MatchScriptSide>(side);
}

/** main.ts leaveGame. */
void Session::leaveMatch() {
  if (this->match && !this->match->ended)
    this->net->send(base::make<protocol::ClientMessageLeave>({}));
  else if (this->room && this->room->kind == protocol::RoomInfoKind::queue)
    this->net->send(base::make<protocol::ClientMessageLeave>({}));
  this->scripts->endMatch();
  this->match = base::none;
  this->builder = base::none;
  this->iface = base::none;
  this->start = base::none;
  this->screen = this->room ? Screen::Room : Screen::Home;
}

void Session::identify(double now) {
  if (this->net->account) return;
  const auto name = base::trim(this->name);
  this->net->connect(name.empty() ? "Player" : name, now);
}

void Session::create(std::string mode, std::string map, bool quick, double now) {
  if (this->pending.has()) return;
  this->pending = quick ? SessionPending::quick : SessionPending::create;
  this->identify(now);
  this->net->send(
      base::make<protocol::ClientMessageCreate>({.mode = mode, .map = map, .bots = base::enumFrom<protocol::BotStyle>(base::str(this->bots))}));
}

// ---- A game in the local network (lan.h).

/** The store's key of the session token a host's server gave out; the own server's token stays under its own. */
const std::string LAN_TOKEN_KEY = "cyberlane.token.lan";
/** A host that has not put this game into its room after this long is not reached. */
constexpr double LAN_JOIN_MS = 6000;
/** A connection to the host that stays closed this long is lost for good. */
constexpr double LAN_LOST_MS = 12000;
/** The same for the own server on this computer, while a match runs. */
constexpr double SERVER_LOST_MS = 12000;

void Session::dropToHome() {
  if (this->match) {
    this->scripts->endMatch();
    this->match = base::none;
    this->builder = base::none;
    this->iface = base::none;
    this->start = base::none;
  }
  this->loading = base::none;
  this->room = base::none;
  this->scripts->roomChanged(base::none);
  this->followFigure();
  this->figureSentTo = base::none;
  this->pending = base::none;
  this->quickStarting = false;
  this->serverLostAt = base::none;
  this->status = "";
  this->screen = Screen::Home;
}

void Session::lanSwitch(std::string url, std::string tokenKey, double now) {
  this->dropToHome();
  this->welcomedAs = base::none;
  this->net->retarget(url, tokenKey);
  if (!url.empty()) this->identify(now);
}

void Session::lanHome(double now, std::string notice, std::string error) {
  this->lan->stopHost(now);
  this->lan->state = LanState::Off;
  this->lan->target = base::none;
  this->lan->lostAt = base::none;
  this->lan->notice = notice;
  this->lan->error = error;
  this->lanOpening = false;
  this->lanLeft = false;
  this->lanAsked = false;
  this->lanRefused = "";
  this->lanSwitch(this->homeUrl, "", now);
}

/** Whether a server's address is this computer's own (the server started with the game listens there). */
static bool onThisComputer(std::string url) {
  const auto scheme = base::indexOf(url, "://");
  const auto rest = scheme < 0 ? url : base::slice(url, scheme + 3);
  return base::startsWith(rest, "127.") || base::startsWith(rest, "localhost:") || base::startsWith(rest, "localhost/") ||
         base::startsWith(rest, "[::1]");
}

void Session::serverStopped() {
  const std::string gone = this->match ? "your match ended" : "your room closed";
  this->dropToHome();
  this->status = base::cat("The match server on this computer stopped, and ", gone, " with it. If Play does not work, restart the game.");
}

void Session::serverStep(double now) {
  // A game in the network has its own watch and words (lanStep); a server elsewhere may be out of reach for a while.
  // A room is watched as well: who leaves the match while the connection is down stands in it. A result stays.
  const bool watched = this->lan->state == LanState::Off && (this->match ? !this->match->ended : this->room.has()) && !this->net->displaced &&
                       onThisComputer(this->net->url);
  if (!watched) {
    this->serverLostAt = base::none;
    return;
  }
  if (this->net->status == NetStatus::open) {
    // Back, but only the welcome says whether the server still has this match.
    if (this->net->welcomed) this->serverLostAt = base::none;
    return;
  }
  if (!this->serverLostAt.has()) this->serverLostAt = now;
  // Refused: nothing listens there any more, and a match does not outlive its server.
  if ((this->net->failures >= 1 && this->net->lastFailure == "refused") || now - *this->serverLostAt > SERVER_LOST_MS) this->serverStopped();
}

void Session::lanStep(double now) {
  const auto desk = this->lan;
  const LanState state = desk->state;
  if (state == LanState::Off) return;
  if (state == LanState::Starting) {
    const LanHostCheck check = desk->checkHost(now);
    if (check == LanHostCheck::failed) desk->state = LanState::Off;
    if (check != LanHostCheck::ready) return;
    desk->state = LanState::Hosting;
    desk->lostAt = base::none;
    this->lanOpening = true;
    this->lanLeft = false;
    this->lanSwitch(desk->hostUrl(), LAN_TOKEN_KEY, now);
    return;
  }
  if (state == LanState::Joining) {
    const auto target = *desk->target;
    if (!this->lanRefused.empty()) {
      this->lanHome(now, "", lanFailureText(this->lanRefused, target));
    } else if (this->room) {
      desk->state = LanState::Joined;
      desk->lostAt = base::none;
      this->lanLeft = false;
    } else if (this->net->failures >= 1) {
      this->lanHome(now, "", lanFailureText(this->net->lastFailure, target));
    } else if (now - desk->since > LAN_JOIN_MS) {
      this->lanHome(now, "", lanFailureText(this->net->welcomed ? "no room" : "timed out", target));
    }
    return;
  }
  // Hosting and Joined.
  const bool hosting = state == LanState::Hosting;
  const std::string serverGone = "The server of your game stopped. The game has ended for everybody.";
  if (hosting && !desk->hostRuns()) {
    this->lanHome(now, serverGone, "");
    return;
  }
  if (this->lanLeft) {
    // Out of the room without having asked for it: the host's server closed the room, which is how a host's game ends.
    this->lanHome(now, hosting || this->lanAsked ? "" : "The host ended the game.", "");
    return;
  }
  if (this->net->status == NetStatus::open) {
    desk->lostAt = base::none;
  } else {
    if (!desk->lostAt.has()) desk->lostAt = now;
    // A machine that refuses the connection runs no game any more; one that does not answer may come back.
    if (this->net->failures >= 1 && this->net->lastFailure == "refused") {
      this->lanHome(now, hosting ? serverGone : "The host ended the game.", "");
      return;
    }
    if (now - *desk->lostAt > LAN_LOST_MS) {
      this->lanHome(now, hosting ? serverGone : "The connection to the host was lost.", "");
      return;
    }
  }
  if (hosting && this->lanOpening && this->net->welcomed && !this->room && !this->pending.has()) {
    const auto found = this->modes.find([&](base::Ref<protocol::ModeInfo> x) { return x->id == this->draft->mode; });
    const auto mode = found ? found : this->modes.get(0);
    if (!mode) return;
    this->lanOpening = false;
    this->create(mode->id, mode->maps.includes(this->draft->map) ? this->draft->map : mode->maps[0], false, now);
  }
}

bool Session::lanIntent(PlayerIntent i, double now) {
  const auto type = intentType(i);
  const auto desk = this->lan;
  if (type == "LanAddress") {
    desk->typed = base::str(i.get("text").orElse(base::Json{}));
    return true;
  }
  if (type == "LanHost") {
    if (desk->state != LanState::Off || this->match || this->room) return true;
    if (desk->startHost(now)) desk->state = LanState::Starting;
    return true;
  }
  if (type == "LanJoin") {
    if (desk->state != LanState::Off || this->match || this->room) return true;
    const auto given = base::trim(base::str(i.get("address").orElse(base::Json(""))));
    const auto text = given.empty() ? base::trim(desk->typed) : given;
    desk->notice = "";
    const auto target = parseLanAddress(text, desk->options->port);
    if (!target) {
      desk->error =
          text.empty()
              ? base::cat("Type the host's address first, for example 192.168.1.20:", desk->options->port, ". The host's screen shows it.")
              : base::cat("\"", base::slice(text, 0, 40),
                          "\" is not an address. Type it as the host's screen shows it, for example 192.168.1.20:", desk->options->port, ".");
      return true;
    }
    desk->error = "";
    desk->target = target;
    desk->state = LanState::Joining;
    desk->since = now;
    this->lanRefused = "";
    this->lanLeft = false;
    this->lanSwitch((*target)->url, LAN_TOKEN_KEY, now);
    return true;
  }
  if (type == "LanLeave") {
    if (desk->state == LanState::Off) return true;
    if (desk->state == LanState::Starting) {
      desk->stopHost(now);
      desk->state = LanState::Off;
      return true;
    }
    this->lanHome(now, "", "");
    return true;
  }
  return false;
}

/** Something the player did. Match intents go to the match; the rest is home, room and loading. */
void Session::intent(PlayerIntent i, double now) {
  // Settings and key bindings are changed on every screen, also with the shop open.
  if (this->desk->intent(i)) {
    this->applySettings();
    return;
  }
  // A game in the local network: host, join, leave.
  if (this->lanIntent(i, now)) return;
  // Leaving its room is the player's own doing (lanStep then goes home without a word about the host).
  if (intentType(i) == "RoomLeave" || (intentType(i) == "LeaveMatch" && this->match && !this->match->ended)) this->lanAsked = true;
  // Scripts: the tile of the menu and of a room.
  if (this->scriptsTile->intent(i)) return;
  const auto m = this->match;
  // Build orders: the tile of the menu, and its editor, which is the shop's sheet with endless Credits.
  if (this->orders->intent(i, now)) return;
  const auto type = intentType(i);
  // ---- Outside a match (lobby.ts, the actions of renderHome and renderRoom)
  if (type == "SetName") {
    this->name = base::str(i.get("name").orElse(base::Json{}));
    this->store->set(NAME_KEY, base::trim(this->name));
    return;
  }
  if (type == "SetCode") {
    this->code = base::str(i.get("code").orElse(base::Json{}));
    return;
  }
  if (type == "ChooseMode") {
    this->draft->mode = base::str(i.get("id").orElse(base::Json{}));
    return;
  }
  if (type == "ChooseMap") {
    this->draft->map = base::str(i.get("id").orElse(base::Json{}));
    return;
  }
  // While a game in the network is being started or joined, or is on, the connection is its server's: a room or a
  // quick match of the own server waits until the game is back there.
  if ((type == "CreateRoom" || type == "QuickPlay" || type == "JoinRoom") && this->lan->state != LanState::Off) return;
  // A quick match being started is on its way already: the home screen still up does not open another room.
  if ((type == "CreateRoom" || type == "QuickPlay" || type == "JoinRoom") && this->quickStarting) return;
  if (type == "CreateRoom" || type == "QuickPlay") {
    const auto found = this->modes.find([&](base::Ref<protocol::ModeInfo> x) { return x->id == this->draft->mode; });
    // The menu's Play is 1v1 against bots on that mode's first map (playModel's quick, Game.md). A mode chosen before
    // with ChooseMode, which no menu sends, is a trial's or a test's way to play another mode against bots.
    if (type == "QuickPlay" && !found) {
      const auto quick = playModel(this->modes, base::make<PlayModelDraft>({.mode = this->draft->mode, .map = this->draft->map}))->quick;
      if (quick) this->create(quick->mode, quick->map, true, now);
      return;
    }
    const auto mode = found ? found : this->modes.get(0);
    if (!mode) return;
    const auto map = mode->maps.includes(this->draft->map) ? this->draft->map : mode->maps[0];
    this->create(mode->id, map, intentType(i) == "QuickPlay", now);
    return;
  }
  if (type == "JoinRoom") {
    if (this->pending.has()) return;
    this->pending = SessionPending::join;
    this->identify(now);
    this->net->send(base::make<protocol::ClientMessageJoin>({.code = base::toUpperCase(base::trim(this->code))}));
    return;
  }
  if (type == "Reconnect") {
    this->net->reconnect(now);
    return;
  }
  if (type == "RoomConfigure") {
    const auto mode = base::str(i.get("mode").orElse(base::Json{}));
    const auto map = base::str(i.get("map").orElse(base::Json{}));
    const auto found = this->modes.find([&](base::Ref<protocol::ModeInfo> item) { return item->id == mode; });
    const base::Opt<base::Array<std::string>> validMaps = found ? base::Opt<base::Array<std::string>>(found->maps) : base::none;
    const auto value = i.get("bots").orElse(base::Json{});
    const auto bots = value == "default" || value == "programs" ? base::enumFrom<SessionBots>(value.asString()) : base::Opt<SessionBots>{};
    if (bots.has()) this->bots = *bots;
    this->net->send(base::make<protocol::ClientMessageConfig>(
        {.mode = mode,
         .map = !validMaps || validMaps->includes(map) ? map : validMaps->get(0).orElse(map),
         .bots = bots.has() ? base::enumFrom<protocol::BotStyle>(base::str(*bots)) : base::none,
         .automation = i.get("level").orElse(base::Json{}).truthy()
                           ? base::enumFrom<protocol::AutomationLevelName>(base::str(i.get("level").orElse(base::Json{})))
                           : base::none}));
    return;
  }
  if (type == "RoomSeatTake") {
    this->net->send(base::make<protocol::ClientMessageSeat>({.seat = i["id"].asNumber() < 0 ? base::Null<double>{} : i["id"].asNumber()}));
    return;
  }
  if (type == "RoomFigure") {
    this->figure = base::str(i.get("id").orElse(base::Json{}));
    // lobby.ts pick: the figure is the player's for later rooms and quick matches as well.
    this->store->set(FIGURE_KEY, *this->figure);
    this->followFigure();
    this->net->send(base::make<protocol::ClientMessageFigure>({.figure = *base::enumFrom<protocol::FigureId>(*this->figure)}));
    return;
  }
  if (type == "RoomStart") {
    this->net->send(base::make<protocol::ClientMessageStart>({}));
    return;
  }
  if (type == "RoomLeave") {
    this->net->send(base::make<protocol::ClientMessageLeave>({}));
    return;
  }
  if (type == "LeaveMatch") {
    this->leaveMatch();
    return;
  }
  if (type == "LoadingProgress") {
    this->progress(i, now);
    return;
  }
  if (!m) return;
  // The script of the match: the pause key and the chip's button, the chip's switches, the keys of its actions.
  if (type == "ScriptsPause" || type == "ScriptSwitch" || type == "ScriptKey") {
    const auto side = this->scripts->current();
    if (!side) return;
    if (type == "ScriptsPause") {
      (*side)->togglePause();
    } else if (type == "ScriptSwitch") {
      const auto domain = base::enumFrom<script::SwitchDomain>(base::str(i.get("what").orElse(base::Json{})));
      if (domain.has()) (*side)->setSwitch(*domain, i.get("on").orElse(base::Json{}) != false);
    } else {
      (*side)->key(base::str(i.get("action").orElse(base::Json{})), i.get("down").orElse(base::Json{}) != false);
    }
    return;
  }
  if (this->iface && this->iface->intent(i, now)) return;
  // While the shop is open the field takes no orders (input.ts, suspended).
  if (this->iface && this->iface->shopOpen && intentType(i) != "Pointer" && intentType(i) != "ShiftLayer") return;
  const auto v2 = [&](base::Json p) {
    return p.asObject();
  };
  const auto matchType = intentType(i);
  if (matchType == "Pointer") {
    m->setPointer(v2(i["ground"])["x"].asNumber(), v2(i["ground"])["y"].asNumber(),
                  i["hovered"].asNumber() < 0 ? base::Null<double>{} : i["hovered"].asNumber(), i.get("onMap").orElse(base::Json{}) != false);
    return;
  }
  if (matchType == "MoveTo") {
    m->moveTo(v2(i["pos"])["x"].asNumber(), v2(i["pos"])["y"].asNumber(), i.get("held").orElse(base::Json{}) == true, now);
    return;
  }
  if (matchType == "AttackUnit") {
    m->attackUnit(i["target"].asNumber(), now,
                  i.has("pos")
                      ? base::Null<base::Ref<Point>>(base::make<Point>({.x = v2(i["pos"])["x"].asNumber(), .y = v2(i["pos"])["y"].asNumber()}))
                      : base::Null<base::Ref<Point>>(base::none));
    return;
  }
  if (matchType == "AttackMoveTo") {
    m->attackMoveTo(v2(i["pos"])["x"].asNumber(), v2(i["pos"])["y"].asNumber(),
                    i["target"].asNumber() < 0 ? base::Null<double>{} : i["target"].asNumber(), now);
    return;
  }
  if (matchType == "Stop") {
    m->stop(now);
    return;
  }
  if (matchType == "AttackMoveMode") {
    m->attackMoveMode(i.get("on").orElse(base::Json{}) != false);
    return;
  }
  if (matchType == "ProgramDown") {
    const double slot = i["slot"].asNumber();
    const auto key = i.get("key").orElse(base::Json{});
    const auto shopKey = i.get("shopKey").orElse(base::Json{});
    std::string keyLabel = key.isNullish() ? "" : base::str(key);
    std::string shopLabel = shopKey.isNullish() ? "" : base::str(shopKey);
    if (keyLabel.empty() && slot >= 0 && slot < PROGRAM_SLOTS) keyLabel = this->desk->label(base::cat("program", slot + 1));
    if (shopLabel.empty()) shopLabel = this->desk->label("shop");
    m->programDown(slot, keyLabel, shopLabel, now);
    return;
  }
  if (matchType == "ProgramUp") {
    m->programUp(i["slot"].asNumber(), now);
    return;
  }
  if (matchType == "CancelAim") {
    m->cancel(now);
    return;
  }
  if (matchType == "UplinkKey") {
    m->uplinkKey(now);
    return;
  }
  if (matchType == "ShiftLayer") {
    m->shiftHeld = i.get("held").orElse(base::Json{}) == true;
    return;
  }
  if (matchType == "MinimapMove") {
    m->minimapMove(v2(i["pos"])["x"].asNumber(), v2(i["pos"])["y"].asNumber(), now);
    return;
  }
  return;
}

/** matchLoader.ts parts and advance: what the drawing side reported becomes the own progress. */
void Session::progress(PlayerIntent i, double now) {
  (void)now;
  if (this->own->ready) return;
  const auto n = [&](std::string k) {
    const auto v = i.get(k).orElse(0);
    return v.isNullish() ? 0 : v.isNumber() ? v.asNumber() : v.isBool() ? double(v.asBool()) : base::toNumber(base::str(v));
  };
  const auto models = base::make<LoadPartsModels>({.done = n("modelsDone"), .total = n("modelsTotal")});
  const auto parts = base::make<LoadParts>(
      {.bytes = base::make<LoadBytes>({.received = models->done, .expected = models->total, .kept = 0}),
       .models = models,
       .sounds = n("soundsDone") >= n("soundsTotal"),
       .built = n("built") >= 1,
       .frames = base::make<LoadPartsFrames>({.done = base::min(WARM_FRAMES, base::round(n("warm") * WARM_FRAMES)), .total = WARM_FRAMES}),
       .settled = i.get("settled").orElse(base::Json{}) == true});
  this->parts = parts;
  // Never backwards. A drawing side with steps of its own (the engine: pipelines, textures, the warm-up) says how far
  // the whole is and what it is doing; the bar is full only with its `ready`.
  if (i.has("share") && n("share") >= 0) {
    this->own->progress = base::max(this->own->progress, base::min(0.99, n("share")));
    this->own->detail = i.has("detail") ? base::str(i["detail"]) : "";
  } else {
    this->own->progress = base::max(this->own->progress, loadProgress(parts));
    this->own->detail = loadDetail(parts, 0);
  }
  if (this->own->progress >= 1 || i.get("ready").orElse(base::Json{}) == true) {
    this->own->progress = 1;
    this->own->ready = true;
  }
}

/** matchLoader.ts tell: tells the server what it does not know yet; after a reconnect it has forgotten the seat's state. */
void Session::tell(double now) {
  const auto start = this->start;
  const auto m = this->match;
  if (!start || !m) return;
  const auto s = this->loading;
  if (this->own->ready) {
    if (s && !s->ready.get(start->seat).orElse(false) && (!this->readySent || now - this->reportedAt >= REPORT_MS)) {
      this->net->send(base::make<protocol::ClientMessageReady>({}));
      this->readySent = true;
      this->reportedAt = now;
    }
    if (s && s->phase != protocol::MatchLoadingPhase::loading && !this->clockSet) {
      this->clockSet = true;
      if (s->phase == protocol::MatchLoadingPhase::countdown)
        m->startClock(this->loadingAt + s->ms, true);
      else
        m->startClock(now, false);
    }
    return;
  }
  const double known = s ? base::round(s->progress.get(start->seat).orElse(base::NaN) * 100) : 0;
  if (base::round(this->own->progress * 100) != known && now - this->reportedAt >= REPORT_MS) {
    this->net->send(base::make<protocol::ClientMessageLoading>({.progress = this->own->progress}));
    this->reportedAt = now;
  }
}

/** One drawn frame: the screen that is up, and what it shows. */
base::Record<base::Json> Session::frame(double now, double seconds) {
  const Json base = {{"screen", base::str(this->screen)},
                     {"connected", this->net->status == NetStatus::open},
                     {"ping", base::inexact::fround(this->net->stats->rttMs)}};
  this->lanStep(now);
  this->serverStep(now);
  // The hosts in the network are listened for on every screen: what arrived during a match must not look new after it.
  if (this->lanGiven) this->lan->listen(now);
  const bool open = this->net->status == NetStatus::open;
  if (this->wasOpen && !open) this->scripts->disconnected();
  // What was asked for on a closed connection never arrived, and what was asked before it closed may not have: the
  // player asks again. A room the server still has comes back with the reconnect, and is then shown.
  if (!open) {
    this->pending = base::none;
    this->quickStarting = false;
  }
  this->wasOpen = open;
  this->syncScriptKeys();
  const auto m = this->match;
  const auto start = this->start;
  if (!m || !start || !this->builder) {
    // lobby.ts render: home, or the room the client is in.
    const auto play = playModel(this->modes, base::make<PlayModelDraft>({.mode = this->draft->mode, .map = this->draft->map}));
    const auto home = homeModel(play, base::make<HomeState>({.name = this->net->account ? this->net->serverName.asString() : this->name,
                                                             .code = this->code,
                                                             .signedIn = this->net->account,
                                                             .searching = false,
                                                             .displaced = this->net->displaced,
                                                             .hasProfile = false,
                                                             .result = ""}));
    const std::string connection = this->net->status == NetStatus::open         ? "Online"
                                   : this->net->status == NetStatus::connecting ? "Connecting"
                                                                                : "Offline";
    const base::Json room =
        this->room ? base::Json(Json{
                         {"model", plain(base::toJson(roomModel(*this->room, this->modes)))},
                         {"picker", plain(base::toJson(figurePicker(base::enumFrom<protocol::FigureId>(this->figure.orElse("")),
                                                                    this->room->state != protocol::RoomInfoState::lobby || !this->room->you.has(),
                                                                    this->room->seats, this->room->you)))}})
                   : base::Json(nullptr);
    const auto o = this->orders->frame(now);
    const auto scripts = this->scriptsTile->frame(true);
    // The small cards' notes: what is chosen or signed in, empty while there is nothing.
    const Json notes{{"account", this->net->account ? this->net->serverName.asString() : std::string()},
                     {"orders", o->orders["note"]},
                     {"scripts", scripts["note"]}};
    const auto result = base.clone();
    result.assign(Json{{"settings", this->desk->model()},
                       {"delta", seconds},
                       {"home", Json{{"connection", connection}, {"model", plain(base::toJson(home))}, {"error", this->status}, {"notes", notes}}},
                       {"room", room},
                       {"scripts", scripts},
                       {"orders", plain(o->orders)},
                       {"orderEditor", plain(o->orderEditor)},
                       {"shop", o->shop ? plain(*o->shop) : base::Json(nullptr)}});
    // The reference client (the browser's, which the tapes hold) has no game in the network: the part is in the
    // frame of a client that was given the means for one (ClientOptions::lan; the seam always gives them).
    if (this->lanGiven) result.set("lan", base::Json(this->lan->frame(now)));
    return result;
  }
  // A server that speaks no loading (protocol 8) starts the clock with the first view.
  if (!this->sawLoading && m->latest && !this->clockSet) {
    this->clockSet = true;
    this->own->ready = true;
    m->startClock(now, false);
  }
  this->tell(now);
  const auto shown = loadingScreen(*start, this->loading, this->loadingAt, this->own, now);
  const auto fr = m->step(now, seconds * 1000);
  // When the countdown ends on the client's clock (the seam puts it on the display clock); 0 outside it.
  const double countdownEndsAt =
      this->loading && this->loading->phase == protocol::MatchLoadingPhase::countdown ? this->loadingAt + this->loading->ms : 0;
  const Json loading = {{"phase", !this->loading || this->loading->phase == protocol::MatchLoadingPhase::loading ? "Loading"
                                  : this->loading->phase == protocol::MatchLoadingPhase::countdown               ? "Countdown"
                                                                                                                 : "Go"},
                        {"map", shown->mapId},
                        {"mapName", shown->map},
                        {"mode", shown->mode},
                        {"seats", shown->teams.flatMap([&](base::Ref<LoadingTeam> t) {
                           return t->seats.map([&](base::Ref<LoadingSeat> s) {
                             return base::Json(Json{{"seat", s->seat},
                                                    {"name", s->name},
                                                    {"figure", base::str(s->figure)},
                                                    {"team", base::str(t->team)},
                                                    {"relation", t->own ? "Ally" : "Enemy"},
                                                    {"progress", base::inexact::fround(s->percent / 100)},
                                                    {"ready", s->state == LoadingSeatState::ready || s->state == LoadingSeatState::bot},
                                                    {"own", s->you},
                                                    {"bot", s->state == LoadingSeatState::bot},
                                                    {"late", s->state == LoadingSeatState::late},
                                                    {"label", s->label}});
                           });
                         })},
                        {"status", shown->status},
                        {"countdownEndsAt", countdownEndsAt},
                        {"joiningLate", !this->own->ready && this->loading && this->loading->phase != protocol::MatchLoadingPhase::loading}};
  if (m->live && this->screen == Screen::Loading && !shown->visible) this->screen = Screen::Match;
  if (m->ended && this->screen == Screen::Match) this->screen = Screen::Result;
  if (!fr) {
    const auto result = base.clone();
    result.assign(Json{{"settings", this->desk->model()}, {"screen", base::str(this->screen)}, {"delta", seconds}, {"loading", loading}});
    return result;
  }
  const auto frame = this->builder->build(*m, *fr, seconds, this->net->stats->rttMs, this->net->status == NetStatus::open);
  // matchBridge.ts syncUplink: the channel's loop and the sounds of its start, break, departure and arrival.
  if (this->iface) this->iface->audio->syncUplink(now, this->builder->uplinkChannels(), this->builder->uplinkTransitions);
  if (this->iface) this->iface->audio->matchSeen = !this->startWaitsForScreen || this->screen == Screen::Match || this->screen == Screen::Result;
  if (this->iface) this->iface->audio->everyEvent = this->everyEventSounds;
  if (this->iface) {
    this->iface->startNoticesInTurn = this->startWaitsForScreen;
    this->iface->onScreen = this->screen == Screen::Match || this->screen == Screen::Result;
  }
  const auto parts = this->iface ? base::toJson(this->iface->frame(*fr, now)).asObject() : Json{};
  const auto o = this->orders->frame(now);
  const auto result = frame.clone();
  result.assign(parts);
  // The script's chip, panel and drawing (game.ts scriptBody: a unit where the frame draws it).
  if (const auto side = this->scripts->current(); side && m->latest) {
    const auto view = *m->latest;
    const auto predictor = m->predictor;
    const auto body = [m, view, predictor](double id) -> base::Null<base::Ref<OverlayBody>> {
      if (id == view->self->id)
        return view->self->alive
                   ? base::Null<base::Ref<OverlayBody>>(base::make<OverlayBody>({.x = predictor->x, .y = predictor->y, .radius = view->self->radius}))
                   : base::none;
      if (!m->hidden.has(id))
        if (const auto p = m->lastPos.get(id)) return base::make<OverlayBody>({.x = (*p)->x, .y = (*p)->y, .radius = (*p)->radius});
      const auto s = view->structures.find(
          [&](base::Ref<sim::StructureView> x) { return x->id == id && x->visible && x->status == sim::StructureViewStatus::up; });
      return s ? base::Null<base::Ref<OverlayBody>>(base::make<OverlayBody>({.x = s->x, .y = s->y, .radius = s->radius})) : base::none;
    };
    result.set("scriptHud", (*side)->hud(view->tick, body));
  }
  result.assign(Json{{"settings", this->desk->model()},
                     {"scripts", this->scriptsTile->frame(false)},
                     {"orders", plain(o->orders)},
                     {"orderEditor", plain(o->orderEditor)},
                     {"screen", base::str(this->screen)},
                     {"loading", loading}});
  return result;
}

}  // namespace cl::client
