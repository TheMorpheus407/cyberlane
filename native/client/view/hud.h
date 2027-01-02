// The HUD's models: what each element of the match interface shows, already decided and worded by the client's
// logic (the browser client's pure models under packages/client/src/game/hud/ are the reference, named per struct).
// The interface module lays these out and draws them; it computes nothing of the game.
// World-anchored marks (bars, rings, status rows) are on the entities (entities.h); the action bar is Self::programs.
#pragma once

#include "client/view/entities.h"
#include "client/view/types.h"

namespace cl::view {

/** A labelled meter of the own panel: integrity, bandwidth, energy (operativeModel.ts, meters). */
struct PanelMeter {
  Text label;
  Text value;  // worded, e.g. "812 / 1,040"
  float fill = 0.f;
};

struct PanelStat {
  Text label;
  Text value;
};

struct BuffBadge {
  Text id;    // CampBuff::id: the icon
  Text name;  // what is shown
  Text time;  // worded seconds left
  float fill = 0.f;
  bool low = false;  // about to end
};

/** The own Operative's panel (operativeModel.ts). */
struct OperativePanel {
  Text figure;              // the own figure's id: the portrait
  Text name;                // its display name, the head line
  Text statusTip;           // tooltip of the status chip
  List<PanelMeter> meters;  // three
  Text credits;
  List<PanelStat> stats;  // six
  bool hidden = false;    // concealed
  Text status;            // "Hidden" / "Revealed" / empty
  Text respawn;           // worded seconds until respawn; empty while alive
  List<BuffBadge> buffs;
  /** The Relay's line (relayModel): who holds it; empty on a map without it. */
  Text relay;
  Relation relayRelation = Relation::Neutral;
};

enum class SeatState : std::uint8_t { Alive, Dead, Unknown };

struct StripPlayer {
  Seat seat = kNoSeat;
  Text name;
  Text figure;
  SeatState state = SeatState::Unknown;
  Text seconds;  // respawn countdown, worded
  bool own = false;
  Text tip;  // "<name> · back online in 12s"
};

/** A structure's pip: up and shielded (cannot be damaged), up, open (a vulnerable Core), down, destroyed. */
enum class PipState : std::uint8_t { Shielded, Up, Open, Down, Destroyed };

struct StripStructure {
  Text name;
  Text glyph;  // node, gate, core
  Text tip;    // "Gate · down (14s)"
  PipState state = PipState::Up;
  Text seconds;        // a downed Gate's return, worded
  float health = 0.f;  // 0..1; negative when not known
};

struct StripLane {
  List<StripStructure> structures;
};

/** One team's half of the top strip (teamsModel.ts, teamStripModel). */
struct TeamStrip {
  Text name;
  Relation relation = Relation::Neutral;
  int score = 0;
  List<StripPlayer> players;
  List<StripLane> lanes;
};

struct ScoreProgram {
  Text icon;
  Text tint;  // kinetic, tech, override or empty
  Text name;
  Text tip;
};

struct ScoreRow {
  Seat seat = kNoSeat;
  Text name;
  Text figure;
  Relation relation = Relation::Neutral;
  bool own = false;
  int kills = 0, deaths = 0, assists = 0;  // -1: not known, shown as a dash
  int lastHits = 0;                        // -1: not known (enemies), shown as a dash
  Text credits;                            // allies only; empty for enemies
  Text price;                              // price of the build
  Text augments;                           // worded summary
  List<ScoreProgram> programs;
};

/** The scoreboard while its key is held, and the result once the match ended (scoreboardModel.ts). */
struct Scoreboard {
  bool shown = false;
  List<ScoreRow> rows;
  bool ended = false;
  Text resultTitle;  // "Victory" / "Defeat" / "Draw"
  Text winnerLabel;
};

struct FeedName {
  Text name;
  Text figure;
  Relation relation = Relation::Neutral;
};

/** One line of the kill feed (killFeedModel.ts). */
struct KillLine {
  FeedName attacker;
  FeedName victim;
  List<FeedName> assists;
  Seconds until = 0;
};

/** The banner in the middle (announcementsModel.ts): one at a time, held for 2.85 s. */
struct Banner {
  bool shown = false;
  Text text;
  Relation relation = Relation::Neutral;
  Seconds since = 0;
  Seconds until = 0;
};

/** A short message near the action bar: a refusal worded, a hint (messageModel.ts). */
struct Toast {
  bool shown = false;
  Text text;
  /** The halted script's message (5 s, not replaced by a plain one): the one message the browser held above the rest. */
  bool bad = false;
  /** When it goes (1.5 s after it came, the halted script's after 5 s); 0 while none shows. */
  Seconds until = 0;
};

enum class BlipKind : std::uint8_t { Structure, Relay, Wrecker, Mech, Camp, Pickup, Drone, Operative, Self };

struct Blip {
  BlipKind kind = BlipKind::Drone;
  Relation relation = Relation::Neutral;
  Vec2 pos;
  Text figure;            // Operatives: the portrait
  Text timer;             // objectives: worded countdown; empty otherwise
  bool down = false;      // structures: down or destroyed
  Text structure;         // structures: core, gate, outer, middle (decides the blip's shape)
  bool fighting = false;  // the Wrecker fights
  bool locked = false;    // the Relay cannot be captured yet
  bool dropped = false;   // a pickup an Operative dropped
  float capture = 0.f;    // the Relay: capture progress 0..1
};

struct MapRing {
  Vec2 pos;
  Relation relation = Relation::Neutral;
  Seconds since = 0;
};

/** The minimap (minimapModel.ts). The fog over it is Frame::fog; the walkable shape is the map's. */
struct Minimap {
  List<Blip> blips;
  /** The camera's view on the ground is the drawing side's own; the client only knows the map. */
  List<MapRing> rings;  // announcements shown as rings on the map (objectives)
};

struct RecapGroup {
  Relation relation = Relation::Enemy;  // the attacker's side
  Text damage;                          // kinetic, tech, override: colours the share bar
  Text who;
  Text with;          // Program name or "Basic attack"
  Text type;          // damage type, worded
  Text value;         // damage, worded
  float share = 0.f;  // of the total, 0..1
  int hits = 0;
};

struct RecapMoment {
  Text secondsBefore;  // worded, e.g. "-1.2s"
  Text who;
  Text with;
  Text amount;  // "84 (+12 shield)"
  Text damage;  // kinetic, tech, override: colours the row
};

/** The death recap: the damage of the last 15 seconds before the own death (recapModel.ts). */
struct Recap {
  bool shown = false;
  Text title;  // "Taken offline by <name>"
  Text total;
  List<RecapGroup> groups;
  List<RecapMoment> timeline;
};

/** A number that rises from a unit (combatNumbersModel.ts decides which, how big, how long; the HUD draws it). */
enum class NumberKind : std::uint8_t { Basic, Program, Tick, Crit, Heal, Shield, Credits, LastHit, Denied };
enum class NumberRank : std::uint8_t { Ambient, Observed, Personal, Danger };

struct CombatNumber {
  std::uint32_t serial = 0;  // stable while the number lives (merged repeats keep it)
  EntityId target = kNoEntity;
  Vec2 pos;
  float height = 0.f;  // metres above the ground where it starts (above the bar)
  /** Which of the target's number slots it holds (the interface places numbers on the screen: sides alternate by slot). */
  int slot = 0;
  /** Damage dealt to the viewer: shown with a minus. */
  bool taken = false;
  NumberKind kind = NumberKind::Basic;
  NumberRank rank = NumberRank::Ambient;
  Text text;
  bool heavy = false;
  Seconds since = 0;
  Seconds until = 0;  // lives 0.45, 0.65 or 0.78 s by rank
};

/** A first-match guide mark on the screen or the ground (the guides of game/guide). */
struct GuideMark {
  Text id;  // firstCast, move, lane, firstProgram, emptySlot, chargeWait
  Text text;
  int slot = -1;  // the action bar slot it points at, if any
  Text key;       // the key cap shown in the sentence
  bool onGround = false;
  Vec2 pos;
  Vec2 dir;  // lane guide: which way its chevron points
};

/** What the sound says, for eyes: subtitles and threat badges (audio/cuesModel.ts). */
enum class ThreatKind : std::uint8_t { StructureLock, CoreUnderFire, CoreExposed, HardControl };

struct ThreatBadge {
  ThreatKind kind = ThreatKind::StructureLock;
  Text text;
  /** Direction on the screen edge it comes from (unit vector in map space from the own Operative); zero = none. */
  Vec2 from;
};

/** A cue at a screen edge for what is heard off-screen (audio/cuesModel.ts): at most six. */
struct EdgeCue {
  Text label;  // "UNSEEN HIT", "RELAY CONTESTED"
  enum class Severity : std::uint8_t { Danger, Warn, Objective } severity = Severity::Warn;
  enum class Side : std::uint8_t { Upper, Lower, Left, Right } side = Side::Upper;
  Seconds until = 0;
};

struct Subtitle {
  bool announcer = false;
  Text speaker;
  Text text;
  Seconds until = 0;
};

/** The script chip and what a running script draws (hud/scriptChipModel.ts, scripts/overlayModel.ts). */
struct ScriptShape {
  AimShape shape = AimShape::Circle;
  Vec2 from;
  Vec2 to;
  float radius = 0.f;
  float width = 0.f;
  std::uint32_t rgb = 0xffffff;
};

struct ScriptText {
  /** On the map at `pos`, or pinned to the screen. */
  enum class Anchor : std::uint8_t { Map, Top, Centre, Bottom } anchor = Anchor::Map;
  Vec2 pos;
  Text text;
  std::uint32_t rgb = 0xffffff;
};

struct ScriptOverlay {
  bool running = false;
  bool paused = false;
  Text chip;  // the script's name and state, worded; empty without a script
  List<ScriptShape> ground;
  List<ScriptText> texts;
};

/** The banner of an own ultimate (sudoFx/cutIn.ts): 1.15 s, or a small badge when the setting is off or motion is reduced. */
struct CutIn {
  bool shown = false;
  bool full = true;  // false: the badge
  Text figure;       // decides image, accent and glyph (the interface's table)
  Text tag;          // "SUDO // OVERRIDE"
  Text title;        // the Program's name in capitals
  Relation relation = Relation::Self;
  Seconds since = 0;
};

/** One line of the controls panel ("Right click", "Move or attack a target"). */
struct ControlHint {
  Text keys;
  Text text;
};

/** The script chip's panel (hud/scriptChipModel.ts). */
struct ScriptPanel {
  Text name;
  Text state;  // running, paused, halted: worded
  enum class Mood : std::uint8_t { Running, Paused, Halted } mood = Mood::Running;
  Text info;  // "<level> · <hash>"
  Text error;
  bool movement = true, attack = true, programs = true, shop = true;
  bool canSwitch = true;   // the automation level lets the player change the switches
  Text hash;               // the package's full hash, for the tooltip
  Text pauseLabel;         // "Pause (X)" / "Resume (X)"
  float lastWindow = 0.f;  // share of the instruction limit used in the last window
  Text instructions;       // "1,204 / 5,000 instructions"
  Text timing;
  Text priority;
  List<Text> log;  // the last five lines
};

struct Hud {
  /** Match clock, worded ("12:07"). */
  Text clock;
  OperativePanel panel;
  TeamStrip own;
  TeamStrip other;
  Scoreboard scoreboard;
  List<KillLine> killFeed;
  Banner banner;
  Toast toast;
  Minimap minimap;
  Recap recap;
  List<CombatNumber> numbers;
  List<GuideMark> guides;
  List<ThreatBadge> threats;
  List<EdgeCue> edgeCues;
  List<Subtitle> subtitles;
  float subtitleScale = 1.f;  // 1, 1.5 or 2
  /** The passive Programs shown in the action bar's head. */
  List<ScoreProgram> passives;
  /** The layer line of the action bar: "Hold Shift for more" / "Shift layer". */
  Text layerHint;
  ScriptOverlay script;
  ScriptPanel scriptPanel;
  CutIn cutIn;
  List<ControlHint> controls;
  /** The overclock line of the action bar's head; empty without the buff. */
  Text overclock;
  /** The Relay's income chip ("Your Relay · +3 CR/s"); empty when nobody holds it. */
  Text relayChip;
  Relation relayChipRelation = Relation::Neutral;
  /** The second layer of the action bar is held (Shift). */
  bool shifted = false;
  /** What the pointer is for right now: decides the cursor. */
  enum class Cursor : std::uint8_t { None, Attack, AttackMove, Aim } cursor = Cursor::None;
};

}  // namespace cl::view
