// The match's sound as decisions, without an audio engine: the reference of native/client/frame/audio.
// What packages/client/src/audio/matchBridge.ts decides from views, events, structures and objectives, and the
// part of packages/client/src/audio/engine.ts that docs/unreal/modules/audio/sheet.md and native/client/view/audio.h
// give to the logic: the voice pool's admission and stealing (pool.ts), the bus and sub-bus of a sound, the duck
// states with their durations folded into the bus gains (mixModel.ts), the announcer's queue and the one speech
// channel (announcerModel.ts, speechChannel.ts, voiceDirector.ts), the music's mode, intensity, low-pass, bass carve
// and end stinger (musicDirector.ts and the numbers of musicPlayer.ts), subtitles, threat badges and edge cues
// (cuesModel.ts). Where the bridge called the engine, the decision is recorded in the lists `frame` hands out.
//
// Not here, because it needs real playback: starting and stopping sources, filters, buffers, the pan and the
// distance gain of a positional sound (the audio module spatialises with its own listener; this file spatialises
// only where a decision hangs on the result: a sound at or below gain 0.01 is not started, another figure's line
// below 0.22 is not said), the bar grid and the crossfades of the stems, loading and the preload tiers (every file
// counts as loaded and the audio as unlocked).
//
// Time comes in as `now` in milliseconds, the first argument of every method; inside it is seconds, as the audio
// context's clock was. The browser's timers (a delayed announcer call, the Wrecker's fallback call, a follow-up
// file, the winner's line) are a list here; what is due runs at the start of the next call of any method, with
// that call's time.
//
// What only the audio module knows comes back through `speechStarted`, `speechEnded` and `voiceDropped` (the seam's
// intents of the same names). A file's length is asked from `lengthOf` (seconds, 0 = unknown): the ids are the
// sound id, the figure's line id, and "ann:<voice>/<file>" for the announcer. A sound of unknown length holds its
// voice of the pool until `voiceDropped` names it.
#pragma once

#include <string>

#include "base/base.h"
#include "client/audio/announcerModel.h"
#include "client/audio/cuesModel.h"
#include "client/audio/mixModel.h"
#include "client/audio/musicDirector.h"
#include "client/audio/pool.h"
#include "client/audio/relayContest.h"
#include "client/audio/settingsModel.h"
#include "client/audio/soundMap.h"
#include "client/audio/speechChannel.h"
#include "client/audio/voiceDirector.h"
#include "client/game/objectives.h"
#include "client/game/timeline.h"
#include "client/game/uplinkState.h"
#include "client/programs/model.h"
#include "protocol/messages.h"
#include "sim/content/data.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

CL_ENUM(SubBusName, none, ownCast, incoming, crowd, ambient);

/** view/audio.h Sound. `gain` is the catalogue's gain times the request's; the distance gain is the audio module's. */
struct AudioSound {
  double serial;
  std::string id;
  bool positional;
  double x;
  double y;
  double gain;
  double rate;
  double panScale;
  double tiltDb;
  double delay;
  AudioBus bus;
  SubBusName subBus;
  double priority;
  ImpactDuck duck;
  /** The serial of the voice this sound takes over (it fades over 25 ms), 0 = none. */
  double steals;
};
CL_FIELDS(AudioSound, serial, id, positional, x, y, gain, rate, panScale, tiltDb, delay, bus, subBus, priority, duck, steals);

/** view/audio.h Loop. `gain` is the catalogue's gain times the request's, 0 while the loop has no place. */
struct AudioLoop {
  double key;
  std::string id;
  bool positional;
  double x;
  double y;
  double gain;
  double rate;
  AudioBus bus;
  double smoothing;
};
CL_FIELDS(AudioLoop, key, id, positional, x, y, gain, rate, bus, smoothing);

CL_ENUM(AudioLineKind, announcer, figure);
/** view/audio.h Line. */
struct AudioLine {
  double serial;
  std::string id;
  AudioLineKind kind;
  bool positional;
  double x;
  double y;
  double gain;
};
CL_FIELDS(AudioLine, serial, id, kind, positional, x, y, gain);

CL_ENUM(AudioMusicMode, silent, menu, match, matchEnd);
/** view/audio.h Music. */
struct AudioMusic {
  AudioMusicMode mode;
  MatchMusicIntensity intensity;
  double lowpassHz;
  double bassCarveDb;
  std::string stinger;
  double bedLift;
};
CL_FIELDS(AudioMusic, mode, intensity, lowpassHz, bassCarveDb, stinger, bedLift);

