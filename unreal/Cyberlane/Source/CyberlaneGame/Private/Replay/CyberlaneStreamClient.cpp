#include "CyberlaneStreamClient.h"
#include <algorithm>

#include "Algo/BinarySearch.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace cl::view;

namespace {
// Beats are taken this far ahead of the display clock, so that a wind-up is seen before its release.
constexpr int32 kLookAheadTicks = 12;
// An attack's action lasts as long as the longest delivered attack clip can still play after its marker (the body's
// clip ends by itself, and the next action takes over when its start is reached).
constexpr double kAttackWindup = 0.25, kAttackRecovery = 1.0, kCastRecovery = 0.6;
// How long the dead stay listed: the death clips are 2.2 s (Operatives) and 1.3 s (Drones).
constexpr double kOperativeCorpse = 4.0, kUnitCorpse = 1.6;

Team TeamOf(const FString& Word) {
  return Word == TEXT("A") ? Team::A : Word == TEXT("B") ? Team::B : Team::Neutral;
}

EntityKind KindOf(const FString& Word) {
  if (Word == TEXT("operative")) return EntityKind::Operative;
  if (Word == TEXT("drone")) return EntityKind::Drone;
  if (Word == TEXT("projectile")) return EntityKind::Projectile;
  if (Word == TEXT("pickup")) return EntityKind::Pickup;
  if (Word == TEXT("sensor")) return EntityKind::Sensor;
  return EntityKind::Neutral;
}

AimShape ShapeOf(const FString& Word) {
  if (Word == TEXT("point")) return AimShape::Circle;
  if (Word == TEXT("enemy") || Word == TEXT("ally") || Word == TEXT("unit")) return AimShape::Target;
  if (Word == TEXT("line") || Word == TEXT("direction")) return AimShape::Line;
  if (Word == TEXT("cone")) return AimShape::Cone;
  return AimShape::Self;
}

float Num(const TArray<TSharedPtr<FJsonValue>>& Row, int32 Index) {
  return Row.IsValidIndex(Index) ? static_cast<float>(Row[Index]->AsNumber()) : 0.f;
}
FString Str(const TArray<TSharedPtr<FJsonValue>>& Row, int32 Index) {
  return Row.IsValidIndex(Index) ? Row[Index]->AsString() : FString();
}
}  // namespace

Text FCyberlaneStreamClient::Intern(const FString& Value) {
  const FTCHARToUTF8 Utf8(*Value);
  return *Names.emplace(Utf8.Get(), Utf8.Length()).first;
}

std::unique_ptr<FCyberlaneStreamClient> FCyberlaneStreamClient::Load(const FString& File, FString& OutError) {
  TArray<FString> Lines;
  if (!FFileHelper::LoadFileToStringArray(Lines, *File)) {
    OutError = FString::Printf(TEXT("cannot read %s"), *File);
    return nullptr;
  }
  return Parse(Lines, OutError);
}

