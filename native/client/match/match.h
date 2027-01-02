// One match without pictures: the reference of native/client/match/. It is packages/client/src/game/game.ts with
// everything that draws taken out: views in, the clock, the prediction of the own Operative, of its basic attack
// and of its casts, the queue of what happens at render time, orders and casts out of intents. What game.ts
// handed to three.js, to the DOM and to the sound engine leaves here as state of the frame (frame.ts) or as a
// beat. The order of statements inside a function is game.ts's, so that both can be read side by side; the name
// of the function in game.ts stands in each comment.
//
// Not here, on purpose: the clip timing of single figures (basicAttackSync.ts, sudoAttackSync.ts,
// omaTimingSync.ts, the `omaCasts` of game.ts). The seam gives the rules' release times; lining a clip up with
// them is the Figures module's (native/client/view/README.md, rule 5).
#pragma once

#include <string>

#include "base/base.h"
#include "client/game/actionGate.h"
#include "client/game/cameraFocus.h"
#include "client/game/castAim.h"
#include "client/game/castPredict.h"
#include "client/game/castQueue.h"
#include "client/game/concealModel.h"
#include "client/game/contactViews.h"
#include "client/game/dashContact.h"
#include "client/game/fog.h"
#include "client/game/guide/chargeWaitModel.h"
#include "client/game/holoShape.h"
#include "client/game/nav.h"
#include "client/game/orderGate.h"
#include "client/game/timeline.h"
#include "client/game/vfxAttackFlight.h"
#include "client/game/vfxShotContacts.h"
#include "client/keybindings.h"
#include "client/match/guides.h"
#include "client/programs/model.h"
#include "protocol/messages.h"
#include "protocol/snapshot.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {
class Predictor;
struct TargetInfo;

/** What the match needs of the connection (session/connection). */
class MatchLink {
 public:
  virtual ~MatchLink() = default;
  virtual double command(sim::Command cmd) = 0;
  virtual double reserve() = 0;
  virtual void commandAs(double n, sim::Command cmd) = 0;
};

/** The settings a match reads (settings.ts). */
struct MatchSettings {
  bool attackMoveClick;
  bool lastHitMarker;
};
CL_FIELDS(MatchSettings, attackMoveClick, lastHitMarker);

/** Something that can be ordered at: a unit in the view or a structure (game.ts, Pickable). */
struct Pickable {
  double id;
  double x;
  double y;
  double radius;
  sim::ViewTeam team;
  std::string kind;
  /** May be attacked right now (alive, vulnerable, not a placeholder). */
  bool attackable;
};
CL_FIELDS(Pickable, id, x, y, radius, team, kind, attackable);

/** A body as last drawn (game.ts, lastPos). */
struct DrawnBody {
  double x;
  double y;
  double radius;
  sim::ViewTeam team;
  std::string kind;
  std::string subtype;
  double maxIntegrity;
};
CL_FIELDS(DrawnBody, x, y, radius, team, kind, subtype, maxIntegrity);

struct ScheduledEventTracer {
  double start;
};
CL_FIELDS(ScheduledEventTracer, start);

/** Where a Credits event came from, resolved when the view arrived (creditFeedbackModel.ts). */
struct CreditSource {
  bool hasTarget = false;
  double target = 0;
  bool hasPoint = false;
  double x = 0;
  double y = 0;
};
CL_FIELDS(CreditSource, hasTarget, target, hasPoint, x, y);

/** A view event waiting for the render time to reach it (game.ts, ScheduledEvent). */
struct ScheduledEvent : Due {
  /** A direct strike: the tick its tracer leaves the attacker. */
  base::Opt<base::Ref<ScheduledEventTracer>> tracer = base::none;
  /** An own attack that a predicted shot already showed. */
  base::Opt<bool> predicted = base::none;
  /** An own cast that a prediction already shows: its wind-up is not shown a second time. */
  base::Opt<bool> predictedCast = base::none;
  /** Credits event: where to float the reward (unset when already shown by LastHit; empty fields mean own Operative). */
  base::Opt<base::Ref<CreditSource>> creditAt = base::none;
};
CL_FIELDS_EXTENDS(ScheduledEvent, Due, tracer, predicted, predictedCast, creditAt);