/** view/hud.h Subtitle, ThreatBadge, EdgeCue. Times are seconds on the clock of `now`. */
struct AudioSubtitle {
  bool announcer;
  std::string speaker;
  std::string text;
  double until;
};
CL_FIELDS(AudioSubtitle, announcer, speaker, text, until);

struct AudioThreat {
  std::string kind;
  std::string text;
  std::string severity;
};
CL_FIELDS(AudioThreat, kind, text, severity);

CL_ENUM(AudioEdgeCueSide, upper, lower, left, right);
struct AudioEdgeCue {
  std::string label;
  std::string severity;
  AudioEdgeCueSide side;
  double until;
};
CL_FIELDS(AudioEdgeCue, label, severity, side, until);

CL_ENUM(AudioFrameWorldStop, none, matchEnd, left);
/** view/audio.h Audio with the three lists of view/hud.h the sound fills. */
struct AudioFrame {
  base::Array<base::Ref<AudioSound>> sounds;
  base::Array<base::Ref<AudioLoop>> loops;
  base::Array<base::Ref<AudioLine>> lines;
  base::Ref<AudioMusic> music;
  double master;
  /** protected, sfx, bed, music, announcer, voice. */
  base::Array<double> busGain;
  base::Array<bool> busFast;
  /** own cast, incoming, crowd, ambient: dB below their bus. */
  base::Array<double> subBusDb;
  double limiterThresholdDb;
  double limiterRatio;
  bool mono;
  base::Array<base::Ref<AudioSubtitle>> subtitles;
  base::Array<base::Ref<AudioThreat>> threats;
  base::Array<base::Ref<AudioEdgeCue>> edgeCues;
  double subtitleScale;
  /**
   * engine.ts stopWorld, which view/audio.h has no field for: "matchEnd" = every playing effect but core_destroyed
   * fades over 40 ms and the loops stop; "left" = the same with nothing kept, and the line in progress is cut.
   */
  AudioFrameWorldStop worldStop;
};
CL_FIELDS(AudioFrame, sounds, loops, lines, music, master, busGain, busFast, subBusDb, limiterThresholdDb, limiterRatio, mono, subtitles, threats,
          edgeCues, subtitleScale, worldStop);

struct Place {
  double x;
  double y;
};
CL_FIELDS(Place, x, y);

struct LoopState {
  double key;
  std::string id;
  bool positional;
  double x;
  double y;
  double gain;
  double rate;
  AudioBus bus;
  double smoothing;
};
CL_FIELDS(LoopState, key, id, positional, x, y, gain, rate, bus, smoothing);

/** What waits in the speech channel for a figure (engine.ts, the channel's payload without the buffer). */
struct VoiceWait {
  base::Ref<VoiceGo> go;
  std::string figure;
  base::Null<base::Ref<Place>> at;
};
CL_FIELDS(VoiceWait, go, figure, at);

struct Followup {
  AnnouncerEvent event;
  std::string file;
  std::string text;
  double delay;
};
CL_FIELDS(Followup, event, file, text, delay);

/** The announcer file handed out last and what follows it (engine.ts playAnnouncerBuffer's closure). */
struct AnnouncerLine {
  double serial;
  double seq;
  std::string file;
  std::string text;
  base::Array<base::Ref<Followup>> rest;
};
CL_FIELDS(AnnouncerLine, serial, seq, file, text, rest);

struct FigureLine {
  double serial;
  base::Ref<VoiceGo> go;
  double sentAt;
};
CL_FIELDS(FigureLine, serial, go, sentAt);

CL_ENUM(TimerKind, announce, wreckerFallback, followup, victoryLine, wreckerLanding, wreckerDespawn);
CL_ENUM(TimerLane, top, bottom);
CL_ENUM(TimerCoreFollowup, core_exposed_own, core_exposed_enemy);
struct Timer {
  double id;
  double at;
  TimerKind kind;
  base::Null<AnnouncerEvent> event;
  base::Null<TimerLane> lane;
  base::Null<TimerCoreFollowup> coreFollowup;
  double seq;
  base::Null<base::Ref<Followup>> next;
  base::Array<base::Ref<Followup>> rest;
  /** wreckerLanding, wreckerDespawn: where the body fell. */
  double x = 0;
  double y = 0;
};
CL_FIELDS(Timer, id, at, kind, event, lane, coreFollowup, seq, next, rest, x, y);