std::unique_ptr<FCyberlaneStreamClient> FCyberlaneStreamClient::Parse(const TArray<FString>& Lines, FString& OutError) {
  if (Lines.Num() < 2) {
    OutError = TEXT("a replay needs its header and one window");
    return nullptr;
  }
  auto Parse = [](const FString& Line) {
    TSharedPtr<FJsonObject> Object;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object);
    return Object;
  };
  const TSharedPtr<FJsonObject> Head = Parse(Lines[0]);
  if (!Head.IsValid() || !Head->HasField(TEXT("replay"))) {
    OutError = TEXT("not a replay file (Build/stream_to_replay.py writes one from an oracle stream)");
    return nullptr;
  }
  std::unique_ptr<FCyberlaneStreamClient> Client(new FCyberlaneStreamClient());
  Client->TickRate = Head->GetIntegerField(TEXT("tickRate"));
  Client->TeamSize = Head->GetIntegerField(TEXT("teamSize"));
  Client->SeatCount = Head->GetIntegerField(TEXT("seats"));
  Client->OwnSeat = Head->GetIntegerField(TEXT("seat"));
  Head->TryGetNumberField(TEXT("windowTicks"), Client->WindowTicks);
  int32 LongestUplink = 0;
  Client->OwnTeam = TeamOf(Head->GetStringField(TEXT("team")));
  Client->MapId = Client->Intern(Head->GetStringField(TEXT("map")));
  Client->Mode = Client->Intern(Head->GetStringField(TEXT("mode")));
  for (const TSharedPtr<FJsonValue>& Figure : Head->GetArrayField(TEXT("figures"))) Client->Figures.push_back(Client->Intern(Figure->AsString()));

  Client->Windows.Reserve(Lines.Num() - 1);
  for (int32 L = 1; L < Lines.Num(); ++L) {
    if (Lines[L].IsEmpty()) continue;
    const TSharedPtr<FJsonObject> Row = Parse(Lines[L]);
    if (!Row.IsValid()) continue;
    FWindow& W = Client->Windows.AddDefaulted_GetRef();
    W.Tick = Row->GetIntegerField(TEXT("t"));
    W.Self = Row->GetIntegerField(TEXT("self"));
    for (const TSharedPtr<FJsonValue>& Value : Row->GetArrayField(TEXT("u"))) {
      const TArray<TSharedPtr<FJsonValue>>& R = Value->AsArray();
      FUnit& U = W.Units.AddDefaulted_GetRef();
      U.Id = Num(R, 0);
      U.Kind = KindOf(Str(R, 1));
      U.Subtype = Client->Intern(Str(R, 2));
      U.Team = TeamOf(Str(R, 3));
      U.Seat = Num(R, 4);
      U.X = Num(R, 5); U.Y = Num(R, 6); U.Radius = Num(R, 7);
      U.Integrity = Num(R, 8); U.MaxIntegrity = Num(R, 9); U.Shield = Num(R, 10);
      U.Target = Num(R, 11);
      U.CastProgram = Client->Intern(Str(R, 12));
      U.bChannel = Str(R, 13) == TEXT("channel");
      U.Lane = Client->Intern(Str(R, 14));
      if (R.IsValidIndex(15)) U.CastLeft = Num(R, 15);
      if (U.bChannel && U.CastProgram == Text("uplink")) LongestUplink = FMath::Max(LongestUplink, U.CastLeft);
    }
    W.Units.Sort([](const FUnit& A, const FUnit& B) { return A.Id < B.Id; });
    for (const TSharedPtr<FJsonValue>& Value : Row->GetArrayField(TEXT("s"))) {
      const TArray<TSharedPtr<FJsonValue>>& R = Value->AsArray();
      FStructure& S = W.Structures.AddDefaulted_GetRef();
      S.Id = Num(R, 0);
      S.MapId = Client->Intern(Str(R, 1));
      S.Kind = Client->Intern(Str(R, 2));
      S.Team = TeamOf(Str(R, 3));
      S.Lane = Client->Intern(Str(R, 4));
      S.X = Num(R, 5); S.Y = Num(R, 6); S.Radius = Num(R, 7); S.AttackRange = Num(R, 8);
      const FString Status = Str(R, 9);
      S.Status = Status == TEXT("up") ? StructureStatus::Up : Status == TEXT("down") ? StructureStatus::Down : StructureStatus::Destroyed;
      S.bVisible = Num(R, 10) > 0.5f;
      S.Integrity = Num(R, 11); S.MaxIntegrity = Num(R, 12);
      S.Target = Num(R, 13);
    }
    for (const TSharedPtr<FJsonValue>& Value : Row->GetArrayField(TEXT("e"))) {
      const TArray<TSharedPtr<FJsonValue>>& R = Value->AsArray();
      const FString Type = Str(R, 0);
      FBeat Beat;
      if (Type == TEXT("attack")) Beat.Type = EBeat::Attack;
      else if (Type == TEXT("cast")) Beat.Type = EBeat::Cast;
      else if (Type == TEXT("death")) Beat.Type = EBeat::Death;
      else if (Type == TEXT("respawn")) Beat.Type = EBeat::Respawn;
      else if (Type == TEXT("damage")) Beat.Type = EBeat::Damage;
      else continue;
      Beat.Tick = Num(R, 1); Beat.A = Num(R, 2); Beat.B = Num(R, 3);
      Beat.X = Num(R, 4); Beat.Y = Num(R, 5);
      Beat.Program = Client->Intern(Str(R, 6));
      Beat.Windup = Num(R, 7);
      Beat.Amount = Num(R, 7);
      Beat.Shape = ShapeOf(Str(R, 8));
      W.Beats.Add(Beat);
    }
    for (const TSharedPtr<FJsonValue>& Value : Row->GetArrayField(TEXT("p"))) {
      const TArray<TSharedPtr<FJsonValue>>& R = Value->AsArray();
      W.Seats.Add(FSeatState{static_cast<int32>(Num(R, 0)), static_cast<int32>(Num(R, 1)), Num(R, 2) > 0.5f});
    }
  }
  if (!Client->Windows.Num()) {
    OutError = TEXT("the replay holds no window");
    return nullptr;
  }
  // The first window of a channel is one window into it.
  if (LongestUplink > 0) Client->UplinkTicks = LongestUplink + Client->WindowTicks;
  Client->Seek(0.0);
  return Client;
}

