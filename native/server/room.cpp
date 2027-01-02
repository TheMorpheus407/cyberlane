// A room: a code, a mode and map, members, seats, and at most one running match. Free seats are played by the
// mode's default bots, which run in the server behind the same filtered view a remote client receives.
#include "server/room.h"

#include <ctime>

#include "protocol/validate.h"
#include "server/session.h"

namespace cl::server {

static std::string stamp(std::time_t d);

static std::string stamp(std::time_t d) {
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &d);
#else
  localtime_r(&d, &local);
#endif
  const auto p = [&](double n) {
    return base::padStart(base::str(n), 2, "0");
  };
  return base::cat(local.tm_year + 1900, p(local.tm_mon + 1), p(local.tm_mday), "-", p(local.tm_hour), p(local.tm_min), p(local.tm_sec));
}

base::Array<std::string> PROGRAM_BOT_ROTATION() {
  static thread_local const base::Array<std::string> value = {"poke", "burst", "zone", "tank", "assassin", "onhit"};
  return value;
}

Room::Room(std::string code, base::Ref<RoomServices> services, std::string modeId, std::string mapId)
    : modeId(modeId), mapId(mapId), code(code), services(services) {
  seats = base::Array<base::Null<base::Ref<Session>>>::filled(mode()->teamSize * 2, base::none);
  automation = protocol::automationOfMode(mode()->automation);
}

/** The claim of a seated player as the room shows it: only while it stays within the room's level. */
base::Null<base::Ref<protocol::ScriptClaim>> Room::claimOf(base::Ref<Session> s, double seat) {
  if (match) return matchScripts.get(seat).orElse(base::none);
  return s->script && protocol::automationWithin(*base::enumFrom<protocol::AutomationLevelName>(base::str(s->script->level)), automation)
             ? s->script
             : base::none;
}

/** A player says which script package their client will run (or none). Only before the match. */
base::Null<protocol::ErrorCode> Room::claimScript(base::Ref<Session> s, base::Null<base::Ref<protocol::ScriptClaim>> script) {
  if (match) return protocol::ErrorCode::notInLobby;
  if (script && !protocol::automationWithin(*base::enumFrom<protocol::AutomationLevelName>(base::str(script->level)), automation)) {
    // The claim is dropped, so that the room never shows a package its level does not permit.
    s->script = base::none;
    broadcast();
    return protocol::ErrorCode::scriptLevel;
  }
  s->script = script;
  broadcast();
  return base::none;
}

base::Ref<sim::ModeData> Room::mode() {
  const auto m = services->catalog->mode(modeId);
  if (!m) throw base::Error(base::cat("unknown mode ", modeId));
  return *m;
}

RoomState Room::state() {
  return match ? RoomState::running : RoomState::lobby;
}

bool Room::full() {
  return members.length() >= services->maxMembers;
}

base::Null<double> Room::seatOf(base::Ref<Session> s) {
  const double i = seats.indexOf(s);
  return i == -1 ? base::Null<double>(base::none) : i;
}

base::Ref<BotForResult> Room::botFor(double seat) {
  const auto roster = mode()->defaultBots.orElse({});
  const double slot = base::mod(seat, mode()->teamSize);
  const auto spec = roster.get(slot);
  const std::string lane = spec ? spec->lane : [&] {
    const auto first = services->catalog->load(modeId, mapId)->map->lanes.get(0);
    return first ? first->id : "mid";
  }();
  const base::Null<std::string> fixed = fixedBots ? fixedBots->get(seat).orElse(base::none) : base::none;
  if (fixed.has() && !fixed->empty()) return base::make<BotForResult>({.bot = *fixed, .lane = lane});
  if (bots == protocol::BotStyle::programs) {
    // Decision (M2/M3 merge): Program bots take the Program builds in a fixed rotation; team B starts half-way
    // through it, so that a 1v1 or 2v2 pits different builds against each other.
    const double team = seat < mode()->teamSize ? 0 : 1;
    return base::make<BotForResult>({.bot = PROGRAM_BOT_ROTATION()[base::mod(slot + team * 3, PROGRAM_BOT_ROTATION().length())], .lane = lane});
  }
  return spec ? base::make<BotForResult>({.bot = spec->type, .lane = lane}) : base::make<BotForResult>({.bot = "laner", .lane = lane});
}

sim::TeamName Room::teamOf(double seat) {
  return seat < mode()->teamSize ? sim::TeamName::A : sim::TeamName::B;
}