struct AudioDirectorLastPosResult {
  double x;
  double y;
  base::Opt<double> maxIntegrity = base::none;
};
CL_FIELDS(AudioDirectorLastPosResult, x, y, maxIntegrity);

struct AudioDirectorTelegraphs {
  double x;
  double y;
  std::string look;
  double seen;
};
CL_FIELDS(AudioDirectorTelegraphs, x, y, look, seen);

CL_ENUM(AudioDirectorPendingWreckerAnnEvent, wrecker_taken_own, wrecker_taken_enemy);
CL_ENUM(AudioDirectorPendingWreckerAnnLane, top, bottom);
struct AudioDirectorPendingWreckerAnn {
  AudioDirectorPendingWreckerAnnEvent event;
  base::Null<AudioDirectorPendingWreckerAnnLane> lane;
  double fallbackTimer;
};
CL_FIELDS(AudioDirectorPendingWreckerAnn, event, lane, fallbackTimer);

CL_ENUM(AudioDirectorMusicMode, silent, menu, match, matchEnd);
CL_ENUM(AudioDirectorOutWorldStop, none, matchEnd, left);
CL_ENUM(OnShopEventKind, purchase, quote_ok, insufficient);
CL_ENUM(MusicTrack, menu, match);
CL_ENUM(AnnounceLane, top, bottom);
CL_ENUM(AnnounceCoreFollowup, core_exposed_own, core_exposed_enemy);
CL_ENUM(FireAnnounceLane, top, bottom);
CL_ENUM(FireAnnounceCoreFollowup, core_exposed_own, core_exposed_enemy);

class AudioDirector {
 private:
  // ---- matchBridge.ts MatchAudioBridge
  base::Array<base::Ref<SoundRequest>> contactSounds{};
  base::Array<base::Ref<SoundRequest>> submittedSounds{};
  base::Array<base::Ref<SoundRequest>> presentingSounds{};
  const base::Ref<protocol::MatchStart> match;
  const base::Ref<AudioSettings> settings;
  const base::Fn<base::Null<base::Ref<ProgramInfo>>(double, base::Null<std::string>)> infoOf;
  const base::Fn<double(base::Null<double>)> seatOfEntity;
  const base::Fn<base::Opt<base::Ref<AudioDirectorLastPosResult>>(double)> lastPos;
  const base::Fn<double(std::string)> lengthOf;
  const base::Ref<AudioCuesModel> cues = base::create<AudioCuesModel>();
  const base::Ref<KillStreakTracker> streaks = base::create<KillStreakTracker>();
  const base::Ref<MusicDirector> musicDir = base::create<MusicDirector>();
  const base::Map<double, base::Ref<UnitInfo>> unitInfo{};
  const base::Set<double> heardZones{};
  const base::Map<double, base::Ref<AudioDirectorTelegraphs>> telegraphs{};
  const base::Set<double> lockedBy{};
  const base::Map<double, double> coreStage{};
  const base::Map<double, bool> coreVulnerable{};
  const base::Map<double, double> nextStructureWarningMs{};
  const base::Set<double> gateWhine{};
  const base::Array<double> fightTimes{};
  const bool multiLane;
  bool hornPlayed = false;
  bool startAnnQueued = false;
  bool startVoiceDone = false;
  double startAt = 0;
  bool endSounded = false;
  bool lowIntegritySaid = false;
  double lastLowPulseAt = -1e9;
  double lastAmbushCueAt = -1e9;
  double lastCoreFireAt = -1e9;
  double lastStructureFightAt = -1e9;
  double lastCoreAlarmTick = -1e9;
  double lastStepMs = 0;
  base::Null<bool> prevRelayUp = base::none;
  const base::Ref<RelayContest> relayContest = base::create<RelayContest>();
  double prevRelayTickStep = 0;
  /** everyEvent: the camp buffs the own Operative held in the frame before, while it lived. */
  base::Array<std::string> heldBuffs{};
  bool heldBuffsAlive = false;
  bool prevDisabled = false;
  bool prevRooted = false;
  base::Null<base::Ref<sim::PlayerView>> latestView = base::none;
  double listenX = 0;
  double listenY = 0;
  base::Null<base::Ref<AudioDirectorPendingWreckerAnn>> pendingWreckerAnn = base::none;