struct HeldAction {
  double n;
  sim::Command cmd;
};
CL_FIELDS(HeldAction, n, cmd);

struct SentCast {
  double n;
  double slot;
  std::string program;
  double at;
  base::Null<double> seq;
  bool seen;
  /** The queued cast it came from: refused as out of range, it is queued again (twice at most). */
  base::Opt<base::Ref<QueuedCast>> queued = base::none;
};
CL_FIELDS(SentCast, n, slot, program, at, seq, seen, queued);

CL_ENUM(MatchBeatTag, event, attackWindup, attackRelease, castStart, retracted, relocation, ownDown, ownRespawn, toast);

struct MatchBeatEvent {
  MatchBeatTag kind = MatchBeatTag::event;
  double at;
  sim::ViewEvent ev;
  bool predicted;
  double shown;
  base::Opt<base::Ref<CreditSource>> creditAt = base::none;
};
CL_FIELDS(MatchBeatEvent, kind, at, ev, predicted, shown, creditAt);
CL_TAG(MatchBeatEvent, kind);

struct MatchBeatAttackWindup {
  MatchBeatTag kind = MatchBeatTag::attackWindup;
  double at;
  double target;
  double releaseAt;
};
CL_FIELDS(MatchBeatAttackWindup, kind, at, target, releaseAt);
CL_TAG(MatchBeatAttackWindup, kind);

struct MatchBeatAttackRelease {
  MatchBeatTag kind = MatchBeatTag::attackRelease;
  double at;
  double target;
  double shot;
  double impactAt;
  bool melee;
};
CL_FIELDS(MatchBeatAttackRelease, kind, at, target, shot, impactAt, melee);
CL_TAG(MatchBeatAttackRelease, kind);

struct MatchBeatCastStart {
  MatchBeatTag kind = MatchBeatTag::castStart;
  double at;
  double n;
  double slot;
  base::Ref<ProgramInfo> info;
  double stage;
  base::Null<double> target;
  double fromX;
  double fromY;
  double toX;
  double toY;
  double releaseAt;
};
CL_FIELDS(MatchBeatCastStart, kind, at, n, slot, info, stage, target, fromX, fromY, toX, toY, releaseAt);
CL_TAG(MatchBeatCastStart, kind);

struct MatchBeatRetracted {
  MatchBeatTag kind = MatchBeatTag::retracted;
  double at;
  double n;
};
CL_FIELDS(MatchBeatRetracted, kind, at, n);
CL_TAG(MatchBeatRetracted, kind);

struct MatchBeatRelocation {
  MatchBeatTag kind = MatchBeatTag::relocation;
  double at;
  double fromX;
  double fromY;
  double toX;
  double toY;
};
CL_FIELDS(MatchBeatRelocation, kind, at, fromX, fromY, toX, toY);
CL_TAG(MatchBeatRelocation, kind);

struct MatchBeatOwnDown {
  MatchBeatTag kind = MatchBeatTag::ownDown;
  double at;
  double x;
  double y;
};
CL_FIELDS(MatchBeatOwnDown, kind, at, x, y);
CL_TAG(MatchBeatOwnDown, kind);

struct MatchBeatOwnRespawn {
  MatchBeatTag kind = MatchBeatTag::ownRespawn;
  double at;
  double x;
  double y;
};
CL_FIELDS(MatchBeatOwnRespawn, kind, at, x, y);
CL_TAG(MatchBeatOwnRespawn, kind);

