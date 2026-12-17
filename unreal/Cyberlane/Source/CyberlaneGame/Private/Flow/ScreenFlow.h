#pragma once
#include "CoreMinimal.h"
#include "LoadWatch.h"
#include "client/view/frame.h"
#include "client/view/intents.h"

class UWorld;

/**
 * Follows Frame::screen and has ready what the screen needs (Game.md, section 3). It keeps no state of the flow
 * itself, only what of the engine's side is built. While the client loads (or a match already runs and nothing
 * stands yet) it goes through the steps of EStep behind the loading card and reports all of it as LoadingProgress;
 * `ready` only when the world stands, every model, picture and sound is in memory, everything a match draws has been
 * drawn once behind the card with its pipelines compiled and its textures resident, and the frame time has been
 * steady for 0.3 s after that (a loading screen may wait until everything is there).
 */
class CYBERLANEGAME_API FCyberlaneScreenFlow {
public:
  /** `Focus`: where the match camera looks (the own spawn during the loading), in map metres. */
  void Update(UWorld& World, const cl::view::Frame& Frame, double DeltaSeconds, const FVector2D& Focus, TFunctionRef<void(const cl::view::Intent&)> Send);
  bool IsBuilt() const { return bBuilt; }
  bool IsReady() const { return bReady; }
  /** The scene file of a map: -CyberlaneScene=<file>, else Scenes/<map>.json beside the project or the game. */
  static FString SceneFile(const FString& MapId);

  /** The frame time has been steady: every frame of the last 0.3 s within a quarter of their mean. */
  struct FSteady {
    void Add(double DeltaSeconds);
    bool IsSteady() const { return Held >= 0.3; }
    double Mean = 0.0, Held = 0.0;
  };

  enum class EStep : uint8 {
    Wait,    // the loading card is drawn and the match's music has risen before the build holds the game
    Build,   // the map's world, in one frame
    Models,  // the roster's figures, every Drone, neutral and structure, one model per frame
    Stand,   // everything a match draws stands behind the card: the frame's bodies, a row of every other model, the effect pools, the HUD
    Settle,  // until no pipeline is being compiled, no shader job runs, no texture is wanted and nothing loads, for QuietSeconds
    Warm,    // the row is gone: twelve frames of the match's own view and a steady frame time
    Ready,
  };
  /**
   * Seconds without anything arriving after which the loading goes on with what is there, so that a part that never
   * settles does not hold the match (matchLoader.ts, STALL_MS). The server itself stops waiting for a seat whose
   * progress has not moved for 60 s, and for any seat after 10 minutes (native/server/loading.cpp, DEFAULT_LOADING).
   */
  static constexpr double StallSeconds = 15.0;
  /**
   * Nothing may be pending for this long before the start view counts as complete (matchLoader.ts had QUIET_MS 300;
   * the engine issues its streaming requests in waves, so a little longer).
   */
  static constexpr double QuietSeconds = 0.5;

  /** The parts of the bar, each 0..1. */
  struct FParts {
    float Sounds = 0.f, Built = 0.f, Models = 0.f, Pictures = 0.f, Pipelines = 0.f, Textures = 0.f, Warm = 0.f, Settled = 0.f;
  };
  /** The whole, 0..1: 1 only when every part is done. The engine's wait is its pipelines and textures, so they weigh most. */
  static float Share(const FParts& Parts);

private:
  void Begin();
  void Enter(EStep Next, double Now);
  void EndStand(UWorld& World);
  cl::view::Screen Seen = cl::view::Screen::Boot;
  EStep Step = EStep::Wait;
  bool bBuilt = false, bReady = false, bStand = false, bHurried = false;
  int32 FramesHere = 0, Warm = 0, Loaded = 0, StandFrames = 0;
  double SinceReport = 0.0, SinceSaid = 0.0, BeganAt = 0.0, StepAt = 0.0, MovedAt = 0.0, QuietSince = -1.0, WatchUntil = 0.0, WatchNext = 0.0;
  /** What had arrived at the last frame, the least still pending in this step, and the most there ever was. */
  int32 LateSeen = 0;
  int32 Arrived = -1, Least = MAX_int32, PeakPipelines = 0, PeakTextures = 0;
  FCyberlaneLoadPending Pending;
  TArray<TPair<int32, FName>> ToLoad;  // 0 Operative, 1 unit, 2 structure
  FCyberlaneLoadWatch Watch;
  FCyberlaneMatchAssets Assets;
  FSteady Steady;
  FString BuiltFile;
  FVector2D StandAt = FVector2D::ZeroVector;
};