/**
 * The Operative of every seat. A seated human plays the figure they chose; every other seat (bots, humans without a
 * choice) takes the figures in the order of FIGURES, leaving out those the seated humans chose while there are
 * enough left, so that bots look different from the humans and from each other. Two humans may choose the same.
 */
base::Array<protocol::FigureId> Room::figures() {
  if (match) return matchFigures.slice();
  const base::Set<protocol::FigureId> chosen;
  for (const auto& s : seats)
    if (s && s->figure.has()) chosen.add(*s->figure);
  const auto free = protocol::FIGURES().filter([&](protocol::FigureId f) { return !chosen.has(f); });
  const auto rotation = free.length() > 0 ? free : protocol::FIGURES().slice();
  double k = 0;
  return seats.map([&](base::Null<base::Ref<Session>> s) { return s && s->figure.has() ? *s->figure : rotation[base::mod(k++, rotation.length())]; });
}

/** A player picks the Operative they play; it follows them to any seat. Only before the match. */
base::Null<protocol::ErrorCode> Room::chooseFigure(base::Ref<Session> s, protocol::FigureId figure) {
  if (match) return protocol::ErrorCode::notInLobby;
  s->figure = figure;
  broadcast();
  return base::none;
}

base::Ref<protocol::RoomInfo> Room::info(base::Ref<Session> viewer) {
  const auto figures = this->figures();
  const auto seats = this->seats.map([&](base::Null<base::Ref<Session>> s, double seat) {
    const auto team = teamOf(seat);
    const double slot = base::mod(seat, mode()->teamSize);
    const base::Null<base::Ref<protocol::SeatInfoHuman>> human = s ? humanInfo(*s, seat) : nullptr;
    const auto bot = botFor(seat);
    return base::make<protocol::SeatInfo>(
        {.seat = seat, .team = team, .slot = slot, .human = human, .bot = bot->bot, .lane = bot->lane, .figure = figures[seat]});
  });
  return base::make<protocol::RoomInfo>(
      {.code = code,
       .mode = modeId,
       .map = mapId,
       .state = *base::enumFrom<protocol::RoomInfoState>(base::str(state())),
       .hostName = host ? host->roomName : "",
       .isHost = host == viewer,
       .you = seatOf(viewer),
       .seats = seats,
       .watching = members.filter([&](base::Ref<Session> m) { return !seatOf(m).has(); }).map([&](base::Ref<Session> m) { return m->roomName; }),
       .lastWinner = lastWinner.has() ? base::enumFrom<protocol::RoomInfoLastWinner>(base::str(*lastWinner)) : base::none,
       .bots = bots,
       .kind = base::enumFrom<protocol::RoomInfoKind>(base::str(kind)),
       .ranked = ranked,
       .automation = match ? matchAutomation : automation});
}

base::Ref<protocol::SeatInfoHuman> Room::humanInfo(base::Ref<Session> s, double seat) {
  const auto human = base::make<protocol::SeatInfoHuman>({.name = s->roomName, .connected = s->connected()});
  if (s->account) human->account = true;
  const auto tier = seatTiers.get(seat).orElse(base::none);
  if (ranked && s->account && tier.has() && !tier->empty()) human->tier = *tier;
  const auto script = claimOf(s, seat);
  if (script) human->script = *script;
  return human;
}

/** Two members never look the same in the list: "Neo" and "Neo (2)". */
void Room::nameMember(base::Ref<Session> s) {
  for (double n = 1;; n++) {
    const std::string number = n == 1 ? "" : base::cat(" (", n, ")");
    const std::string name = n == 1 ? s->name : protocol::sanitizeName(s->name, protocol::MAX_NAME_LENGTH - base::length(number), "") + number;
    if (members.some([&](base::Ref<Session> m) { return m != s && m->roomName == name; })) continue;
    s->roomName = name;
    return;
  }
}

void Room::rename(base::Ref<Session> s, std::string name) {
  if (s->name == name) return;
  s->name = name;
  nameMember(s);
}

void Room::broadcast() {
  for (const auto& m : members) m->send(base::make<protocol::ServerMessageRoom>({.room = info(m)}));
}

void Room::add(base::Ref<Session> s) {
  if (members.includes(s)) return;
  members.push(s);
  s->room = base::self(this);
  nameMember(s);
  if (!host && kind == RoomKind::custom) host = s;
  if (match) {
    // The seat goes back to the session that held it, or (a new connection of the same player) to its account.
    double seat = owners.indexOf(s->token);
    if (seat == -1 && s->account) seat = seatAccounts.indexOf(s->account->id);
    if (seat != -1 && !seats[seat]) {
      seats.set(seat, s);
      owners.set(seat, s->token);
      leftSeats.set(seat, false);
      lastOnSeat.set(seat, s);
      resume(s);
    }
  } else if (kind == RoomKind::custom) {
    autoSeat(s);
  }
  broadcast();
}