double FCyberlaneStreamClient::Duration() const {
  return Windows.Num() ? static_cast<double>(Windows.Last().Tick) / TickRate : 0.0;
}

bool FCyberlaneStreamClient::SelfPosition(FVector2D& OutMap) const {
  OutMap = OwnAt;
  return bOwnListed;
}

const FCyberlaneStreamClient::FUnit* FCyberlaneStreamClient::Find(const FWindow& Window, int32 Id) const {
  const int32 Index = Algo::LowerBoundBy(Window.Units, Id, &FUnit::Id);
  return Window.Units.IsValidIndex(Index) && Window.Units[Index].Id == Id ? &Window.Units[Index] : nullptr;
}

void FCyberlaneStreamClient::Seek(double MatchSeconds) {
  Clock = FMath::Clamp(MatchSeconds, 0.0, Duration());
  Tracks.Reset();
  StructureTracks.Reset();
  Due.Reset();
  Ahead.clear();
  Released.Reset();
  StatusBefore.Reset();
  Uplinks.Reset();
  bSought = true;
  // Beats of the last three seconds still shape what is seen (a death, an attack in its recovery).
  const int32 From = static_cast<int32>(Clock * TickRate) - 3 * TickRate;
  BeatCursor = 0;
  while (BeatCursor < Windows.Num() && Windows[BeatCursor].Tick < From) ++BeatCursor;
  // What stood in those seconds is remembered where it was last seen, so that the fallen lie where they fell.
  for (int32 I = BeatCursor; I < Windows.Num() && Windows[I].Tick <= Clock * TickRate; ++I) {
    for (const FUnit& U : Windows[I].Units) {
      FTrack& Track = Tracks.FindOrAdd(U.Id);
      Track.Last = U;
      Track.SeenSince = Clock - 1.0;
      Track.Facing = cl::view::Vec2{U.Team == cl::view::Team::B ? -1.f : 1.f, 0.f};
    }
  }
  Build(0.0);
}

const Frame& FCyberlaneStreamClient::advance(double Seconds) {
  Clock = FMath::Min(Clock + Seconds, Duration());
  Build(Seconds);
  return Out;
}

