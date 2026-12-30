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
#pragma once

#include <string>

#include "base/base.h"
#include "client/frame/frame.h"
#include "client/game/loading/loadingModel.h"
#include "client/match/match.h"
#include "client/session/connection.h"
#include "client/session/desk.h"
#include "client/session/lan.h"
#include "protocol/messages.h"

namespace cl::client {

class Interface;
class BuildOrders;
class ScriptCenter;
class ScriptsTileModel;

/** The seam's intents this file takes (native/client/view/intents.h), written as `{ type, ...fields }`. */
using PlayerIntent = base::Record<base::Json>;

/** Which intent it is: the name of its struct in intents.h. */
std::string intentType(PlayerIntent i);

CL_ENUM(Screen, Boot, Home, Room, Loading, Match, Result);

struct SessionDraft {
  std::string mode;
  std::string map;
};
CL_FIELDS(SessionDraft, mode, map);

CL_ENUM(SessionPending, quick, create, join);
CL_ENUM(SessionBots, default_, programs);

/** lobby.ts FIGURE: the Operative last picked, kept for later rooms and quick matches. */
inline const std::string FIGURE_KEY = "cyberlane.figure.v1";
/** The guest name last typed, kept for the next start (the LAN checks read it there too). */
inline const std::string NAME_KEY = "cyberlane.name";

class Session {
 public:
  Screen screen = Screen::Boot;
  base::Null<base::Ref<protocol::RoomInfo>> room = base::none;
  base::Array<base::Ref<protocol::ModeInfo>> modes = {};
  std::string status = "";
  base::Null<base::Ref<Match>> match = base::none;
  base::Null<base::Ref<protocol::MatchStart>> start = base::none;
  std::string name = "Player";
  std::string code = "";
  const base::Ref<SessionDraft> draft = base::make<SessionDraft>({.mode = "", .map = ""});
  /**
   * The match's start is heard with the screen Match (AudioDirector::matchSeen): its horn, the announcer's call and
   * the own figure's line. False as the reference, whose first view and loading end came close together; the seam
   * sets it for the engine, whose loading screen stands for seconds after the first view.
   */
  bool startWaitsForScreen = false;
  /** Match::marksRouteEnd for every match: on in the game, off as the reference, whose tapes hold the click. */
  bool marksRouteEnd = false;

  /**
   * Every event of a match has a sound of its own (AudioDirector::everyEvent). False as the reference, which sounds
   * as the browser's bridge did; the seam sets it for the engine.
   */
  bool everyEventSounds = false;

 private:
  const base::Ref<Connection> net;
  const base::Ref<Store> store;

 public:
  /** The player's settings and key bindings (settings.ts, keybindings.ts), kept in the store. */
  const base::Ref<SettingsDesk> desk;

 private:
  /** What the match reads of them; rewritten when a setting changes, so a running match follows. */
  const base::Ref<MatchSettings> settings;
  /** The sound settings as the match's sound reads them; rewritten with the others. */
  const base::Ref<AudioSettings> sound;
  base::Null<base::Ref<FrameBuilder>> builder = base::none;
  base::Null<base::Ref<Interface>> iface = base::none;
  const base::Ref<BuildOrders> orders;
  const base::Ref<GuideProgress> moveGuideProgress;
  const base::Ref<GuideProgress> firstCastProgress;
  base::Null<SessionPending> pending = base::none;
  /** A quick match's room is being started: the menu stays home until the match starts, the room shows only if it fails. */
  bool quickStarting = false;
  /** The Operative the player picked (lobby.ts `figure`, kept in the store under FIGURE_KEY); none until a pick. */
  base::Null<std::string> figure = base::none;
  base::Null<std::string> figureSentTo = base::none;
  SessionBots bots = SessionBots::programs;
  // ---- Loading (matchLoader.ts)
  base::Null<base::Ref<protocol::MatchLoading>> loading = base::none;
  double loadingAt = 0;
  const base::Ref<OwnLoading> own = base::make<OwnLoading>({.progress = 0, .ready = false, .detail = ""});
  base::Null<base::Ref<LoadParts>> parts = base::none;
  double reportedAt = -base::Infinity;
  bool readySent = false;
  bool clockSet = false;
  bool sawLoading = false;