/**
 * A new connection of the same account takes over an older session's place: membership, seat, host role. The
 * room never sees the member leave, so a running match goes on and nobody is marked as having left.
 */
void Room::handover(base::Ref<Session> old, base::Ref<Session> s) {
  const double i = members.indexOf(old);
  if (i == -1 || members.includes(s)) return;
  members.set(i, s);
  old->room = base::none;
  s->room = base::self(this);
  nameMember(s);
  const double seat = seats.indexOf(old);
  if (seat != -1) {
    seats.set(seat, s);
    if (match) {
      owners.set(seat, s->token);
      lastOnSeat.set(seat, s);
    }
  }
  if (host == old) host = s;
  s->encoder->reset();
}

/** Queue rooms: puts a member on the seat the matchmaker chose. */
void Room::place(base::Ref<Session> s, double seat) {
  if (!members.includes(s)) {
    members.push(s);
    s->room = base::self(this);
    nameMember(s);
  }
  seats.set(seat, s);
}

/** Whether two players of one address would face each other in a match with others (room.h). */
bool Room::sharedAddress(base::Null<base::Ref<Session>> s, double seat) {
  const double n = mode()->teamSize;
  const auto seated = seats.map([&](base::Null<base::Ref<Session>> x, double i) { return i == seat ? s : s && x == s ? base::none : x; });
  // An address that is not known (Session::address is empty) is nobody's.
  const auto addresses = [&](double team) {
    return seated.slice(team * n, team * n + n)
        .filter([](base::Null<base::Ref<Session>> x) { return x && !x->address.empty(); })
        .map([](base::Null<base::Ref<Session>> x) { return x->address; });
  };
  const auto a = addresses(0);
  const auto b = addresses(1);
  const auto all = a.concat(b);
  return a.some([&](const std::string& x) { return b.includes(x) && (!s || x == s->address); }) &&
         all.some([&](const std::string& x) { return x != all[0]; });
}

/** First free seat on the team with fewer humans; where Limits::addressOneTeam holds, one the address may take (room.h). */
void Room::autoSeat(base::Ref<Session> s) {
  const double n = mode()->teamSize;
  const auto humans = [&](double team) {
    return seats.slice(team * n, team * n + n).filter([&](base::Null<base::Ref<Session>> x) { return x.has(); }).length();
  };
  const auto order = humans(0) <= humans(1) ? base::Array<double>{0, 1} : base::Array<double>{1, 0};
  for (const double team : order) {
    for (double i = team * n; i < team * n + n; i++) {
      if (!seats[i] && !(services->addressOneTeam && sharedAddress(s, i))) {
        seats.set(i, s);
        return;
      }
    }
  }
}

void Room::remove(base::Ref<Session> s) {
  const double i = members.indexOf(s);
  if (i == -1) return;
  members.splice(i, 1);
  const auto seat = seatOf(s);
  if (seat.has()) {
    seats.set(*seat, base::none);
    if (match) leftSeats.set(*seat, true);
    if (loading) loading->drop(*seat);
  }
  if (s->room == base::self(this)) s->room = base::none;
  if (host == s) {
    const auto connected = members.find([&](base::Ref<Session> m) { return m->connected(); });
    host = connected ? connected : members.get(0);
  }
  broadcast();
}

base::Null<protocol::ErrorCode> Room::configure(base::Ref<Session> by, std::string modeId, std::string mapId, base::Opt<protocol::BotStyle> bots,
                                                base::Opt<protocol::AutomationLevelName> automation) {
  if (kind == RoomKind::queue) return protocol::ErrorCode::queueRoom;
  if (host != by) return protocol::ErrorCode::notHost;
  if (match) return protocol::ErrorCode::notInLobby;
  const auto mode = services->catalog->mode(modeId);
  if (!mode) return protocol::ErrorCode::unknownMode;
  if (!services->catalog->has(modeId, mapId)) return protocol::ErrorCode::unknownMap;
  if (bots.has()) this->bots = *bots;
  const auto before = this->automation;
  // The level the host names; a new mode without one brings its own.
  if (automation.has())
    this->automation = *automation;
  else if (modeId != this->modeId)
    this->automation = protocol::automationOfMode(mode->automation);
  if ((modeId != this->modeId || mapId != this->mapId || this->automation != before) && members.some([&](base::Ref<Session> m) { return m != by; }))
    changedAt = base::nowMs();
  if (modeId == this->modeId && mapId == this->mapId) {
    broadcast();
    return base::none;
  }
  const auto seated = seats.filter([&](base::Null<base::Ref<Session>> x) { return x.has(); });
  this->modeId = modeId;
  this->mapId = mapId;
  seats = base::Array<base::Null<base::Ref<Session>>>::filled(this->mode()->teamSize * 2, base::none);
  for (const auto& s : seated) autoSeat(*s);
  broadcast();
  return base::none;
}