struct MatchBeatToast {
  MatchBeatTag kind = MatchBeatTag::toast;
  double at;
  std::string text;
  /** The Program whose charge the line counts down to (game.ts showChargeWait); `text` is the line of that moment. */
  base::Opt<std::string> chargeWait;
};
CL_FIELDS(MatchBeatToast, kind, at, text, chargeWait);
CL_TAG(MatchBeatToast, kind);

/** A beat of the frame, before it is given the seam's shape (frame.ts). `at` is in ticks on the display clock. */
using MatchBeat = base::Union<MatchBeatEvent, MatchBeatAttackWindup, MatchBeatAttackRelease, MatchBeatCastStart, MatchBeatRetracted,
                              MatchBeatRelocation, MatchBeatOwnDown, MatchBeatOwnRespawn, MatchBeatToast>;

/** What castPredict.ts draws in a frame: the own casts ahead of the server. */
struct PredictedShape {
  HoloShape shape;
  base::Ref<HoloStyle> style;
  /** The piece this shape came from (none for wind-ups and channels). */
  base::Opt<Piece> piece = base::none;
  std::string program;
  double castSerial = 0;
  double pieceIndex = 0;
};
CL_FIELDS(PredictedShape, shape, style, piece, program, castSerial, pieceIndex);

struct MatchFrameOthers {
  base::Ref<EntityState> state;
  double integrity;
};
CL_FIELDS(MatchFrameOthers, state, integrity);

struct MatchFrameSelf {
  double x;
  double y;
  double facingX;
  double facingY;
  double integrity;
  bool concealed;
};
CL_FIELDS(MatchFrameSelf, x, y, facingX, facingY, integrity, concealed);

struct MatchFrameAim {
  double slot;
  base::Ref<AimResult> result;
};
CL_FIELDS(MatchFrameAim, slot, result);

struct MatchFrameQueued {
  double slot;
  double target;
  double range;
};
CL_FIELDS(MatchFrameQueued, slot, target, range);

/** Everything the frame builder reads of one stepped frame (frame.ts turns it into the seam's Frame). */
struct MatchFrame {
  base::Ref<sim::PlayerView> view;
  /** The view the picture stands in (structures as at contact), and the two around the render time. */
  base::Ref<sim::PlayerView> shown;
  /** The view whose events have reached the picture (contactViews.ts), and the views that reached it in this frame, in order. */
  base::Ref<sim::PlayerView> presented;
  base::Array<base::Ref<sim::PlayerView>> observed;
  /** The views that arrived from the server since the frame before, in order. */
  base::Array<base::Ref<sim::PlayerView>> arrived;
  base::Null<base::Ref<Interpolated>> ip;
  double est;
  double renderTick;
  /** Everything drawn that is not the own Operative, as interpolated (hidden ones and covered shots left out). */
  base::Array<base::Ref<MatchFrameOthers>> others;
  /** The own Operative as drawn, or null while it is offline. */
  base::Null<base::Ref<MatchFrameSelf>> self;
  base::Null<base::Ref<Pickable>> hovered;
  base::Null<base::Ref<MatchFrameAim>> aim;
  base::Null<base::Ref<MatchFrameQueued>> queued;
  base::Array<base::Ref<PredictedShape>> predicted;
  base::Array<MatchBeat> beats;
  /** The Program in each slot of the action bar, and what the bar counts with. */
  base::Array<base::Null<std::string>> slots;
};
CL_FIELDS(MatchFrame, view, shown, presented, observed, arrived, ip, est, renderTick, others, self, hovered, aim, queued, predicted, beats, slots);

/** Predicted own basic shots are told apart from projectile entities by ids above every entity id. */
inline constexpr double OWN_SHOT_ID = 1'000'000'000;

/** The slot of the Uplink every Operative holds (actionbar.ts, UPLINK_SLOT). */
inline constexpr double UPLINK_SLOT = PROGRAM_SLOTS;

CL_ENUM(MatchOrderPointKind, move, attackMove, refused);