 public:
  /** Scripts: the library, what the room is told, the script of the running match (scripts/center.ts). */
  const base::Ref<ScriptCenter> scripts;

 private:
  /** The Scripts tile (scripts/lobbyPanel.ts). */
  const base::Ref<ScriptsTileModel> scriptsTile;
  /** The scripts' revision the key list follows (the chosen package's keys). */
  double scriptKeysAt = -1;
  bool wasOpen = false;
  /** The session token of the last welcome: another one means that the server does not know this player any more. */
  base::Null<std::string> welcomedAs = base::none;
  /** When the connection of a running match or a room to the own server on this computer was found closed. */
  base::Null<double> serverLostAt = base::none;

 public:
  /** A game in the local network: hosting, joining, the hosts heard (lan.h). */
  const base::Ref<LanDesk> lan;

 private:
  /** The client was handed the means for a game in the network; without them its frames carry no such part. */
  const bool lanGiven;
  /** The server the game was started with (its own, with the bots); a game in the network ends back there. */
  const std::string homeUrl;
  /** Hosting: the server's one room is opened as soon as the server has welcomed this game. */
  bool lanOpening = false;
  /** Hosting and Joined: the server said that this player left the room. */
  bool lanLeft = false;
  /** And the player had asked for it ("Leave room", "Leave" in a running match). */
  bool lanAsked = false;
  /** Joining: the host refused ("full", "version"); empty otherwise. */
  std::string lanRefused = "";

  /** Home, without the match, the room and whatever was under way in them; nothing is sent. */
  void dropToHome();
  /** The own server on this computer is gone, and the match or the room with it: home, with the reason. */
  void serverStopped();
  /** Once per frame: the watch over the own server of a running match or a room, as lanStep's over a host's. */
  void serverStep(double now);

  /** Leaves whatever is on the screen and goes to another server. */
  void lanSwitch(std::string url, std::string tokenKey, double now);
  /** The game in the network is over: back to the own server, with what the menu says about it. */
  void lanHome(double now, std::string notice, std::string error);
  /** Once per frame: the own server's start, the try to join, the watch over the connection to the host. */
  void lanStep(double now);
  bool lanIntent(PlayerIntent i, double now);

  /** The key list shows the chosen package's keys; in a match the locked one's. */
  void syncScriptKeys();
  /** The match starts: its script side (session.ts, center.ts beginMatch). */
  void beginScripts();
  /**
   * The build orders' tile is for the Operative the player plays next: the own pick, else the one the room gives the
   * own seat, else the one the server gives a seat without a pick in a quick match (the first of FIGURES).
   */
  void followFigure();

 public:
  Session(base::Ref<Connection> net, base::Ref<Store> store, base::Opt<base::Ref<LanOptions>> lan = base::none);

  /** main.ts, the listener on the connection: every message of the server, in order. */
  void onMessage(protocol::ServerMessage msg, double now);

 private:
  /** lobby.ts onMessage. */
  void lobby(protocol::ServerMessage msg);

  /** main.ts startGame. */
  /** The settings as the match and the interface read them, after the desk took a change and at a match's start. */
  void applySettings();
  void startMatch(base::Ref<protocol::MatchStart> start);

  /** main.ts leaveGame. */
  void leaveMatch();

  void identify(double now);

  void create(std::string mode, std::string map, bool quick, double now);

 public:
  /** Something the player did. Match intents go to the match; the rest is home, room and loading. */
  void intent(PlayerIntent i, double now);

 private:
  /** matchLoader.ts parts and advance: what the drawing side reported becomes the own progress. */
  void progress(PlayerIntent i, double now);

  /** matchLoader.ts tell: tells the server what it does not know yet; after a reconnect it has forgotten the seat's state. */
  void tell(double now);

 public:
  /** One drawn frame: the screen that is up, and what it shows. */
  base::Record<base::Json> frame(double now, double seconds);
};

}  // namespace cl::client