base::Null<protocol::ErrorCode> Room::takeSeat(base::Ref<Session> s, base::Null<double> seat) {
  if (kind == RoomKind::queue) return protocol::ErrorCode::queueRoom;
  if (match) return protocol::ErrorCode::notInLobby;
  if (!seat.has()) {
    const auto cur = seatOf(s);
    if (cur.has()) seats.set(*cur, base::none);
    broadcast();
    return base::none;
  }
  if (*seat < 0 || *seat >= seats.length()) return protocol::ErrorCode::badSeat;
  const auto holder = seats[*seat];
  if (holder == s) return base::none;
  if (holder) return protocol::ErrorCode::seatTaken;
  if (services->addressOneTeam && sharedAddress(s, *seat)) return protocol::ErrorCode::badSeat;
  const auto cur = seatOf(s);
  if (cur.has()) seats.set(*cur, base::none);
  seats.set(*seat, s);
  broadcast();
  return base::none;
}

base::Null<protocol::ErrorCode> Room::start(base::Ref<Session> by) {
  if (kind == RoomKind::queue) return protocol::ErrorCode::queueRoom;
  if (host != by) return protocol::ErrorCode::notHost;
  if (match) return protocol::ErrorCode::notInLobby;
  if (!seats.some([&](base::Null<base::Ref<Session>> s) { return s.has(); })) return protocol::ErrorCode::noHumans;
  if (startsIn() > 0) return protocol::ErrorCode::rateLimited;
  if (services->addressOneTeam && sharedAddress()) return protocol::ErrorCode::badSeat;
  if (services->admits.has() && !(*services->admits)(base::self(this))) return protocol::ErrorCode::serverFull;
  begin();
  return base::none;
}

/** Milliseconds until the host may start; whoever is alone in the room has nobody to wait for. */
double Room::startsIn() {
  if (changedAt == 0 || members.length() < 2) return 0;
  return base::max(0, changedAt + services->startDelayMs - base::nowMs());
}

void Room::ordered(double seat, const sim::Command& cmd) {
  const auto hand = hands.get(seat).orElse(base::none);
  if (!hand) return;
  const std::string odd = hand->ordered(cmd, (services->clock.has() ? *services->clock : REAL_CLOCK())->now());
  if (!odd.empty()) services->log(base::cat("room ", code, ": seat ", seat, " plays at the level \"", matchAutomation, "\" as no hand does: ", odd));
}