  // ---- engine.ts AudioEngine, the logic's part
  const base::Ref<VoicePool> pool = base::create<VoicePool>(24, 4);
  const base::Ref<VoiceDirector> voices = base::create<VoiceDirector>(6.5);
  const base::Ref<AnnouncerQueue> announcer = base::create<AnnouncerQueue>();
  const base::Ref<SpeechChannel<base::Ref<VoiceWait>>> speech = base::create<SpeechChannel<base::Ref<VoiceWait>>>();
  const base::Map<std::string, base::Ref<LoopState>> loops{};
  double nextLoopKey = 1;
  double zoomScale = 1;
  /** How much wider than 16:9 the view is (view/intents.h CameraFocus::width): the listener's side metres stretch with it. */
  double widthScale = 1;
  base::Null<base::Ref<FigureLine>> line = base::none;
  base::Null<base::Ref<AnnouncerLine>> annLine = base::none;
  /** engine.ts annSrc !== null: an announcer file sounds (the duck state "announcer speaking"). */
  bool annSounding = false;
  double annSeq = 0;
  double lineSerial = 0;
  double threatUntil = 0;
  double personalDuckUntil = 0;
  double heavyDuckUntil = 0;
  double programDuckUntil = 0;
  double incomingSkillshotDuckUntil = 0;
  double interruptDuckUntil = 0;
  bool uplinkChannelActive = false;
  bool matchOver = false;
  bool safeBaseActive = false;
  bool deadActive = false;
  double crowdDensity = 0;

  // ---- musicPlayer.ts MusicPlayer, what view/audio.h Music carries of it
  AudioDirectorMusicMode musicMode = AudioDirectorMusicMode::silent;
  MatchMusicIntensity musicIntensity = MatchMusicIntensity::calm;
  std::string stingerId = "";
  double bedLift = 1;

  // ---- the browser's timers
  const base::Array<base::Ref<Timer>> timers{};
  double nextTimerId = 1;

  // ---- what `frame` hands out
  base::Array<base::Ref<AudioSound>> outSounds{};
  base::Array<base::Ref<AudioLine>> outLines{};
  AudioDirectorOutWorldStop outWorldStop = AudioDirectorOutWorldStop::none;
  base::Null<base::Ref<AudioCuePresentation>> shown = base::none;

 public:
  /** matchBridge.ts constructor (the preload of matchBridge.ts preloadMatch is the audio module's). */
  AudioDirector(base::Ref<protocol::MatchStart> match, base::Ref<AudioSettings> settings,
                base::Fn<base::Null<base::Ref<ProgramInfo>>(double, base::Null<std::string>)> infoOf,
                base::Fn<double(base::Null<double>)> seatOfEntity, base::Fn<base::Opt<base::Ref<AudioDirectorLastPosResult>>(double)> lastPos,
                base::Opt<base::Fn<double(std::string)>> lengthOf = base::none);

  /** matchBridge.ts submittedFrame: a contact's sound starts two presented frames after its event. */
  void submittedFrame(double now);

  /** matchBridge.ts onOwnAttack. */
  void onOwnAttack(double now, double x, double y, double attackRange, base::Null<double> targetId, base::Opt<bool> meleeOverride = base::none);

  /** matchBridge.ts onOwnCast. */
  void onOwnCast(double now, base::Ref<ProgramInfo> info, double x, double y, base::Null<double> targetId);

  /** matchBridge.ts onWreckerLanding. */
  void onWreckerLanding(double now, double x, double y);

  /** matchBridge.ts onWreckerDespawn. */
  void onWreckerDespawn(double now, double x, double y);

  /** matchBridge.ts syncUplink. */
  void syncUplink(double now, base::Array<base::Ref<ActiveUplinkChannel>> channels, base::Array<base::Ref<UplinkTransition>> transitions);

  /** matchBridge.ts onShopEvent. */
  void onShopEvent(double now, OnShopEventKind kind);

  /** matchBridge.ts onOwnRespawn. */
  void onOwnRespawn(double now);

  /**
   * Whether the match is seen. The horn waits for the first view while it is (the start's announcer call and the own
   * figure's line are timed from the horn). The browser played the horn with the first view, which the server sends
   * when the match starts, before its loading; the browser's loading screen was short. A client whose loading screen
   * stands longer (the engine's, native/client/seam/seamSound.h) sets this from the screen Match on. True by default.
   */
  bool matchSeen = true;