void FCyberlaneStreamClient::TakeBeats(const FWindow& Window) {
  for (const FBeat& Beat : Window.Beats) {
    const double At = static_cast<double>(Beat.Tick) / TickRate;
    if (Beat.Type == EBeat::Damage) {
      if (At >= Clock - 0.05) Due.Add(Beat);
      continue;
    }
    const FStructure* Tower = Window.Structures.FindByPredicate([&](const FStructure& S) { return S.Id == Beat.A; });
    const bool bTower = Tower && Beat.Type == EBeat::Attack && !Find(Window, Beat.A);
    FTrack& Track = bTower ? StructureTracks.FindOrAdd(Beat.A) : Tracks.FindOrAdd(Beat.A);
    switch (Beat.Type) {
      case EBeat::Attack: {
        const FUnit* From = Find(Window, Beat.A);
        const FUnit* To = Find(Window, Beat.B);
        const FStructure* ToTower = To ? nullptr : Window.Structures.FindByPredicate([&](const FStructure& S) { return S.Id == Beat.B; });
        const float Fx = bTower ? Tower->X : From ? From->X : 0.f, Fy = bTower ? Tower->Y : From ? From->Y : 0.f;
        Action A;
        A.kind = ActionKind::Attack;
        A.serial = ++Track.Serial;
        A.releaseAt = At;
        A.startedAt = At - kAttackWindup;
        A.endsAt = At + kAttackRecovery;
        if (To || ToTower) {
          const float Tx = To ? To->X : ToTower->X, Ty = To ? To->Y : ToTower->Y;
          A.target = Beat.B;
          A.aim = Vec2{Tx, Ty};
          A.reach = FMath::Max(0.f, FMath::Sqrt(FMath::Square(Tx - Fx) + FMath::Square(Ty - Fy)) - (From ? From->Radius : 0.f) - (To ? To->Radius : ToTower->Radius));
        } else {
          A.reach = 99.f;
        }
        const int32 Kind = (To || ToTower) && A.reach <= 1.2f ? 1 : 0;
        Track.Combo[Kind] = At - Track.LastAttack[Kind] < 1.85 ? Track.Combo[Kind] + 1 : 0;
        Track.LastAttack[Kind] = At;
        A.combo = Track.Combo[Kind];
        Track.Pending.Add(A);
        // Who released at whom, for the shots that appear next (their rows do not name a shooter).
        Released.RemoveAll([this](const FReleased& R) { return Clock - R.At > 2.0; });
        Released.Add({Beat.A, Beat.B, At, Fx, Fy});
        // The release as the view's beat (the effects' muzzle flashes and releases hang on it).
        if (At >= Clock - 0.05) {
          AttackRelease Release;
          Release.attacker = Beat.A;
          Release.target = To || ToTower ? Beat.B : kNoEntity;
          Release.from = Vec2{Fx, Fy};
          Release.to = A.aim;
          Release.impactAt = At;
          Release.melee = Kind == 1;
          Release.combo = A.combo;
          Ahead.push_back(Event{At, Beat.Tick, Release});
        }
        break;
      }
      case EBeat::Cast: {
        if (Beat.Program == Text("uplink")) break;  // the channel itself is read from the unit's casting state
        Action A;
        A.kind = ActionKind::Cast;
        A.serial = ++Track.Serial;
        A.startedAt = At;
        A.releaseAt = At + static_cast<double>(Beat.Windup) / TickRate;
        A.endsAt = A.releaseAt + kCastRecovery;
        A.program = Beat.Program;
        A.shape = Beat.Shape;
        A.target = Beat.B;
        const FUnit* To = Find(Window, Beat.B);
        A.aim = To ? Vec2{To->X, To->Y} : Vec2{Beat.X, Beat.Y};
        if (A.shape == AimShape::Self) A.aim = Vec2{};
        Track.Pending.Add(A);
        if (const FUnit* Caster = Find(Window, Beat.A); Caster && At >= Clock - 0.05) {
          CastStart Cast;
          Cast.caster = Beat.A;
          Cast.program = Beat.Program;
          Cast.shape = Beat.Shape;
          Cast.target = Beat.B;
          Cast.from = Vec2{Caster->X, Caster->Y};
          Cast.to = A.shape == AimShape::Self ? Cast.from : A.aim;
          Cast.releaseAt = A.releaseAt;
          Ahead.push_back(Event{At, Beat.Tick, Cast});
        }
        break;
      }
      case EBeat::Death:
        Track.DeathAt = At;
        ++Track.Serial;
        // Where it stood: this window's row, else what was last seen of it.
        if (const FUnit* Fallen = Find(Window, Beat.A) ? Find(Window, Beat.A) : Track.Last.Id >= 0 ? &Track.Last : nullptr; Fallen && At >= Clock - 0.05) {
          Death Fall;
          Fall.entity = Beat.A;
          Fall.kind = Fallen->Kind;
          Fall.subtype = Fallen->Subtype;
          Fall.relation = Fallen->Team == OwnTeam ? Relation::Ally : Fallen->Team == Team::Neutral ? Relation::Neutral : Relation::Enemy;
          Fall.pos = Vec2{Fallen->X, Fallen->Y};
          Ahead.push_back(Event{At, Beat.Tick, Fall});
        }
        break;
      case EBeat::Respawn:
        Track.DeathAt = -1.0;
        Track.SpawnAt = At;
        ++Track.Serial;
        if (const FUnit* Back = Find(Window, Beat.A); Back && At >= Clock - 0.05) Ahead.push_back(Event{At, Beat.Tick, Respawn{Beat.A, Vec2{Back->X, Back->Y}}});
        break;
      case EBeat::Damage:
        break;
    }
  }
}