/** Starts the match with the seats as they are. Queue rooms are started by the matchmaker, others by their host. */
void Room::begin() {
  if (match) return;
  const auto basis = services->catalog->basis(modeId, mapId);
  const double seed = services->nextSeed();
  const auto plans = seats.map([&](base::Null<base::Ref<Session>> s, double seat) -> SeatPlan {
    if (s) return base::make<SeatPlanHuman>({});
    const auto bot = botFor(seat);
    return base::make<SeatPlanBot>({.bot = bot->bot, .lane = bot->lane});
  });
  const base::Null<std::string> logFile =
      services->logDir.has() && !services->logDir->empty()
          ? base::Null<std::string>(*services->logDir + "/" +
                                    base::cat(mapId, "-", modeId, "-", code, "-", stamp(std::time(nullptr)), "-seed", seed, ".log.jsonl"))
          : base::none;
  const auto self = base::self(this);
  // The room owns the match: what the match calls back holds the room weakly, so that a match somebody else still
  // holds (a hook, a test) does not keep the room, its sessions and its services alive after the room is closed.
  const base::WeakRef<Room> weak = self;
  const auto log = services->log;
  const std::string roomCode = code;
  const auto opts = base::make<LiveMatchOptions>({.content = basis->content,
                                                  .basis = basis,
                                                  .seed = seed,
                                                  .seats = plans,
                                                  .speed = services->speed,
                                                  .clock = services->clock,
                                                  .logFile = logFile,
                                                  .logStore = services->logStore});
  opts->onView = [weak, deltas = base::create<protocol::SharedDeltas>()](double seat, protocol::Snapshot snapshot,
                                                                         base::Array<sim::ViewEvent> events) {
    const auto room = weak.lock();
    if (!room) return;
    if (const auto s = room->seats[seat]) s->sendView(snapshot, events, deltas);
    if (const auto hand = room->hands.get(seat).orElse(base::none))
      hand->seen((room->services->clock.has() ? *room->services->clock : REAL_CLOCK())->now());
  };
  opts->onBoundary = [weak](base::Ref<LiveMatch> m) {
    if (const auto room = weak.lock())
      if (room->services->onBoundary.has()) (*room->services->onBoundary)(room, m);
  };
  opts->onEnd = [weak](base::Ref<LiveMatch> m) {
    if (const auto room = weak.lock()) room->ended(m);
  };
  opts->onBotError = [log, roomCode](double seat, base::Json err) {
    log(base::cat("room ", roomCode, ": bot on seat ", seat, " failed and stopped: ", base::str(err)));
  };
  opts->onError = [log, roomCode](base::Json err) {
    log(base::cat("room ", roomCode, ": match aborted by an internal error: ", base::str(err)));
  };
  const auto match = base::create<LiveMatch>(opts);
  matchFigures = figures();
  // Level and claims are fixed with the start: what the room showed is what the match is played under.
  matchAutomation = automation;
  matchScripts = seats.map([&](base::Null<base::Ref<Session>> s, double seat) { return s ? claimOf(*s, seat) : base::none; });
  const bool byHand = matchAutomation == protocol::AutomationLevelName::human || matchAutomation == protocol::AutomationLevelName::base_;
  const double windowMs = (match->ctx->windowTicks * 1000) / (match->ctx->rules->tickRate * services->speed);
  hands = seats.map([&](base::Null<base::Ref<Session>> s) {
    return s && byHand ? base::Null<base::Ref<HandWatch>>(base::create<HandWatch>(windowMs)) : base::Null<base::Ref<HandWatch>>(base::none);
  });
  this->match = match;
  activeAt = base::nowMs();
  owners = seats.map([&](base::Null<base::Ref<Session>> s) { return s ? base::Null<std::string>(s->token) : base::none; });
  seatAccounts = seats.map([&](base::Null<base::Ref<Session>> s) { return s && s->account ? base::Null<std::string>(s->account->id) : base::none; });
  leftSeats = seats.map([&](base::Null<base::Ref<Session>>) { return false; });
  lastOnSeat = seats.slice();
  for (const auto& s : seats)
    if (s) s->encoder->reset();
  for (double seat = 0; seat < seats.length(); seat++) {
    const auto s = seats[seat];
    if (s) s->send(base::make<protocol::ServerMessageStart>({.match = matchStart(seat)}));
  }
  // The clock waits until the players have loaded (loading.ts); meanwhile they draw the start behind their screens.
  match->showStart();
  const auto times = services->loading;
  loading = base::create<LoadingGate>(
      plans.map([&](SeatPlan p) { return p.is<SeatPlanHuman>(); }),
      base::make<LoadingTimes>(
          {.stallMs = times->stallMs, .capMs = times->capMs, .countdownMs = times->countdownMs / services->speed, .step = times->step}),
      services->clock.has() ? *services->clock : REAL_CLOCK(),
      [weak] {
        if (const auto room = weak.lock()) room->sendLoading();
      },
      [match] { match->start(); });
  sendLoading();
  broadcast();
  services->log(base::cat("room ", code, ": match started (", modeId, " on ", mapId, ", seed ", seed, ", ",
                          plans.filter([&](SeatPlan p) { return p.is<SeatPlanHuman>(); }).length(), " human)"));
  sharedAddressSaid = false;
  saySharedAddress();
  if (services->onMatchStart.has()) (*services->onMatchStart)(self, match);
}

/** Nobody is thrown out for it: a family whose own line fails comes back over a neighbour's or a phone's. */
void Room::saySharedAddress() {
  if (sharedAddressSaid || !sharedAddress()) return;
  sharedAddressSaid = true;
  services->log(base::cat("room ", code, ": players of one address play in opposite teams"));
}