  /**
   * Every event of a match that matters to the player has a sound of its own (a destroyed tower had none, like
   * much else). False by default: the browser's bridge as it was, which is what the tapes
   * of the reference client hold. A client that sets it (the engine's, through Session::everyEventSounds) hears in
   * addition, each listed with its reason in docs/unreal/modules/audio/sheet.md, section 12:
   * - what the browser's game played beside the bridge and the port had lost: the Relay taken (obj_relay_own,
   *   obj_relay_enemy), the Wrecker in its pit (obj_wrecker_spawn and a step at the pit), the Wrecker taken
   *   (obj_wrecker_own, obj_wrecker_enemy 1.72 s on), its body landing (wrecker_ground_impact) and powering down
   *   (wrecker_despawn), timed from its death as units.ts timed them from its death clip;
   * - news of the whole map: a Node that falls anywhere (obj_node_own, obj_node_enemy), a Gate that goes down while
   *   the Core was open already (obj_gate_own, obj_gate_enemy; a Gate that opens the Core has obj_core_exposed_*), a
   *   Gate back online and the Core's fall out of earshot (gate_online, core_destroyed without a place);
   * - the Relay opening and the own Relay being taken (obj_relay_open, obj_relay_contested), each a quarter of a
   *   second before the announcer's call;
   * - the own Operative's death (op_death_self in place of op_death_ally), a camp buff of its own running out
   *   (buff_expired), the shop opening and closing (ui_click);
   * - an enemy Operative's basic attack a little below the own (rivalAttackSounds), where the browser gave it the
   *   crowd's gain.
   */
  bool everyEvent = false;

  /** The shop opened or closed (everyEvent): ui_click, which the sound list had and nothing played. */
  void onShopToggle(double now);

  /** matchBridge.ts onView. */
  void onView(double now, base::Ref<sim::PlayerView> view);

  /** matchBridge.ts onKill. */
  void onKill(double now, base::Ref<sim::ViewEventKill> ev, sim::TeamName myTeam);

  /** The engine needs the current listener before the first event of the frame. */
  void setListener(double x, double y, double zoom, double width);

  /** Returns the structure to mark on the HUD when this event sounded a distant attack warning. */
  base::Opt<base::Ref<sim::StructureView>> onEvent(double now, sim::ViewEvent ev, double selfId, sim::TeamName myTeam, bool shownAlready);

 private:
  /** matchBridge.ts handleStructureEvent. */
  void handleStructureEvent(double now, base::Ref<sim::ViewEventStructure> ev, sim::TeamName myTeam);

  /** matchBridge.ts handleObjective. */
  void handleObjective(double now, base::Ref<sim::ViewEventObjective> ev, sim::TeamName myTeam);

 public:
  /** matchBridge.ts onFrame. `listenX`, `listenY`, `zoomScale`, `widthScale`: the camera (view/intents.h CameraFocus). */
  void onFrame(double now, base::Ref<sim::PlayerView> view, base::Ref<sim::PlayerView> shown, base::Array<base::Ref<EntityState>> states,
               double renderTick, base::Null<base::Ref<WorldState>> worldState, double listenX, double listenY, double zoomScale,
               double widthScale = 1);

 private:
  /** matchBridge.ts say. */
  base::Null<base::Ref<VoiceGo>> say(double seat, VoiceOccasion occasion, double t);

  /** matchBridge.ts isEnemyOperative. */
  bool isEnemyOperative(double id);

  /** matchBridge.ts programMeta. */
  base::Ref<CastMeta> programMeta(base::Ref<ProgramInfo> info, bool ally);

  /** matchBridge.ts castMetaOf. */
  base::Null<base::Ref<CastMeta>> castMetaOf(base::Null<double> casterId, base::Null<std::string> program, sim::TeamName myTeam);

  /** game.ts lookOf (the bridge's host option of that name): the damage look of a Program for its sounds. */
  std::string lookOf(base::Null<double> casterId, base::Null<std::string> program);

 public:
  /** matchBridge.ts dispose. */
  void dispose(double now);

  /**
   * The line `serial` starts to sound. The browser raises the subtitle then (engine.ts playAnnouncerBuffer; for a
   * figure engine.ts startVoice, after the file's leading silence, which only the audio module can measure): so a
   * figure's line is reported when its speech sets in, and what passed since it was handed out is that silence.
   */
  void speechStarted(double now, double serial, double seconds = 0, double leadSilence = 0);

  /**
   * The line `serial` has ended: engine.ts playAnnouncerBuffer's and startVoice's `onended`. A line's real length
   * cannot be decided here, so its end is an input.
   */
  void speechEnded(double now, double serial);