struct MatchOrderPoint {
  double x;
  double y;
  double at;
  MatchOrderPointKind kind;
};
CL_FIELDS(MatchOrderPoint, x, y, at, kind);

struct MatchOrderTarget {
  double id;
  double at;
};
CL_FIELDS(MatchOrderTarget, id, at);

struct MatchPredictedStage {
  double stage;
  double until;
  double windowEnd;
  double total;
  double validUntil;
};
CL_FIELDS(MatchPredictedStage, stage, until, windowEnd, total, validUntil);

struct MatchAiming {
  double slot;
  base::Ref<ProgramInfo> info;
};
CL_FIELDS(MatchAiming, slot, info);

struct MatchSpent {
  double charges;
  double until;
};
CL_FIELDS(MatchSpent, charges, until);

struct MatchHeldMove {
  double lastX;
  double lastY;
  double at;
};
CL_FIELDS(MatchHeldMove, lastX, lastY, at);

struct MatchPointer {
  double x;
  double y;
  base::Null<double> hovered;
  bool onMap;
};
CL_FIELDS(MatchPointer, x, y, hovered, onMap);

struct StageNowResult {
  double stage;
  double of;
  double left;
  double total;
};
CL_FIELDS(StageNowResult, stage, of, left, total);

CL_ENUM(MatchOrigin, hand, script, resume);
CL_ENUM(ForeignCommandOrigin, script, resume);

/**
 * The script side of the match (client/scripts/matchScripts.h) where the match calls into it: game.ts `this.scripts`.
 * The browser's worker answered after the page had taken a view in; the native host answers at once, so the match
 * hands it the view after taking it in (`window`), once the clock runs.
 */
class MatchScriptSide {
 public:
  virtual ~MatchScriptSide() = default;
  /** The view was taken in: the hand's order is given again if a script's shot has left (game.ts afterView). */
  virtual void afterView(base::Ref<sim::PlayerView> view) = 0;
  /** The script's window on the server's view, while the clock runs (game.ts onView, held until goLive). */
  virtual void window(base::Ref<sim::PlayerView> view) = 0;
  /** The hand gave a command. */
  virtual void manual(sim::Command command) = 0;
  /** The hand cast an escape: its earlier attack order is over. */
  virtual void escaped() = 0;
  virtual void onAck(double n, double w) = 0;
  virtual void onRefused(double n) = 0;
};
CL_ENUM(ChannelOfResult, uplink, channel);

class Match {
 public:
  const base::Ref<protocol::MatchStart> match;
  const base::Ref<Nav> nav;
  const base::Ref<FogField> fog;
  const base::Ref<Timeline> timeline;
  const base::Ref<Predictor> predictor;
  const base::Ref<ProgramBook> book;
  const base::Ref<AttackFlights> attackPred;
  const base::Ref<CastPredictor> castPred;
  const base::Ref<CastQueue> castQueue = base::create<CastQueue>();
  const base::Map<double, base::Ref<DrawnBody>> lastPos = {};
  const base::Set<double> hidden = {};
  base::Null<base::Ref<sim::PlayerView>> latest = base::none;
  base::Array<base::Ref<ScheduledEvent>> queue = {};
  /** True once the end of the match was seen: no order goes out any more. */
  bool ended = false;
  /** The clock runs: orders are taken (game.ts, live). */
  bool live = false;
  bool aMode = false;
  bool shiftHeld = false;
  /** Where the last move or attack-move of the hand points, and when it was given (ms). */
  base::Null<base::Ref<MatchOrderPoint>> orderPoint = base::none;
  /**
   * The marker of a move order stands where the walk ends (nav.h moveEnd). False as the reference, which marked the
   * click; the session sets it (Session::marksRouteEnd).
   */
  bool marksRouteEnd = false;
  /** The unit or structure the hand's last order attacks, and when it was given (ms): game.ts effects.attackMarker. The last order's marker is the one shown. */
  base::Null<base::Ref<MatchOrderTarget>> orderTarget = base::none;
  /** Slot whose cast went out last, and when (ms): the bar flashes. */
  const base::Map<double, double> castAt = {};
  base::Array<base::Null<std::string>> slots = base::Array<base::Null<std::string>>::filled(PROGRAM_SLOTS, base::none);
  /** The first-match guides, which hear of orders, acknowledgements and views (the session sets them). */
  base::Null<base::Ref<Guides>> guides = base::none;
  /** The script side of this match (the session sets it when a package is locked for the match). */
  base::Null<base::Ref<MatchScriptSide>> scripts = base::none;