void FCyberlaneStreamClient::Build(double DeltaSeconds) {
  const double TickNow = Clock * TickRate;
  // The window the clock stands in and the next one.
  int32 Index = Algo::UpperBoundBy(Windows, static_cast<int32>(FMath::FloorToDouble(TickNow)), &FWindow::Tick) - 1;
  Index = FMath::Clamp(Index, 0, Windows.Num() - 1);
  const FWindow& W = Windows[Index];
  const FWindow* Next = Index + 1 < Windows.Num() ? &Windows[Index + 1] : nullptr;
  const double Span = Next ? static_cast<double>(Next->Tick - W.Tick) / TickRate : 0.1;
  const float Alpha = Next ? FMath::Clamp(static_cast<float>((TickNow - W.Tick) / FMath::Max(1, Next->Tick - W.Tick)), 0.f, 1.f) : 0.f;
  while (BeatCursor < Windows.Num() && Windows[BeatCursor].Tick <= TickNow + kLookAheadTicks) TakeBeats(Windows[BeatCursor++]);
  const float Ease = FMath::Min(1.f, static_cast<float>(DeltaSeconds) * 10.f);
  // What was taken ahead becomes the body's action at its beat (an attack's release, a cast's start), the last beat
  // winning, as the browser client took them. An attack shows its wind-up before its beat, but that does not
  // interrupt a cast before its marker + 0.14 s (Figures.md 4.3); it stays queued until its release.
  const auto Promote = [this](TMap<int32, FTrack>& Of) {
    const auto Beat = [](const Action& A) { return A.kind == ActionKind::Attack ? A.releaseAt : A.startedAt; };
    for (auto& Pair : Of) {
      FTrack& Track = Pair.Value;
      Track.Pending.StableSort([&Beat](const Action& A, const Action& B) { return Beat(A) < Beat(B); });
      while (Track.Pending.Num() && Clock >= Beat(Track.Pending[0])) {
        Track.Action = Track.Pending[0];
        Track.Pending.RemoveAt(0);
      }
      if (!Track.Pending.Num()) continue;
      const Action& Next = Track.Pending[0];
      const bool bCastHolds = Track.Action.kind == ActionKind::Cast && Clock < Track.Action.releaseAt + 0.14;
      if (Next.kind == ActionKind::Attack && Clock >= Next.startedAt && !bCastHolds) Track.Action = Next;
    }
  };
  Promote(Tracks);
  Promote(StructureTracks);

  Entities.clear();
  Events.clear();
  const FVector2D OwnBefore = OwnAt;
  const bool bOwnBefore = bOwnListed && !bSought;
  bOwnListed = false;
  for (auto& Pair : Tracks) Pair.Value.bSeen = false;
  for (const FUnit& U : W.Units) {
    FTrack& Track = Tracks.FindOrAdd(U.Id);
    const bool bFirst = Track.Last.Id < 0 || bSought;
    Track.bSeen = true;
    if (bFirst) Track.SeenSince = bSought || Clock < 1.0 ? Clock - 1.0 : Clock;
    const FUnit* Later = Next ? Find(*Next, U.Id) : nullptr;
    float X = U.X, Y = U.Y, Vx = 0.f, Vy = 0.f;
    if (Later) {
      const float Dx = Later->X - U.X, Dy = Later->Y - U.Y;
      if (Dx * Dx + Dy * Dy < 64.f) {  // a jump of 8 m and more is a relocation, not a walk
        X += Dx * Alpha; Y += Dy * Alpha;
        Vx = Dx / Span; Vy = Dy / Span;
      }
    }
    const float Speed = FMath::Sqrt(Vx * Vx + Vy * Vy);
    Track.Speed = bFirst || DeltaSeconds <= 0.0 ? Speed : Track.Speed + (Speed - Track.Speed) * Ease;
    Track.Travel = Speed > 0.05f ? Vec2{Vx / Speed, Vy / Speed} : Vec2{};
    // A body seen alive again after its death has respawned.
    if (Track.DeathAt >= 0.0 && Clock > Track.DeathAt + 0.5 && U.Integrity > 0.f) {
      Track.DeathAt = -1.0;
      if (Track.SpawnAt < 0.0 || Clock - Track.SpawnAt > 3.0) Track.SpawnAt = Clock;
      ++Track.Serial;
    }
    Track.Last = U;
    Track.Last.X = X; Track.Last.Y = Y;

    Entity E;
    E.id = U.Id;
    E.kind = U.Kind;
    E.subtype = U.Kind == EntityKind::Operative && U.Seat >= 0 && U.Seat < static_cast<int32>(Figures.size()) ? Figures[U.Seat] : U.Subtype;
    E.team = U.Team;
    E.relation = U.Id == W.Self ? Relation::Self : U.Team == OwnTeam ? Relation::Ally : U.Team == Team::Neutral ? Relation::Neutral : Relation::Enemy;
    E.seat = U.Seat;
    E.lane = U.Lane;
    E.pos = Vec2{X, Y};
    E.radius = U.Radius;
    E.integrity = U.Integrity; E.maxIntegrity = U.MaxIntegrity; E.shield = U.Shield;
    E.targetId = U.Target;
    if (U.Kind == EntityKind::Projectile) {
      // The replay's rows do not name a shot's shooter: it is the unit whose release at this target, among the last
      // moments' releases, left nearest to where the shot is first seen.
      if (!Track.bShooterSought) {
        Track.bShooterSought = true;
        float Nearest = 36.f;  // squared metres: a shot is first seen within a few metres of its muzzle
        for (const FReleased& R : Released) {
          if (R.Target != U.Target || Clock - R.At > 0.6 || R.At > Clock + 0.1) continue;
          const float Away = FMath::Square(R.X - X) + FMath::Square(R.Y - Y);
          if (Away < Nearest) {
            Nearest = Away;
            Track.Shooter = R.Attacker;
          }
        }
      }
      E.sourceId = Track.Shooter;
    }
    E.travel = Track.Travel;
    E.speed = Track.Speed;
    E.presence = FMath::Clamp(static_cast<float>((Clock - Track.SeenSince) / 0.2), 0.f, 1.f);
    // What it does: the dead, a channel, an action from a beat while it lasts, else walking or standing.
    const bool bDead = Track.DeathAt >= 0.0 && Clock >= Track.DeathAt;
    if (bDead) {
      E.action.kind = ActionKind::Dead;
      E.action.endsAt = Track.DeathAt + (U.Kind == EntityKind::Operative ? kOperativeCorpse : kUnitCorpse);
      E.action.startedAt = Track.DeathAt;
      E.action.serial = Track.Serial;
    } else if (U.bChannel) {
      E.action.kind = U.CastProgram == Text("uplink") ? ActionKind::Uplink : ActionKind::Channel;
      E.action.program = U.CastProgram;
    } else if (Track.Action.kind != ActionKind::Idle && Clock >= Track.Action.startedAt && Clock < Track.Action.endsAt) {
      E.action = Track.Action;
    } else if (Track.SpawnAt >= 0.0 && Clock - Track.SpawnAt < 1.8) {
      E.action.kind = ActionKind::Spawn;
      E.action.startedAt = Track.SpawnAt;
      E.action.serial = Track.Serial;
    } else {
      E.action.kind = Track.Speed > 0.35f ? ActionKind::Move : ActionKind::Idle;
    }
    // Where it faces: at what it aims while it acts, else where it walks.
    const bool bAims = (E.action.kind == ActionKind::Attack || E.action.kind == ActionKind::Cast) && (E.action.aim.x != 0.f || E.action.aim.y != 0.f);
    if (bAims) {
      const float Ax = E.action.aim.x - X, Ay = E.action.aim.y - Y, Len = FMath::Sqrt(Ax * Ax + Ay * Ay);
      if (Len > 0.05f) Track.Facing = Vec2{Ax / Len, Ay / Len};
    } else if (Speed > 0.3f) {
      Track.Facing = Track.Travel;
    } else if (bFirst) {
      Track.Facing = Vec2{U.Team == Team::B ? -1.f : 1.f, 0.f};
    }
    E.facing = Track.Facing;
    if (U.Kind == EntityKind::Operative || U.Kind == EntityKind::Drone || U.Kind == EntityKind::Neutral) {
      E.ring.shown = true;
      E.ring.radius = FMath::Max(0.4f, U.Radius * 1.25f);
    }
    if (U.Id == W.Self) {
      OwnAt = FVector2D(X, Y);
      bOwnListed = true;
    }
    if (U.Kind == EntityKind::Operative) {
      // The Uplink's channel: how far it is, and its beats (StreamUplinks.h). It ends for the eye with the first
      // window after its last tick, where the body is seen in its base: the departure is timed to that window.
      // A file without the ticks left runs the channel from where it is first seen.
      const bool bUplink = E.action.kind == ActionKind::Uplink;
      const double Total = static_cast<double>(UplinkTicks) / TickRate;
      const double Left = !bUplink ? 0.0
                        : U.CastLeft >= 0 ? static_cast<double>(W.Tick + (U.CastLeft / WindowTicks + 1) * WindowTicks) / TickRate - Clock
                        : Total - (Clock - Track.UplinkSince);
      if (!bUplink) Track.UplinkSince = Clock;
      if (Uplinks.Sample(Clock, E, bUplink, Left, Total, Events)) ++Track.Serial;
      if (bUplink) E.action.serial = Track.Serial;
    }
    Entities.push_back(E);
  }
  // The dead stay listed where they fell while their clip plays; everything else that left the view is forgotten.
  for (auto It = Tracks.CreateIterator(); It; ++It) {
    FTrack& Track = It.Value();
    if (Track.bSeen) continue;
    const bool bBody = Track.Last.Id >= 0 && (Track.Last.Kind == EntityKind::Operative || Track.Last.Kind == EntityKind::Drone || Track.Last.Kind == EntityKind::Neutral);
    const double Lies = Track.Last.Kind == EntityKind::Operative ? kOperativeCorpse : kUnitCorpse;
    if (bBody && Track.DeathAt >= 0.0 && Clock >= Track.DeathAt && Clock < Track.DeathAt + Lies) {
      const FUnit& U = Track.Last;
      Entity E;
      E.id = U.Id;
      E.kind = U.Kind;
      E.subtype = U.Kind == EntityKind::Operative && U.Seat >= 0 && U.Seat < static_cast<int32>(Figures.size()) ? Figures[U.Seat] : U.Subtype;
      E.team = U.Team;
      E.relation = U.Team == OwnTeam ? Relation::Ally : Relation::Enemy;
      E.seat = U.Seat;
      E.pos = Vec2{U.X, U.Y};
      E.facing = Track.Facing;
      E.radius = U.Radius;
      E.maxIntegrity = U.MaxIntegrity;
      E.action.kind = ActionKind::Dead;
      E.action.startedAt = Track.DeathAt;
      E.action.serial = Track.Serial;
      E.action.endsAt = Track.DeathAt + Lies;
      Entities.push_back(E);
    } else if (Track.Last.Id >= 0 && !(Track.DeathAt >= 0.0 && Clock < Track.DeathAt)) {
      // Operatives keep their track across a death (they come back under the same id); the rest goes.
      if (Track.Last.Kind != EntityKind::Operative) It.RemoveCurrent();
    }
  }
  std::sort(Entities.begin(), Entities.end(), [](const Entity& A, const Entity& B) { return A.id < B.id; });
  Uplinks.Finish(Clock, [this](EntityId Id) { const FTrack* Track = Tracks.Find(Id); return Track && Track->DeathAt >= 0.0 && Clock >= Track->DeathAt; }, Events);

  // Beats of this frame: the hits whose time has come, and the own Operative's jump (the camera glides after it).
  for (int32 I = Due.Num() - 1; I >= 0; --I) {
    const double At = static_cast<double>(Due[I].Tick) / TickRate;
    if (At > Clock) continue;
    Damage Hit;
    Hit.target = Due[I].A;
    Hit.attacker = Due[I].B;
    Hit.amount = Due[I].Amount;
    Hit.program = Due[I].Program;
    Hit.sourceKind = Due[I].Program.empty() ? SourceKind::BasicAttack : SourceKind::Program;
    if (const FTrack* Target = Tracks.Find(Hit.target)) {
      Hit.pos = Vec2{Target->Last.X, Target->Last.Y};
      Hit.heavy = Target->Last.MaxIntegrity > 0.f && Hit.amount >= 0.15f * Target->Last.MaxIntegrity;
      Hit.priority = Hit.target == W.Self ? Damage::Priority::Personal : Hit.attacker == W.Self ? Damage::Priority::Observed : Damage::Priority::Ambient;
    }
    Events.push_back(Event{At, Due[I].Tick, Hit});
    Due.RemoveAtSwap(I);
  }
  // The other beats taken ahead (releases, casts, deaths, respawns), each when the clock reaches it.
  for (size_t I = 0; I < Ahead.size();) {
    if (Ahead[I].at > Clock) {
      ++I;
      continue;
    }
    Events.push_back(Ahead[I]);
    Ahead.erase(Ahead.begin() + I);
  }
  // A structure whose state differs from the frame before: the view's StructureChanged.
  SeenChanging.Reset();
  for (const FStructure& S : W.Structures) {
    const FStateBefore* Before = StatusBefore.Find(S.Id);
    // A structure that falls is unseen from the window of its fall on; it was seen falling if it was seen before.
    if (Before && Before->Status != S.Status && (S.bVisible || Before->bVisible)) SeenChanging.Add(S.Id);
    if (Before && Before->Status != S.Status) {
      StructureChanged Change;
      Change.structure = S.Id;
      Change.kind = S.Kind;
      Change.relation = S.Team == OwnTeam ? Relation::Ally : Relation::Enemy;
      Change.pos = Vec2{S.X, S.Y};
      Change.change = S.Status == StructureStatus::Destroyed ? StructureChange::Destroyed : S.Status == StructureStatus::Down ? StructureChange::Down : StructureChange::Restored;
      Events.push_back(Event{Clock, W.Tick, Change});
    }
    StatusBefore.Add(S.Id, {S.Status, S.bVisible});
  }
  if (bOwnBefore && bOwnListed && FVector2D::Distance(OwnBefore, OwnAt) > 8.0 && DeltaSeconds > 0.0 && FVector2D::Distance(OwnBefore, OwnAt) > 65.0 * DeltaSeconds)
    Events.push_back(Event{Clock, -1, Relocation{Vec2{static_cast<float>(OwnBefore.X), static_cast<float>(OwnBefore.Y)}, Vec2{static_cast<float>(OwnAt.X), static_cast<float>(OwnAt.Y)}}});
  std::sort(Events.begin(), Events.end(), [](const Event& A, const Event& B) { return A.at < B.at; });
  bSought = false;

  Structures.clear();
  for (const FStructure& S : W.Structures) {
    Structure Row;
    Row.id = S.Id;
    Row.mapId = S.MapId;
    Row.team = S.Team;
    Row.relation = S.Team == OwnTeam ? Relation::Ally : Relation::Enemy;
    Row.kind = S.Kind;
    Row.lane = S.Lane;
    Row.pos = Vec2{S.X, S.Y};
    Row.radius = S.Radius;
    Row.attackRange = S.AttackRange;
    Row.status = S.Status;
    Row.visible = S.bVisible || SeenChanging.Contains(S.Id);
    Row.integrity = S.Integrity;
    Row.maxIntegrity = S.MaxIntegrity;
    Row.targetId = S.Target;
    if (const FTrack* Track = StructureTracks.Find(S.Id)) {
      if (Track->Action.kind == ActionKind::Attack && Clock >= Track->Action.startedAt && Clock < Track->Action.endsAt) {
        Row.action = Track->Action;
        const float Ax = Track->Action.aim.x - S.X, Ay = Track->Action.aim.y - S.Y, Len = FMath::Sqrt(Ax * Ax + Ay * Ay);
        if (Len > 0.05f) Row.aim = Vec2{Ax / Len, Ay / Len};
      }
    }
    Structures.push_back(Row);
  }

  Players.clear();
  for (const FSeatState& State : W.Seats) {
    Player P;
    P.seat = State.Seat;
    P.team = State.Seat < TeamSize ? Team::A : Team::B;
    P.relation = State.Seat == OwnSeat ? Relation::Self : P.team == OwnTeam ? Relation::Ally : Relation::Enemy;
    P.figure = State.Seat >= 0 && State.Seat < static_cast<int32>(Figures.size()) ? Figures[State.Seat] : Text();
    P.name = P.figure;
    P.bot = true;
    P.entity = State.Entity;
    Players.push_back(P);
    if (State.Seat == OwnSeat) Out.self.alive = State.bAlive;
  }

  Out.screen = Screen::Match;
  Out.now = Clock;
  Out.delta = DeltaSeconds;
  Out.tick = static_cast<Tick>(TickNow);
  Out.serverTick = Out.tick;
  Out.connected = false;
  Out.map.id = MapId;
  Out.map.mode = Mode;
  Out.map.width = MapWidth;
  Out.map.height = MapHeight;
  Out.map.viewerIsB = OwnTeam == Team::B;
  Out.self.entity = W.Self;
  Out.self.seat = OwnSeat;
  Out.self.team = OwnTeam;
  Out.players = Players;
  Out.entities = Entities;
  Out.structures = Structures;
  Out.events = Events;
}