  /**
   * The effect `serial` no longer sounds (it ended, or the audio module could not keep it): its voice of the pool is
   * free. engine.ts leaves this to the buffer's length, which pool.ts counts; a sound whose length `lengthOf` did
   * not know is held until this report.
   */
  void voiceDropped(double now, double serial);

  /** What is to be heard and shown in this frame (view/audio.h Audio; engine.ts apply for the gains). */
  base::Ref<AudioFrame> frame(double now);

 private:
  /** engine.ts setCrowdDensity. */
  void setCrowdDensity(double density);

  /** engine.ts setMusicContext (null = leave as it is). */
  void setMusicContext(base::Null<bool> uplinkChannel, base::Null<bool> safeBase, base::Null<bool> dead);

  /** engine.ts triggerThreatDuck. */
  void triggerThreatDuck(double durationSec, double t);

  /** engine.ts triggerImpactDuck. */
  void triggerImpactDuck(ImpactDuck kind, double durationSec, double t);

  /** engine.ts play: the pool's admission, the bus and sub-bus, the duck it starts. */
  void play(base::Ref<SoundRequest> req, double t, const std::string& poolId = {});

  /** The distance gain of a place at the listener (1 within 11 m, 0 beyond 32 m). */
  double heardAt(double x, double y);

  /** everyEvent: a cue of the whole map, on the incoming sub-bus so that the announcer's call ducks it. */
  void playNews(std::string id, double t);

  /** engine.ts loop (rate null = as it is). The loop's distance gain and pan are the audio module's. */
  void loop(std::string id, base::Null<base::Ref<Place>> at, base::Null<double> rate, double gain, double tau, bool unplaced);

  /** engine.ts stopWorld (`keepAnnouncer` = the match has ended; then core_destroyed is the effect that stays). */
  void stopWorld(bool keepAnnouncer, double t);

  /** engine.ts music with musicPlayer.ts setMode: entering a match starts calm. */
  void music(base::Null<MusicTrack> track);

  /** engine.ts setMusicIntensity with musicPlayer.ts setIntensity (the grid and the crossfade are the audio module's). */
  void setMusicIntensity(MatchMusicIntensity intensity);

  /** engine.ts stinger with musicPlayer.ts playEndStinger: the stems go, the beds rise to 1.45, the stinger after 1.35 s. */
  void stinger(std::string id, double t);

  /** engine.ts announce. */
  void announce(double now, AnnouncerEvent event, base::Null<AnnounceLane> lane, base::Null<AnnounceCoreFollowup> coreFollowup, double delaySec);

  /** engine.ts announce, its `fire`. */
  void fireAnnounce(AnnouncerEvent event, base::Null<FireAnnounceLane> lane, base::Null<FireAnnounceCoreFollowup> coreFollowup, double t);

  /** engine.ts pumpSpeech. */
  void pumpSpeech(double t);

  /** engine.ts playAnnouncerCall (every file counts as loaded, so its first file follows at once). */
  void playAnnouncerCall(base::Ref<AnnouncerPlay> call, double t);

  /** engine.ts playAnnouncerBuffer: one file of a call; its end comes back as `speechEnded`. */
  void playAnnouncerFile(double seq, base::Ref<Followup> part, base::Array<base::Ref<Followup>> rest, double t);

  /** engine.ts finishAnnouncer. */
  void finishAnnouncer(double t);

  /** engine.ts stopAnnouncer. */
  void stopAnnouncer(double t);

  /** engine.ts stopVoiceLine. */
  void stopVoiceLine(double t);

  /** engine.ts say. */
  base::Null<base::Ref<VoiceGo>> sayLine(std::string figure, VoiceOccasion occasion, double priority, base::Null<base::Ref<Place>> at, double t);

  /** engine.ts startVoice: its end comes back as `speechEnded`, its subtitle is raised by `speechStarted`. */
  void startVoice(base::Ref<VoiceWait> wait, double t);

  // ---------------------------------------------------------------------------------------------------------------
  // The browser's timers (window.setTimeout in matchBridge.ts and engine.ts).
  double setTimer(double at, TimerKind kind, double x = 0, double y = 0);

  base::Null<base::Ref<Timer>> timerOf(double id);

  void clearTimer(double id);

  /** Runs what is due, the earliest first, among equals the one set first. */
  void runTimers(double now);

  void fireTimer(base::Ref<Timer> timer, double now);
};

}  // namespace cl::client