 private:
  /** The newest view that came before the clock ran: the script gets it when the clock starts (game.ts heldView). */
  base::Null<base::Ref<sim::PlayerView>> heldView = base::none;
  const base::Ref<MatchLink> link;
  const base::Ref<MatchSettings> settings;
  const base::Ref<protocol::ViewDecoder> decoder = base::create<protocol::ViewDecoder>();
  const base::Ref<ShotContacts> shotContacts = base::create<ShotContacts>();
  const base::Ref<ContactViews<base::Ref<sim::PlayerView>>> contactViews = base::create<ContactViews<base::Ref<sim::PlayerView>>>();
  const base::Ref<ActionGate> gate;
  const base::Ref<OrderGate> orders = base::create<OrderGate>();
  const base::Ref<ConcealDisplay> conceal = base::create<ConcealDisplay>();
  const double revealTicks;
  base::Null<base::Ref<HeldAction>> heldCast = base::none;
  base::Null<base::Ref<HeldAction>> heldAttack = base::none;
  const base::Map<double, sim::Command> actionCmds = {};
  double orderStamp = 0;
  const base::Set<double> deadUnits = {};
  base::Map<double, base::Ref<EntityState>> statesNow = {};
  const base::Map<std::string, base::Ref<MatchPredictedStage>> predictedStage = {};
  const base::Set<double> foreign = {};
  MatchOrigin origin = MatchOrigin::hand;
  base::Null<base::Ref<MatchAiming>> aiming = base::none;
  const base::Array<base::Ref<SentCast>> sentCasts = {};
  const base::Map<std::string, base::Ref<MatchSpent>> spent = {};
  const base::Map<double, double> nOfSeq = {};
  const base::Map<double, double> seqOfN = {};
  base::Null<bool> wasAlive = base::none;
  base::Null<base::Ref<OwnMotionSample>> lastOwnServer = base::none;
  bool fogFirst = true;
  double goAt = base::Infinity;
  base::Null<base::Ref<MatchHeldMove>> heldMove = base::none;
  base::Null<base::Ref<MatchPointer>> pointer = base::none;
  base::Null<base::Ref<Pickable>> hovered = base::none;
  double renderTick = 0;
  double slotRevision = -1;
  base::Array<MatchBeat> beats = {};
  base::Array<base::Ref<sim::PlayerView>> arrived = {};
  double now = 0;

 public:
  Match(base::Ref<protocol::MatchStart> match, base::Ref<MatchLink> link, base::Ref<MatchSettings> settings);

  /** game.ts startClock: the clock starts at `at` (ms); `anchored`: the views' tick 0 falls on it. */
  void startClock(double at, bool anchored);

  bool lastHitMarker();

  base::Null<std::string> uplinkId();

  double slotOf(std::string id);

  /** game.ts onMessage. */
  void onMessage(protocol::ServerMessage msg, double now);

 private:
  /** game.ts onView. */
  void onView(base::Ref<protocol::ViewMessage> msg, double now);

  /** game.ts castRefused: the charge shown as spent comes back, and the reason is said. */
  void castRefused(double n, std::string text, base::Opt<std::string> reason = base::none);

  /** game.ts followAttackMove: the attack-move's target choice is the core's; the prediction follows it. */
  void followAttackMove(base::Ref<sim::PlayerView> view);