void Room::sendLoading() {
  const auto loading = this->loading ? this->loading->status() : nullptr;
  if (loading)
    for (const auto& s : seats)
      if (s) s->send(base::make<protocol::ServerMessageLoading>({.loading = loading}));
}

/** A seated player's loading progress (`progress`) or its word that it is ready (`null`). */
base::Null<protocol::ErrorCode> Room::loaded(base::Ref<Session> s, base::Null<double> progress) {
  const auto seat = seatOf(s);
  if (!seat.has()) return protocol::ErrorCode::notSeated;
  if (!loading) return protocol::ErrorCode::notRunning;
  if (!progress.has())
    loading->markReady(*seat);
  else
    loading->report(*seat, *progress);
  return base::none;
}

/** What a seated player is told when the match starts, or again after a reconnect. */
base::Ref<protocol::MatchStart> Room::matchStart(double seat) {
  const auto match = this->match;
  if (!match) throw base::Error("no match running");
  const auto ctx = match->ctx;
  const auto roster = match->seats.map([&](SeatPlan plan, double i) {
    const auto bot = plan.tryAs<SeatPlanBot>();
    const auto figure = matchFigures.get(i);
    const auto entry =
        base::make<protocol::RosterEntry>({.seat = i,
                                           .team = teamOf(i),
                                           .name = bot ? base::cat(bot->bot, " bot") : (seats[i] ? seats[i]->roomName : base::cat("Player ", i + 1)),
                                           .bot = bot ? base::Null<std::string>(bot->bot) : base::none,
                                           .figure = figure.has() ? *figure : protocol::FIGURES()[base::mod(i, protocol::FIGURES().length())]});
    const auto script = matchScripts.get(i).orElse(base::none);
    if (script) entry->script = *script;
    return entry;
  });
  return base::make<protocol::MatchStart>({.modeId = modeId,
                                           .mapId = mapId,
                                           .seat = seat,
                                           .team = teamOf(seat),
                                           .tickRate = ctx->rules->tickRate,
                                           .windowTicks = ctx->windowTicks,
                                           .map = ctx->map,
                                           .balance = ctx->balance,
                                           .mode = ctx->mode,
                                           .roster = roster,
                                           .pricing = match->content->pricing,
                                           .automation = matchAutomation});
}

/**
 * After a reconnect into a running match: the start message again and where the start stands, then a full view: the
 * start's at once while the clock waits, else at the next boundary. While the others still load, the new page is
 * waited for again.
 */
void Room::resume(base::Ref<Session> s) {
  const auto seat = seatOf(s);
  if (!match || !loading || !seat.has()) return;
  saySharedAddress();
  s->encoder->reset();
  s->send(base::make<protocol::ServerMessageStart>({.match = matchStart(*seat)}));
  match->showStart(*seat);
  if (loading->status()->phase == protocol::MatchLoadingPhase::loading)
    loading->reload(*seat);
  else
    s->send(base::make<protocol::ServerMessageLoading>({.loading = loading->status()}));
}

void Room::ended(base::Ref<LiveMatch> m) {
  if (match != m) return;
  match = base::none;
  activeAt = base::nowMs();
  if (loading) loading->stop();
  loading = base::none;
  // The booking needs to know who sat where and who left, so it runs before that is forgotten.
  if (kind == RoomKind::queue && services->onQueueMatchEnd.has()) (*services->onQueueMatchEnd)(base::self(this), m);
  owners = {};
  matchFigures = {};
  matchScripts = {};
  hands = {};
  seatAccounts = {};
  leftSeats = {};
  lastOnSeat = {};
  const auto winner = m->winnerName();
  lastWinner = winner.has() ? base::enumFrom<RoomLastWinner>(base::str(*winner)) : base::none;
  const std::string how = m->aborted ? "aborted" : base::cat("winner ", m->winnerName().has() ? base::str(*m->winnerName()) : "null");
  const auto logFile = m->logFile();
  const auto logError = m->logError();
  const std::string where =
      logFile.has() ? logError.has() ? base::cat(", log ", *logFile, " incomplete: ", *logError) : base::cat(", log ", *logFile) : std::string();
  services->log(base::cat("room ", code, ": match ended at tick ", m->world->tick, ", ", how, where));
  if (services->onMatchEnd.has()) (*services->onMatchEnd)(base::self(this), m);
  broadcast();
}

void Room::close() {
  if (match) match->stop();
  for (const auto& m : members.slice()) {
    m->room = base::none;
    m->send(base::make<protocol::ServerMessageLobby>({}));
  }
  members.setLength(0);
}

}  // namespace cl::server
