#pragma once
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "CoreMinimal.h"
#include "StreamUplinks.h"
#include "client/view/client.h"

/**
 * A stand-in for the client object (cl::view::Client) that plays back one seat of a recorded match: the oracle's
 * stream of that seat's views, made small by Build/stream_to_replay.py. It fills the seam's frame the way
 * native/client will: positions interpolated between windows on a display clock, facing and drawn speed from the
 * movement, an action per body from the beats (attack, cast, death, respawn), the dead listed while they are to be
 * seen. It exists so that the engine shows a real match's movement before native/client does; it knows nothing of
 * the rules, predicts nothing and takes no orders. What it does not fill: the interface's models (hud, shop,
 * editor), fog, zones, the sound.
 */
class FCyberlaneStreamClient final : public cl::view::Client {
public:
  /** Reads a .replay.jsonl file; nullptr and a reason when it cannot. */
  static std::unique_ptr<FCyberlaneStreamClient> Load(const FString& File, FString& OutError);
  /** The same from the file's lines (tests write them in place). */
  static std::unique_ptr<FCyberlaneStreamClient> Parse(const TArray<FString>& Lines, FString& OutError);

  virtual const cl::view::Frame& advance(double Seconds) override;
  virtual const cl::view::Frame& frame() const override { return Out; }
  virtual void send(const cl::view::Intent&) override {}

  /** Jumps the display clock to a match time (seconds); bodies stand where they were then. */
  void Seek(double MatchSeconds);
  double Now() const { return Clock; }
  double Duration() const;
  void SetMapSize(float Width, float Height) { MapWidth = Width; MapHeight = Height; }
  /** Where the seat's own Operative stood in the last frame; false while it is not listed. */
  bool SelfPosition(FVector2D& OutMap) const;

private:
  struct FUnit {
    int32 Id = -1;
    cl::view::EntityKind Kind = cl::view::EntityKind::Drone;
    cl::view::Text Subtype, Lane, CastProgram;
    cl::view::Team Team = cl::view::Team::Neutral;
    int32 Seat = -1, Target = -1;
    float X = 0, Y = 0, Radius = 0.5f, Integrity = 0, MaxIntegrity = 0, Shield = 0;
    bool bChannel = false;
    /** Ticks the cast or channel has left (the view's casting.ticksLeft); -1 in a replay file that does not say. */
    int32 CastLeft = -1;
  };
  struct FStructure {
    int32 Id = -1, Target = -1;
    cl::view::Text MapId, Kind, Lane;
    cl::view::Team Team = cl::view::Team::A;
    float X = 0, Y = 0, Radius = 0, AttackRange = 0, Integrity = 0, MaxIntegrity = 0;
    cl::view::StructureStatus Status = cl::view::StructureStatus::Up;
    bool bVisible = false;
  };
  enum class EBeat : uint8 { Attack, Cast, Death, Respawn, Damage };
  struct FBeat {
    EBeat Type = EBeat::Attack;
    int32 Tick = 0, A = -1, B = -1, Windup = 0;
    float X = 0, Y = 0, Amount = 0;
    cl::view::Text Program;
    cl::view::AimShape Shape = cl::view::AimShape::None;
  };
  struct FSeatState { int32 Seat = -1, Entity = -1; bool bAlive = false; };
  struct FWindow {
    int32 Tick = 0, Self = -1;
    TArray<FUnit> Units;  // sorted by id
    TArray<FStructure> Structures;
    TArray<FBeat> Beats;
    TArray<FSeatState> Seats;
  };
  /** What the stand-in remembers of a body between frames. */
  struct FTrack {
    cl::view::Vec2 Facing{0.f, 1.f};
    cl::view::Vec2 Travel;
    float Speed = 0.f;
    cl::view::Action Action;
    // Actions taken ahead of the clock, in the order of their beats: each becomes the body's action at its beat
    // (an attack taken ahead must not take the place of a cast that has not been shown yet).
    TArray<cl::view::Action> Pending;
    uint32 Serial = 0;
    // The chain of basic attacks is counted per kind, ranged [0] and melee [1], as the browser client did.
    int32 Combo[2] = {0, 0};
    double LastAttack[2] = {-100.0, -100.0};
    double DeathAt = -1.0;
    double SpawnAt = -1.0;
    /** The last moment it did not channel the Uplink. */
    double UplinkSince = 0.0;
    FUnit Last;
    /** A projectile's shooter, found once when it is first seen (-1: none found). */
    int32 Shooter = -1;
    bool bShooterSought = false;
    bool bSeen = false;
    /** When it came into the view (display clock): it fades in over 0.2 s. */
    double SeenSince = -1.0;
  };

  cl::view::Text Intern(const FString& Value);
  const FUnit* Find(const FWindow& Window, int32 Id) const;
  void TakeBeats(const FWindow& Window);
  void Build(double DeltaSeconds);

  TArray<FWindow> Windows;
  std::unordered_set<std::string> Names;
  int32 TickRate = 30, TeamSize = 4, SeatCount = 0, OwnSeat = 0;
  cl::view::Team OwnTeam = cl::view::Team::A;
  cl::view::Text MapId, Mode;
  std::vector<cl::view::Text> Figures;
  float MapWidth = 240.f, MapHeight = 150.f;

  double Clock = 0.0;
  int32 BeatCursor = 0;
  TMap<int32, FTrack> Tracks, StructureTracks;
  /** The Uplinks' channels and beats (StreamUplinks.h); `UplinkTicks` is the longest channel the recording shows. */
  FCyberlaneStreamUplinks Uplinks;
  int32 UplinkTicks = 120, WindowTicks = 3;
  FVector2D OwnAt = FVector2D::ZeroVector;
  bool bOwnListed = false;

  // The frame handed out and what its lists point into.
  cl::view::Frame Out;
  std::vector<cl::view::Entity> Entities;
  std::vector<cl::view::Structure> Structures;
  std::vector<cl::view::Player> Players;
  std::vector<cl::view::Event> Events;
  /** Damage beats taken ahead of the clock, handed out when the clock reaches them. */
  TArray<FBeat> Due;
  /** The stream's other beats (attack, cast, death, respawn) as the view's events, taken ahead likewise. */
  std::vector<cl::view::Event> Ahead;
  /** The last moments' attack releases: a shot's shooter is found among them. */
  struct FReleased { int32 Attacker = -1, Target = -1; double At = 0.0; float X = 0.f, Y = 0.f; };
  TArray<FReleased> Released;
  /** Each structure's state in the frame before: a change is handed out as StructureChanged. */
  struct FStateBefore { cl::view::StructureStatus Status = cl::view::StructureStatus::Up; bool bVisible = false; };
  TMap<int32, FStateBefore> StatusBefore;
  TArray<int32, TInlineAllocator<4>> SeenChanging;  // structures whose change this frame is seen
  bool bSought = true;
};