  double estNow();

  void toast(std::string text);

  /** game.ts showChargeWait: a toast that counts down with the charge. */
  bool showChargeWait(std::string id);

  double send(sim::Command cmd);

 public:
  /** A command of the shop or of auto-buy (game.ts hands `cmd => this.send(cmd)` to both). */
  double sendCommand(sim::Command cmd);

 private:
  /** game.ts noteOrigin. */
  void noteOrigin(double n, sim::Command cmd);

 public:
  /**
   * game.ts foreignCommand: a command that does not come from the hand (the script's, or the hand's own earlier
   * order given again after a script's shot). It takes the hand's path without what belongs to a hand.
   */
  base::Null<double> foreignCommand(sim::Command cmd, ForeignCommandOrigin origin, double now);

 private:
  /** game.ts foreignCast. */
  double foreignCast(base::Ref<sim::CommandCast> cmd, base::Ref<sim::PlayerView> v);

  /** game.ts sendAction: sends an action, or holds it while an own cast still waits for its window boundary. */
  double sendAction(ActionKind kind, sim::Command cmd);

  void rememberAction(double n, sim::Command cmd);

  /** game.ts flushHeld: the cast once no earlier cast waits, the attack after it. */
  void flushHeld();

  /** game.ts dropHeldAttack. */
  void dropHeldAttack();

  /** game.ts actionDropped: the core dropped action `n` for a later action in the same window. */
  void actionDropped(double n, ActionKind kind);

  /** game.ts orderMove. Points inside walls snap to the nearest place the server will route to. */
  void orderMove(double x, double y, bool marker, bool internal = false);

  /** game.ts orderAttack. */
  void orderAttack(base::Ref<Pickable> target, bool allowOwn);

  /** game.ts movementOrdered: a held attack and a queued cast are no longer wanted; a channel ends. */
  void movementOrdered();

  /** game.ts escaped: an own cast that takes the Operative away ends every order given before it. */
  void escaped(double n);

  /** game.ts orderStop. */
  void orderStop();

  /** game.ts pickableOf, pickableOfStructure: the unit or structure an intent names, as it may be ordered at. */
  base::Null<base::Ref<Pickable>> pickable(double id);

  base::Ref<Pickable> pickableOfStructure(base::Ref<sim::StructureView> s);

  /** game.ts orderAttackMove: the core walks to the point and takes the targets; the client only sends the command. */
  void orderAttackMove(double x, double y, base::Null<base::Ref<Pickable>> target);

  base::Null<base::Ref<ProgramInfo>> programInSlot(double slot);

 public:
  base::Null<base::Ref<ProgramInfo>> ownProgram(base::Ref<sim::PlayerView> view, std::string id);

  /** Charges the bar and the checks count with: the server's, minus casts it has not answered yet. */
  double chargesOf(std::string id);

 private:
  /** Busy while the own wind-up or channel runs, in the prediction and on the server. */
  bool busyNow(base::Ref<sim::SelfView> s);

 public:
  /** game.ts aimInput. */
  base::Null<base::Ref<AimInput>> aimInput(base::Ref<ProgramInfo> info);

 private:
  /** game.ts beginAim: a Program key went down. */
  void beginAim(double slot, std::string keyLabel, std::string shopLabel);

  void cancelAim();

  /** game.ts releaseAim: the key came up or the left button confirmed. */
  void releaseAim();

  /** game.ts castNow. */
  void castNow(double slot, base::Ref<ProgramInfo> info);

  /** game.ts sendCast: sends a cast the aim allows and predicts it. */
  double sendCast(double slot, base::Ref<ProgramInfo> info, base::Ref<AimResult> r, double stage);

  /** game.ts uplink: the Uplink key casts at once, like a release. */
  void uplink();

 public:
  /** game.ts slotStatus, the part the charge countdown reads: how long until the Program `id` has a charge again, or none. */
  base::Null<base::Ref<ChargeWait>> chargeWait(std::string id);

