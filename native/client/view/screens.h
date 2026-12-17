// The screens outside a match: home, room, figure choice, account and queue, loading, settings, result.
// Reference models: packages/client/src/menu/playModel.ts (homeModel), roomModel.ts, operativeModel.ts,
// account/panel.ts, account/matchmaking.ts, settings.ts, audio/settingsModel.ts, keybindings.ts, keyPanelModel.ts;
// loading: game/loading/loadingModel.ts and protocol 9's MatchLoading.
// Layout and wording: docs/unreal/modules/ui/menus.md.
#pragma once

#include "client/view/types.h"

namespace cl::view {

struct Choice {
  Text id;
  Text label;
  Text tip;
  bool selected = false;
  bool enabled = true;
};

enum class Connection : std::uint8_t { Offline, Connecting, Online };

/** A seat mark on a figure's card: somebody in the room chose it. */
struct FigureMark {
  Team team = Team::A;
  bool human = true;
  Text name;
};

struct FigureCard {
  Text id;
  Text label;
  Text line;  // one line of character
  bool selected = false;
  List<FigureMark> others;
};

/** The figure choice: in a room, and at home for matchmaking. */
struct FigurePicker {
  Text heading;  // "Choose your operative", "Take a seat to choose an operative", "Operative for matchmaking"
  Text note;
  bool enabled = true;
  List<FigureCard> figures;
  Text featured;                // the figure shown large
  bool featuredChosen = false;  // kicker "Selected operative" or "Operative preview"
};

struct Home {
  Connection connection = Connection::Offline;
  Text name;                // the player's name
  bool nameLocked = false;  // signed in: the account's name
  Text identity;            // "guest" or "account"
  Text code;                // room code as typed
  List<Choice> modes;
  List<Choice> maps;
  bool canPlay = false;   // a quick match against bots is possible
  bool canQueue = false;  // signed in: the Matchmaking button
  bool searching = false;
  /** A notice above the tiles with a Reconnect button ("The account signed out or connected from another page."); empty for none. */
  Text notice;
  bool canReconnect = false;
  Text result;  // the last match's result line; empty if none
  Text error;
  FigurePicker picker;  // for matchmaking
  // The notes of the tiles' closed state.
  Text accountNote, ordersNote, scriptsNote;
};

/** A game heard in the local network. */
struct LanGame {
  Text address;          // "192.168.1.20:8777": what LanJoin takes
  Text name;             // the host's player name
  Text line;             // "4 vs 4 · District · 2/8 players"
  bool joinable = true;  // false: another version of the game
};

enum class LanState : std::uint8_t { Off, Starting, Hosting, Joining, Joined };

/** A game in the local network, without accounts: host, join by address or from the list (session/lan.h). */
struct Lan {
  bool available = false;  // this installation can host (it has the match server's program)
  LanState state = LanState::Off;
  Text address;      // the address field as typed
  Text status;       // "Starting the game's server…", "Connecting to 192.168.1.20:8777…"; empty otherwise
  Text error;        // why hosting or joining did not work, in plain words; empty for none
  Text notice;       // what ended the last game in the network ("The host ended the game."); empty for none
  Text hostAddress;  // Hosting: what friends type. Joined: the host's address.
  Text hostHint;     // Hosting: how friends join, and the firewall's port
  int port = 0;      // the usual port, for the address field's hint
  List<LanGame> games;
};

struct RoomSeat {
  int id = 0;
  bool own = false;
  bool empty = true;
  bool bot = false;
  Text name;
  Text figure;
  Text tier;
  bool canSit = false;
  bool reconnecting = false;
  /** A script on this seat: "<name> · <level> <hash> · Unverified"; empty for none. */
  Text script;
};

struct RoomTeam {
  Text name;  // "Magenta", "Lime"
  Team team = Team::A;
  Text count;  // "1/4"
  List<RoomSeat> seats;
};

struct Room {
  bool queue = false;         // a matchmaking room: no code, leaving a running match counts as a defeat
  bool lan = false;           // the room of a game in the local network: the heading is the host's address
  bool lanHost = false;       // and this player hosts it
  Text heading;               // the room code, or "Ranked match" / "Queue match", or the host's address
  Text context;               // "Host: <name>", or mode and map
  Text status;                // "Waiting for host", "Joining match…", "Match in progress"; empty for the host
  bool canConfigure = false;  // the host: the setup's selects and "Start match" are shown
  bool canStart = false;      // and it can be pressed
  bool seated = false;
  bool running = false;
  List<Choice> modes;
  List<Choice> maps;
  List<Choice> bots;
  List<Choice> levels;  // automation level
  Text setupSummary;    // for those who cannot configure
  Text levelBadge;
  Text levelText;         // what the level allows
  Text levelEnforcement;  // the fold "How levels are enforced"
  List<RoomTeam> teams;
  Text watching;  // "Without a seat: …"
  Text lastResult;
  Text error;
  FigurePicker picker;
};

/** The queue and party card (account/matchmaking.ts). Shown at home when signed in. */
struct Queue {
  bool available = false;
  List<Choice> modes;  // "4 vs 4 (4 per team, ranked)"
  bool searching = false;
  bool leaderSearches = false;  // in a party, not its leader
  Text status;                  // "Searching 4v4: 12 s, 3 waiting. Free seats go to bots after 30 s."
  Text partyLine;               // "Party ABCDEF: you, friend"; empty outside a party
  bool inParty = false;
  Text lastResult;
  Text error;
};

enum class LoadingPhase : std::uint8_t { Loading, Countdown, Go };

struct LoadingSeat {
  Seat seat = kNoSeat;
  Text name;
  Text figure;
  Team team = Team::A;
  Relation relation = Relation::Ally;
  float progress = 0.f;
  bool ready = false;
  bool own = false;
  bool bot = false;
  bool late = false;
  /** The card's label, worded: "Bot", "Ready", "37 %", "Joins late · 37 %". */
  Text label;
};

/** The loading screen and the synced start. The drawing side reports its own progress with LoadingProgress. */
struct Loading {
  LoadingPhase phase = LoadingPhase::Loading;
  Text map;  // map id: picture art/ui/gen/loading/<map>.webp, and the name shown
  Text mapName;
  Text mode;
  List<LoadingSeat> seats;
  Seconds countdownEndsAt = 0;  // on the display clock; 0 before the countdown
  /** The status line, worded from the parts the drawing side reported. */
  Text status;
  bool joiningLate = false;
};

enum class SettingKind : std::uint8_t { Toggle, Choice, Slider, Key, Action };

/** One setting as the settings screens show it. Graphics settings are the Settings module's own and are not here. */
struct Setting {
  Text id;        // edgePan, mouseCapture, panSpeed, lastHitMarker, damageNumbers, screenShake, reducedMotion,
                  // ultimateCutIn, masterVolume, mixPreset, announcer, subtitles, attackMove (a key), ...
  Text category;  // input, combat, sound, accessibility, keys, scriptKeys
  Text label;
  SettingKind kind = SettingKind::Toggle;
  bool on = false;
  float value = 0.f, min = 0.f, max = 1.f, step = 0.f;
  Text valueText;  // a slider's readout: "36", "85%"
  List<Choice> choices;
  /** Key: the bound key by its physical position (a key code), and whether it is bound with Shift. */
  Text key;
  bool shift = false;
  /** Action: a button beside the control ("Preview"). */
  Text action;
};

struct Settings {
  List<Setting> settings;
  Text keysNote;  // the paragraph under the key list
};

/** The result of a match (hud/scoreboardModel.ts resultModel; the tables are Hud::scoreboard). */
struct Result {
  bool shown = false;
  Text title;  // "Victory", "Defeat", "Draw"
  Relation winner = Relation::Neutral;
  Team winnerTeam = Team::Neutral;
  Text winnerLine;  // "Allies secured the match"
  Text takedowns;   // "14 – 9"
  Text matchTime;   // "23:41"
  Text figure;      // the own figure: the stage painting behind the panel
  Text tierLine;    // queue matches: "Victory. Tier: Silver to Gold."; empty otherwise
};

struct AccountPasskey {
  Text id;
  Text label;
  Text dates;  // "added 2026-11-02 · last used 2026-11-24"
  bool current = false;
  bool removable = false;
};

struct AccountRow {
  Text label;
  Text value;
};

/** The account as the game shows it. Sign-in itself happens in the system browser (docs/unreal/modules/UI.md, section 4). */
struct Account {
  bool available = false;        // the server has accounts
  bool registrationOpen = true;  // false: "This server does not take new accounts at the moment."
  bool signedIn = false;
  bool signingIn = false;  // the browser is open and the client waits for its answer
  bool busy = false;       // a request is under way: buttons are disabled
  Text name;
  bool nameGenerated = false;        // the name is still the one the server made up
  Text tiers;                        // worded rating line
  Text warning;                      // about a single passkey; empty for none
  Text warningShort;                 // the same in the account chip's few words
  Text passkeyDomain;                // the domain the server's passkeys are bound to ("play.example.org")
  bool connectionIsAccount = false;  // this connection is signed in as the account (false: a guest beside a signed-in page)
  Text message;
  bool messageBad = false;
  List<AccountPasskey> passkeys;
  List<AccountRow> rating;
  Text placement;  // "3 of 5 placement matches played"
  List<AccountRow> ownership;
  List<Text> recentMatches;
  Text privacyUrl, imprintUrl;
};

/** A level as a badge shows it (scripts/lobbyPanel.ts levelBadge): its words, its id for the colours, its tooltip. */
struct ScriptLevel {
  Text id;     // "base", "noMovement", "full"; empty: the package names none ("no level")
  Text label;  // "Base scripts", "No movement", "Fully scripted", "no level"
  Text tip;    // what the level allows; empty for none
};

/** One row of the script library (lobbyPanel.ts renderRow). The first row is "No script" (empty id, no badge, no buttons). */
struct ScriptRow {
  Text id;     // the library's id ("example:assist-orbwalk", "own:my-bot"); empty: no script
  Text group;  // a heading shown before this row ("Ships with the game (…)"); empty for none
  Text name;
  bool badge = false;  // the row shows its level badge
  ScriptLevel level;
  Text takes;        // "takes over attacks, Programs and shopping; you walk"; empty without a level
  Text description;  // also the description's tooltip
  Text hash;         // the first 16 hex digits, or "no hash"; empty for "No script"
  Text hashTip;      // the full hash, or the problems
  bool chosen = false;
  bool canUse = true;  // "Use" can be pressed ("In use" when chosen)
  Text useTip;
  bool example = false;  // "View" and "Copy to edit"; else "Edit" and "Remove"
};

/** A line of the chosen package's facts ("Level", "Manifest", "Parameters", "Hash"). */
struct ScriptFact {
  Text key;
  Text value;
  Text tip;
  bool mono = false;  // the hash
};

/** The chosen package in full (lobbyPanel.ts renderChosen). */
struct ScriptChosen {
  bool shown = false;
  Text name;
  Text version;  // "v0.1.0"; empty for none
  ScriptLevel level;
  Text description;
  List<ScriptFact> facts;
  List<Text> problems;
  Text refusal;  // why the room will not run it (a warning)
  Text fits;     // "Fits this room. …" (good)
  Text later;    // "It is locked when a match starts: …" (dim)
};

/** The tile while a match runs: what was locked (lobbyPanel.ts, `locked`). */
struct ScriptLockedBox {
  bool shown = false;
  bool hasPackage = false;
  Text name;
  ScriptLevel level;
  Text hash;
  Text text;
};

struct ScriptTab {
  Text file;
  Text label;  // "main.lua (main)"
  bool current = false;
  bool error = false;
};

enum class ScriptStatus : std::uint8_t { Plain, Ok, Bad };

/** The package editor inside the Scripts tile (lobbyPanel.ts buildEditor). */
struct ScriptEditor {
  bool open = false;
  /**
   * Changes whenever the client sets the fields or the text itself (a draft opened, another file, a module added or
   * removed, an error found): the drawing side takes them again then, and keeps what is typed in between.
   */
  std::uint32_t serial = 0;
  Text title;
  bool readOnly = false;
  Text name, description, params;
  List<Choice> levels;
  List<ScriptTab> tabs;
  Text removeModule;  // "Remove helpers.lua"; empty while the main file is open, or read-only
  Text text;          // the open file
  int lines = 1;
  int errorLine = 0;  // 1-based line of the error in the open file; 0 for none
  Text errorTip;
  int goToLine = 0;  // a Check found an error here: the cursor goes to it (once per serial)
  Text status;
  ScriptStatus statusKind = ScriptStatus::Plain;
};

/** The Scripts tile of the menu and of a room (scripts/lobbyPanel.ts). */
struct ScriptsTile {
  // ---- Closed: the summary line.
  Text note;  // "" (not loaded), "loading...", "Manual control", the chosen name, "locked: " + name
  Text chosen;
  Text level;
  bool locked = false;
  ScriptLevel badge;  // the chosen package's level badge (shown when `chosen` is set)
  // ---- Open.
  bool loaded = false;  // the library is there; else "Loading the script host..." or `loadError`
  Text loadError;
  ScriptLevel roomLevel;  // in a room ("This room", the badge, `roomText`); empty id and label outside one
  Text roomText;
  ScriptLockedBox lockedBox;
  ScriptChosen chosenBox;
  Text message;  // what the last action did
  bool messageBad = false;
  Text storageProblem;
  List<ScriptRow> rows;
  Text ownNone;  // "Your packages (kept on this computer): none yet"; empty when there are some
  ScriptEditor editor;
  /** The fold "Levels and what they are worth". */
  bool aboutOpen = false;
  Text aboutRoom;  // outside a room: how a room gets its level
  Text enforcement;
};

enum class Screen : std::uint8_t { Boot, Home, Room, Loading, Match, Result };

}  // namespace cl::view