  /** game.ts slotLock: why a slot cannot be cast right now. */
  base::Null<std::string> slotLock(std::string id, base::Ref<ProgramInfo> info, base::Ref<sim::PlayerView> v, double stage);

  /** The pointer on the ground and what is under it. */
  void setPointer(double x, double y, base::Null<double> hovered, bool onMap);

  /** Current pointer state on the map (or none before any pointer event). */
  base::Null<base::Ref<MatchPointer>> pointerPos() const { return pointer; }

  /** Session wall clock in milliseconds of the last step or input. */
  double nowMs() const { return now; }

 private:
  /** game.ts pick, as far as the client decides it: the drawing side names the unit, the client says whether it counts. */
  void refreshHover();

  bool open();

 public:
  /** Right click on the ground; `held` while the button stays down. */
  void moveTo(double x, double y, bool held, double now);

  /** Right click on a unit or structure. */
  void attackUnit(double target, double now, base::Null<base::Ref<Point>> at = base::none);

  /** The attack-move confirmed on the ground or on a unit. */
  void attackMoveTo(double x, double y, base::Null<double> target, double now);

 private:
  /** game.ts attackMoveClick: onto an enemy it attacks that enemy first, onto an own Drone it denies. */
  void attackMoveClick(double x, double y, base::Null<base::Ref<Pickable>> h);

 public:
  void stop(double now);

  void attackMoveMode(bool on);

  void programDown(double slot, std::string keyLabel, std::string shopLabel, double now);

  void programUp(double slot, double now);

  /** Right click or Escape while aiming, Escape with a queued cast or in attack-move mode. Returns whether it did something. */
  bool cancel(double now);

  void uplinkKey(double now);

  void minimapMove(double x, double y, double now);

  double ticks(double seconds);

  /** game.ts stageNow: the recast stage a Program is at as the client counts it now. */
  base::Ref<StageNowResult> stageNow(std::string id, base::Null<base::Ref<ProgramInfo>> info);

 private:
  /** game.ts noteStageCast. */
  void noteStageCast(base::Ref<ProgramInfo> info, double stage, double est);

  /** game.ts queueCast. */
  void queueCast(double slot, base::Ref<ProgramInfo> info, base::Ref<AimUnit> target);

  void cancelQueuedCast(base::Null<std::string> reason);

  /** game.ts updateQueuedCast: every frame, walk on towards the unit, cast once in range, or give up. */
  void updateQueuedCast(double est);

  base::Fn<base::Null<base::Ref<TargetInfo>>(double id)> lookup;

 public:
  /** The Program a seat holds under an id: from its public build, or the innate Uplink every seat holds. */
  base::Null<base::Ref<ProgramInfo>> infoOf(double seat, base::Null<std::string> program);

  double seatOf(base::Null<double> id);

  bool isOperative(double id);

 private:
  void setLastPos(double id, double x, double y, double radius, sim::ViewTeam team, std::string kind, std::string subtype, double maxIntegrity);

  /** game.ts processEvents: the view events whose time the picture has reached become beats, in order. */
  void processEvents(double renderTick, double selfId);

 public:
  /**
   * game.ts frame: one drawn frame. `now` is the client's clock in milliseconds, `dtMs` the time since the frame
   * before. Returns null until the first view has arrived.
   */
  base::Null<base::Ref<MatchFrame>> step(double now, double dtMs);

 private:
  /** actionbar.ts assign: when the build changed, its Programs take the slots, each keeping the one it has. */
  void assignSlots(base::Ref<sim::PlayerView> view);

 public:
  /** What an Operative is doing that is a channel, as figures show it (game.ts figureState). */
  base::Null<ChannelOfResult> channelOf(base::Ref<sim::PlayerView> view, base::Ref<sim::EntityView> e);
};

}  // namespace cl::client
