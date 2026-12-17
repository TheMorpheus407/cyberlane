// The whole map as pictures, for finding what is wrong in it and naming the object behind it (a trial's tool, never
// part of a played game; Build/mapshot/mapshot.sh). It does
// nothing unless the game is started with
//
//   -CyberlaneMapShot=<plan file>    written by Build/mapshot/plan.py, one command per line (below)
//   -CyberlaneMapShotOut=<directory> one still <name>.png per tile, frame.json (what the held frame lists) and
//                                    objects.json (every drawn object of the scene with its asset and its box)
//
//   play <mode> [<map>]              from the home screen into a match of this mode against bots (ChooseMode,
//                                    ChooseMap, QuickPlay), as the menu's Play does; a room on the way is started
//   hold <seconds>                   the match is held at its first frame at or after this match second (default 0):
//                                    the client is not advanced any more and that frame is drawn again without its
//                                    beats, so every tile shows the same moment; rain, steam and lights go on
//   warmup <seconds>                 real seconds between the hold and the first still (default 10)
//   settle <seconds>                 real seconds a tile rests before its still (default 2.5), longer while textures
//                                    stream (up to three times as long)
//   height <metres>                  height of the top-down camera (default 300)
//   top <name> <x0> <y0> <x1> <y1>   straight down without perspective, north up, east right: the map rectangle
//                                    fills the picture (its aspect must be the picture's)
//   match <name> <x> <y> [<distance>]  the match camera (pitch 52 degrees, vertical field 35) over this focus at this
//                                    distance (default 24), not clamped to the map as the player's camera is
//   look rain on|off                 the rain's streaks for the tiles that follow (default on)
//   look volumetric on|off           the volumetric fog for the tiles that follow (default on)
//   look exec <console command>      a console command run when the next tile begins (ShowFlag.Specular 0, ...)
//
// The top-down tiles leave the vignette out (a screen effect that would print a dark frame around every tile of the
// stitched map); the match tiles are the player's picture as it is. Stills never carry the interface.
#include "Trials/MapShot.h"

#include "Camera/CameraComponent.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ContentStreaming.h"
#include "CoreMinimal.h"
#include "CyberlaneCameraRig.h"
#include "CyberlaneCoords.h"
#include "CyberlaneMatchSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneMapShot, Log, All);

namespace {
struct FMapTile {
  FString Name;
  bool bTop = false;
  double X0 = 0, Y0 = 0, X1 = 0, Y1 = 0;  // top: the map rectangle of the picture
  double Fx = 0, Fy = 0, Distance = CyberlaneCamera::ZoomDefault;  // match: the focus and the distance
  bool bRain = true, bVolumetric = true;  // the plan's `look` when the tile was read
  TArray<FString> Exec;                   // console commands run when the tile begins
};

FString Quoted(const FString& Text) {
  FString Out = Text.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\""));
  return TEXT("\"") + Out + TEXT("\"");
}

FString QuotedView(cl::view::Text Text) { return Quoted(FString(UTF8_TO_TCHAR(std::string(Text).c_str()))); }

FString PathOf(const UObject* Asset) { return Asset ? Asset->GetPathName() : FString(); }

/** A box in map space (x east, y south, height up; metres) as six numbers, or null when it covers the whole world. */
FString BoxText(const FBox& Box) {
  if (!Box.IsValid || Box.GetExtent().GetMax() > 200000.0) return TEXT("null");
  return FString::Printf(TEXT("[%.3f,%.3f,%.3f,%.3f,%.3f,%.3f]"), Box.Min.X / 100.0, Box.Min.Y / 100.0, Box.Min.Z / 100.0, Box.Max.X / 100.0,
                         Box.Max.Y / 100.0, Box.Max.Z / 100.0);
}

FString PlaceText(const FTransform& T) {
  const FVector P = T.GetLocation();
  const FVector S = T.GetScale3D();
  // Map yaw as the layout gives it: degrees, a model's front towards map (sin yaw, cos yaw) (CyberlaneCoords::YawToRotator).
  return FString::Printf(TEXT("\"x\":%.3f,\"y\":%.3f,\"h\":%.3f,\"yaw\":%.1f,\"scale\":[%.3f,%.3f,%.3f]"), P.X / 100.0, P.Y / 100.0, P.Z / 100.0,
                         -T.Rotator().Yaw, S.X, S.Y, S.Z);
}

struct FMapShot {
  FString Out, Mode, Map;
  double HoldAt = 0, Warmup = 10, Settle = 2.5, Height = 300;
  TArray<FMapTile> Tiles;
  bool bLookRain = true, bLookVolumetric = true;   // while the plan is read
  TArray<FString> PendingExec;                     // `look exec` lines waiting for the next tile
  int32 ExecDone = -1;                             // the tile whose commands ran last
  int32 AppliedRain = -1, AppliedVolumetric = -1;  // what the world shows now (-1: not touched yet)

  enum class EPhase { Flow, Warmup, Tiles, Leaving };
  EPhase Phase = EPhase::Flow;
  double Clock = 0, PhaseAt = 0, HomeSince = -1, RoomSince = -1, LastAsk = -1e9;
  int32 Asks = 0;
  bool bHolding = false;
  cl::view::Frame HeldFrame;
  int32 Index = 0, FramesAtTile = 0, FramesAfter = 0;
  double AtTile = 0, FrameSum = 0, AskedAt = -1;
  FString Pending;

  void Say(const FString& Line) const { UE_LOG(LogCyberlaneMapShot, Display, TEXT("CYBERLANE mapshot: %s"), *Line); }

  void Fail(const FString& Why) {
    UE_LOG(LogCyberlaneMapShot, Error, TEXT("CYBERLANE mapshot: %s"), *Why);
    FPlatformMisc::RequestExitWithStatus(false, 4);
    Phase = EPhase::Leaving;
    PhaseAt = 1e18;
  }

  bool Load(const FString& File) {
    TArray<FString> Lines;
    if (!FFileHelper::LoadFileToStringArray(Lines, *File)) return false;
    for (const FString& Line : Lines) {
      TArray<FString> P;
      Line.TrimStartAndEnd().ParseIntoArrayWS(P);
      if (P.Num() == 0 || P[0].StartsWith(TEXT("#"))) continue;
      const auto D = [&P](int32 I, double Default) { return P.IsValidIndex(I) ? FCString::Atod(*P[I]) : Default; };
      if (P[0] == TEXT("play") && P.Num() >= 2) { Mode = P[1]; Map = P.Num() > 2 ? P[2] : FString(); }
      else if (P[0] == TEXT("hold")) HoldAt = D(1, 0);
      else if (P[0] == TEXT("warmup")) Warmup = D(1, 10);
      else if (P[0] == TEXT("settle")) Settle = D(1, 2.5);
      else if (P[0] == TEXT("height")) Height = D(1, 300);
      else if (P[0] == TEXT("look") && P.Num() >= 3 && P[1] == TEXT("rain")) bLookRain = P[2] != TEXT("off");
      else if (P[0] == TEXT("look") && P.Num() >= 3 && P[1] == TEXT("volumetric")) bLookVolumetric = P[2] != TEXT("off");
      else if (P[0] == TEXT("look") && P.Num() >= 3 && P[1] == TEXT("exec")) {
        FString Command = Line.TrimStartAndEnd();
        Command.RightChopInline(Command.Find(TEXT("exec")) + 4);
        PendingExec.Add(Command.TrimStartAndEnd());
      }
      else if (P[0] == TEXT("top") && P.Num() >= 6) {
        FMapTile T;
        T.Name = P[1]; T.bTop = true;
        T.X0 = D(2, 0); T.Y0 = D(3, 0); T.X1 = D(4, 0); T.Y1 = D(5, 0);
        T.bRain = bLookRain; T.bVolumetric = bLookVolumetric;
        T.Exec = MoveTemp(PendingExec);
        PendingExec.Reset();
        Tiles.Add(T);
      } else if (P[0] == TEXT("match") && P.Num() >= 4) {
        FMapTile T;
        T.Name = P[1];
        T.Fx = D(2, 0); T.Fy = D(3, 0); T.Distance = D(4, CyberlaneCamera::ZoomDefault);
        T.bRain = bLookRain; T.bVolumetric = bLookVolumetric;
        T.Exec = MoveTemp(PendingExec);
        PendingExec.Reset();
        Tiles.Add(T);
      } else {
        UE_LOG(LogCyberlaneMapShot, Warning, TEXT("CYBERLANE mapshot: line not understood: %s"), *Line);
      }
    }
    return Tiles.Num() > 0;
  }

  // ---- The way into a match: the menu's Play with the plan's mode and map, a room on the way started.
  void Flow(UCyberlaneMatchSubsystem& Match, const cl::view::Frame& Frame) {
    using cl::view::Screen;
    HomeSince = Frame.screen == Screen::Home ? (HomeSince < 0 ? Clock : HomeSince) : -1;
    RoomSince = Frame.screen == Screen::Room ? (RoomSince < 0 ? Clock : RoomSince) : -1;
    if (HomeSince >= 0 && Clock - HomeSince > 2.0 && Clock - LastAsk > 25.0) {
      if (++Asks > 4) { Fail(TEXT("the home screen did not start a match after four tries")); return; }
      if (!Mode.IsEmpty()) Match.Send(cl::view::ChooseMode{TCHAR_TO_UTF8(*Mode)});
      if (!Map.IsEmpty()) Match.Send(cl::view::ChooseMap{TCHAR_TO_UTF8(*Map)});
      Match.Send(cl::view::QuickPlay{});
      LastAsk = Clock;
      Say(FString::Printf(TEXT("play %s %s (try %d)"), *Mode, *Map, Asks));
    }
    if (RoomSince >= 0 && Clock - RoomSince > 3.0 && Frame.room.canStart && Clock - LastAsk > 10.0) {
      Match.Send(cl::view::RoomStart{});
      LastAsk = Clock;
      Say(TEXT("room started"));
    }
    if (Clock > 420.0) { Fail(TEXT("no match within seven minutes")); return; }
    if (Frame.screen != Screen::Match || !Match.IsWorldBuilt() || Frame.now < HoldAt) return;
    HeldFrame = Frame;
    HeldFrame.events = {};
    bHolding = true;
    Say(FString::Printf(TEXT("held at match second %.2f (tick %lld) on %s, %d entities, %d structures, %d camps"), Frame.now,
                        static_cast<long long>(Frame.tick), *QuotedView(Frame.map.id), static_cast<int32>(Frame.entities.size()),
                        static_cast<int32>(Frame.structures.size()), static_cast<int32>(Frame.camps.size())));
    WriteFrame(Frame);
    Phase = EPhase::Warmup;
    PhaseAt = Clock;
  }

  // ---- What the held frame lists: the bodies, structures and camps the player's team knows of at that moment.
  void WriteFrame(const cl::view::Frame& F) const {
    static const TCHAR* Kinds[] = {TEXT("operative"), TEXT("drone"), TEXT("neutral"), TEXT("projectile"), TEXT("pickup"), TEXT("sensor")};
    static const TCHAR* Teams[] = {TEXT("A"), TEXT("B"), TEXT("neutral")};
    static const TCHAR* States[] = {TEXT("unknown"), TEXT("up"), TEXT("cleared")};
    static const TCHAR* Status[] = {TEXT("up"), TEXT("down"), TEXT("destroyed")};
    TArray<FString> Parts;
    for (const cl::view::Entity& E : F.entities)
      Parts.Add(FString::Printf(TEXT("{\"id\":%lld,\"kind\":\"%s\",\"subtype\":%s,\"team\":\"%s\",\"x\":%.3f,\"y\":%.3f,\"facing\":[%.3f,%.3f],\"radius\":%.2f}"),
                                static_cast<long long>(E.id), Kinds[FMath::Min<int32>(static_cast<int32>(E.kind), 5)], *QuotedView(E.subtype),
                                Teams[FMath::Min<int32>(static_cast<int32>(E.team), 2)], E.pos.x, E.pos.y, E.facing.x, E.facing.y, E.radius));
    const FString Entities = FString::Join(Parts, TEXT(",\n  "));
    Parts.Reset();
    for (const cl::view::Structure& S : F.structures)
      Parts.Add(FString::Printf(TEXT("{\"id\":%lld,\"mapId\":%s,\"kind\":%s,\"lane\":%s,\"team\":\"%s\",\"x\":%.3f,\"y\":%.3f,\"radius\":%.2f,\"status\":\"%s\"}"),
                                static_cast<long long>(S.id), *QuotedView(S.mapId), *QuotedView(S.kind), *QuotedView(S.lane),
                                Teams[FMath::Min<int32>(static_cast<int32>(S.team), 2)], S.pos.x, S.pos.y, S.radius,
                                Status[FMath::Min<int32>(static_cast<int32>(S.status), 2)]));
    const FString Structures = FString::Join(Parts, TEXT(",\n  "));
    Parts.Reset();
    for (const cl::view::Camp& C : F.camps)
      Parts.Add(FString::Printf(TEXT("{\"id\":%s,\"type\":%s,\"buff\":%s,\"x\":%.3f,\"y\":%.3f,\"state\":\"%s\"}"), *QuotedView(C.id), *QuotedView(C.type),
                                *QuotedView(C.buff), C.pos.x, C.pos.y, States[FMath::Min<int32>(static_cast<int32>(C.state), 2)]));
    const FString Camps = FString::Join(Parts, TEXT(",\n  "));
    Parts.Reset();
    for (const cl::view::Player& P : F.players)
      Parts.Add(FString::Printf(TEXT("{\"seat\":%d,\"team\":\"%s\",\"figure\":%s,\"bot\":%s,\"entity\":%lld}"), static_cast<int32>(P.seat),
                                Teams[FMath::Min<int32>(static_cast<int32>(P.team), 2)], *QuotedView(P.figure), P.bot ? TEXT("true") : TEXT("false"),
                                static_cast<long long>(P.entity)));
    const FString Players = FString::Join(Parts, TEXT(",\n  "));
    const FString Text = FString::Printf(
        TEXT("{\"map\":%s,\"mode\":%s,\"width\":%.2f,\"height\":%.2f,\"now\":%.3f,\"tick\":%lld,\"selfEntity\":%lld,\n \"players\":[\n  %s],\n \"entities\":[\n  %s],\n \"structures\":[\n  %s],\n \"camps\":[\n  %s]}\n"),
        *QuotedView(F.map.id), *QuotedView(F.map.mode), F.map.width, F.map.height, F.now, static_cast<long long>(F.tick), static_cast<long long>(F.self.entity),
        *Players, *Entities, *Structures, *Camps);
    FFileHelper::SaveStringToFile(Text, *(Out / TEXT("frame.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
  }

  // ---- Every drawn object of the scene: asset, actor, place and box, so that a picture's fault names its object.
  void WriteObjects(UWorld& World) const {
    TArray<FString> Lines;
    int32 Instances = 0;
    const auto Head = [](const TCHAR* Kind, const AActor& Actor, const UActorComponent& C) {
      return FString::Printf(TEXT("{\"kind\":\"%s\",\"actor\":%s,\"actorClass\":%s,\"component\":%s,\"class\":%s"), Kind, *Quoted(Actor.GetName()),
                             *Quoted(Actor.GetClass()->GetName()), *Quoted(C.GetName()), *Quoted(C.GetClass()->GetName()));
    };
    for (TActorIterator<AActor> It(&World); It; ++It) {
      AActor* Actor = *It;
      if (!Actor || Actor->IsHidden()) continue;
      TInlineComponentArray<UActorComponent*> Components(Actor);
      for (UActorComponent* C : Components) {
        if (!C || !C->IsRegistered()) continue;
        const USceneComponent* Scene = Cast<USceneComponent>(C);
        if (!Scene || !Scene->IsVisible()) continue;
        const FTransform T = Scene->GetComponentTransform();
        if (const UInstancedStaticMeshComponent* Ism = Cast<UInstancedStaticMeshComponent>(C)) {
          const UStaticMesh* Mesh = Ism->GetStaticMesh();
          // A field of quads the material moves (rain, splashes, steam, traffic): one entry, it is everywhere.
          if (!Mesh || Ism->Bounds.BoxExtent.GetMax() > 200000.0) {
            Lines.Add(Head(TEXT("field"), *Actor, *C) + FString::Printf(TEXT(",\"asset\":%s,\"count\":%d,%s,\"box\":null}"), *Quoted(PathOf(Mesh)),
                                                                        Ism->GetInstanceCount(), *PlaceText(T)));
            continue;
          }
          const FBoxSphereBounds Local = Mesh->GetBounds();
          for (int32 I = 0; I < Ism->GetInstanceCount(); ++I) {
            FTransform At;
            if (!Ism->GetInstanceTransform(I, At, true)) continue;
            Lines.Add(Head(TEXT("instance"), *Actor, *C) + FString::Printf(TEXT(",\"asset\":%s,\"instance\":%d,%s,\"box\":%s}"), *Quoted(PathOf(Mesh)), I,
                                                                           *PlaceText(At), *BoxText(Local.TransformBy(At).GetBox())));
            ++Instances;
          }
        } else if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(C)) {
          Lines.Add(Head(TEXT("mesh"), *Actor, *C) + FString::Printf(TEXT(",\"asset\":%s,%s,\"box\":%s}"), *Quoted(PathOf(Static->GetStaticMesh())), *PlaceText(T),
                                                                     *BoxText(Static->Bounds.GetBox())));
        } else if (const USkinnedMeshComponent* Skinned = Cast<USkinnedMeshComponent>(C)) {
          Lines.Add(Head(TEXT("skeletal"), *Actor, *C) + FString::Printf(TEXT(",\"asset\":%s,%s,\"box\":%s}"), *Quoted(PathOf(Skinned->GetSkinnedAsset())),
                                                                         *PlaceText(T), *BoxText(Skinned->Bounds.GetBox())));
        } else if (const UDecalComponent* Decal = Cast<UDecalComponent>(C)) {
          const UMaterialInterface* Look = Decal->GetDecalMaterial();
          if (const UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Look)) Look = Mid->Parent;
          const FBox Box = FBox(FVector(-Decal->DecalSize), FVector(Decal->DecalSize)).TransformBy(T);
          Lines.Add(Head(TEXT("decal"), *Actor, *C) + FString::Printf(TEXT(",\"asset\":%s,%s,\"size\":[%.3f,%.3f,%.3f],\"box\":%s}"), *Quoted(PathOf(Look)), *PlaceText(T),
                                                                      Decal->DecalSize.Y / 50.0, Decal->DecalSize.Z / 50.0, Decal->DecalSize.X / 50.0, *BoxText(Box)));
        } else if (const ULightComponent* Light = Cast<ULightComponent>(C)) {
          const ULocalLightComponent* Local = Cast<ULocalLightComponent>(Light);
          const double Reach = Local ? Local->AttenuationRadius : 0.0;
          const FLinearColor Colour = Light->GetLightColor();
          const FVector P = T.GetLocation();
          const FBox Box = Local ? FBox(P - FVector(Reach), P + FVector(Reach)) : FBox(ForceInit);
          Lines.Add(Head(TEXT("light"), *Actor, *C) + FString::Printf(TEXT(",\"asset\":\"\",%s,\"colour\":[%.3f,%.3f,%.3f],\"intensity\":%.2f,\"reach\":%.2f,\"shadows\":%s,\"box\":%s}"),
                                                                      *PlaceText(T), Colour.R, Colour.G, Colour.B, Light->Intensity, Reach / 100.0,
                                                                      Light->CastShadows ? TEXT("true") : TEXT("false"), *BoxText(Box)));
        } else if (const UNiagaraComponent* Niagara = Cast<UNiagaraComponent>(C)) {
          Lines.Add(Head(TEXT("niagara"), *Actor, *C) + FString::Printf(TEXT(",\"asset\":%s,%s,\"box\":%s}"), *Quoted(PathOf(Niagara->GetAsset())), *PlaceText(T),
                                                                        *BoxText(Niagara->Bounds.GetBox())));
        } else if (const UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(C)) {
          // Procedural meshes (rings, grounds) and whatever else draws.
          const UMaterialInterface* Look = Primitive->GetNumMaterials() > 0 ? Primitive->GetMaterial(0) : nullptr;
          if (const UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Look)) Look = Mid->Parent;
          Lines.Add(Head(TEXT("primitive"), *Actor, *C) + FString::Printf(TEXT(",\"asset\":%s,%s,\"box\":%s}"), *Quoted(PathOf(Look)), *PlaceText(T),
                                                                          *BoxText(Primitive->Bounds.GetBox())));
        }
      }
    }
    const FString Text = TEXT("[\n") + FString::Join(Lines, TEXT(",\n")) + TEXT("\n]\n");
    FFileHelper::SaveStringToFile(Text, *(Out / TEXT("objects.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    Say(FString::Printf(TEXT("objects.json: %d objects (%d instances of instanced meshes)"), Lines.Num(), Instances));
  }

  /** The plan's `look` of this tile: the rain's streaks shown or hidden, the volumetric fog on or off. */
  void ApplyLook(UWorld& World, const FMapTile& T) {
    if (ExecDone != Index && Phase == EPhase::Tiles) {
      ExecDone = Index;
      for (const FString& Command : T.Exec) {
        GEngine->Exec(&World, *Command);
        Say(FString::Printf(TEXT("exec %s"), *Command));
      }
    }
    if (AppliedRain != static_cast<int32>(T.bRain)) {
      AppliedRain = T.bRain;
      int32 Count = 0;
      for (TActorIterator<AActor> It(&World); It; ++It) {
        if (It->GetClass()->GetName() != TEXT("CyberlaneRain")) continue;
        It->SetActorHiddenInGame(!T.bRain);
        ++Count;
      }
      Say(FString::Printf(TEXT("rain streaks %s (%d actors)"), T.bRain ? TEXT("shown") : TEXT("hidden"), Count));
    }
    if (AppliedVolumetric != static_cast<int32>(T.bVolumetric)) {
      AppliedVolumetric = T.bVolumetric;
      if (IConsoleVariable* Fog = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog"))) Fog->Set(T.bVolumetric ? 1 : 0, ECVF_SetByCode);
      Say(FString::Printf(TEXT("volumetric fog %s"), T.bVolumetric ? TEXT("on") : TEXT("off")));
    }
  }

  void ApplyPose(ACyberlaneCameraRig& Rig) {
    const FMapTile& T = Tiles[FMath::Clamp(Index, 0, Tiles.Num() - 1)];
    if (UWorld* World = Rig.GetWorld()) ApplyLook(*World, T);
    UCameraComponent* Cam = Rig.GetCamera();
    if (T.bTop) {
      const double Cx = (T.X0 + T.X1) / 2, Cy = (T.Y0 + T.Y1) / 2;
      Cam->SetProjectionMode(ECameraProjectionMode::Orthographic);
      Cam->SetAutoCalculateOrthoPlanes(false);
      Cam->bOverrideAspectRatioAxisConstraint = true;
      Cam->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV;
      Cam->SetOrthoWidth(static_cast<float>((T.X1 - T.X0) * 100.0));
      Cam->SetOrthoNearClipPlane(0.f);
      Cam->SetOrthoFarClipPlane(static_cast<float>((Height + 120.0) * 100.0));
      Cam->PostProcessSettings.bOverride_VignetteIntensity = true;
      Cam->PostProcessSettings.VignetteIntensity = 0.f;
      Cam->PostProcessBlendWeight = 1.f;
      // Looking down (-Z) with the picture's up towards map north (-Y): east (+X) is to the right.
      const FRotator Down = FRotationMatrix::MakeFromXZ(FVector(0.0, 0.0, -1.0), FVector(0.0, -1.0, 0.0)).Rotator();
      Rig.SetActorLocationAndRotation(CyberlaneCoords::MapToWorld(Cx, Cy, Height), Down);
      Rig.FocusX = Cx;
      Rig.FocusY = Cy;
    } else {
      Cam->SetProjectionMode(ECameraProjectionMode::Perspective);
      Cam->bOverrideAspectRatioAxisConstraint = false;
      Cam->PostProcessBlendWeight = 0.f;
      // ACyberlaneCameraRig::Apply without its clamp to the map.
      const double Pitch = FMath::DegreesToRadians(CyberlaneCamera::PitchDegrees);
      const FVector Pos = CyberlaneCoords::ThreeToWorld(T.Fx, FMath::Sin(Pitch) * T.Distance, T.Fy + FMath::Cos(Pitch) * T.Distance);
      const FVector Target = CyberlaneCoords::MapToWorld(T.Fx, T.Fy, 0);
      Rig.SetActorLocationAndRotation(Pos, (Target - Pos).Rotation());
      Rig.FocusX = T.Fx;
      Rig.FocusY = T.Fy;
      Rig.Distance = T.Distance;
    }
  }

  void Tick(UWorld* World, float DeltaSeconds) {
    if (!World || !World->IsGameWorld()) return;
    UCyberlaneMatchSubsystem* Match = World->GetSubsystem<UCyberlaneMatchSubsystem>();
    if (!Match || !Match->HasClient()) return;
    Clock += DeltaSeconds;
    if (bHolding) HeldFrame.delta = DeltaSeconds;
    switch (Phase) {
      case EPhase::Flow:
        Flow(*Match, Match->Frame());
        return;
      case EPhase::Warmup:
        if (Clock - PhaseAt < Warmup) return;
        WriteObjects(*World);
        Phase = EPhase::Tiles;
        Index = 0;
        AtTile = FrameSum = 0; FramesAtTile = FramesAfter = 0; AskedAt = -1;
        return;
      case EPhase::Tiles:
        StepTile(DeltaSeconds);
        return;
      case EPhase::Leaving:
        if (Clock >= PhaseAt) FPlatformMisc::RequestExit(false);
        return;
    }
  }

  void StepTile(float DeltaSeconds) {
    const FMapTile& T = Tiles[Index];
    if (AskedAt < 0) {
      AtTile += DeltaSeconds;
      ++FramesAtTile;
      if (AtTile > Settle * 0.4) FrameSum += DeltaSeconds;
      const int32 Wanting = IStreamingManager::Get().GetNumWantingResources();
      // At least the settle time and forty frames (the temporal upscaler and Lumen gather over frames after a jump),
      // and the texture streamer quiet unless that takes three times as long.
      if (AtTile < Settle || FramesAtTile < 40 || (Wanting > 0 && AtTile < Settle * 3)) return;
      Pending = Out / T.Name + TEXT(".png");
      IFileManager::Get().Delete(*Pending, false, true, true);
      FScreenshotRequest::RequestScreenshot(Pending, false, false);
      AskedAt = AtTile;
      const int32 Measured = FMath::Max(1, FramesAtTile - FMath::CeilToInt32(FramesAtTile * 0.4));
      Say(FString::Printf(TEXT("tile %s (%d of %d) %s, waited %.1f s over %d frames, frame %.1f ms, textures wanted %d"), *T.Name, Index + 1, Tiles.Num(),
                          T.bTop ? *FString::Printf(TEXT("top %.2f/%.2f..%.2f/%.2f"), T.X0, T.Y0, T.X1, T.Y1)
                                 : *FString::Printf(TEXT("match %.2f/%.2f at %.1f m"), T.Fx, T.Fy, T.Distance),
                          AtTile, FramesAtTile, 1000.0 * FrameSum / Measured, Wanting));
      return;
    }
    // The still is written with the frame after the request; go on once it is on the disk (or after a minute).
    AtTile += DeltaSeconds;
    if (++FramesAfter < 3 || (IFileManager::Get().FileSize(*Pending) <= 0 && AtTile - AskedAt < 60.0)) return;
    if (IFileManager::Get().FileSize(*Pending) <= 0) Say(FString::Printf(TEXT("tile %s: no still written"), *T.Name));
    if (++Index >= Tiles.Num()) {
      Say(FString::Printf(TEXT("done, %d tiles in %.0f s"), Tiles.Num(), Clock));
      Phase = EPhase::Leaving;
      PhaseAt = Clock + 2.0;
      Index = Tiles.Num() - 1;
      return;
    }
    AtTile = FrameSum = 0; FramesAtTile = FramesAfter = 0; AskedAt = -1;
  }
};

FMapShot* GMapShot = nullptr;

FDelayedAutoRegisterHelper GRegisterMapShot(EDelayedRegisterRunPhase::EndOfEngineInit, [] {
  FString File;
  if (!FParse::Value(FCommandLine::Get(), TEXT("CyberlaneMapShot="), File)) return;
  FMapShot* Shot = new FMapShot();
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneMapShotOut="), Shot->Out);
  if (Shot->Out.IsEmpty() || !Shot->Load(File)) {
    UE_LOG(LogCyberlaneMapShot, Error, TEXT("CYBERLANE mapshot: no tiles in %s or no -CyberlaneMapShotOut="), *File);
    delete Shot;
    return;
  }
  IFileManager::Get().MakeDirectory(*Shot->Out, true);
  GMapShot = Shot;
  Shot->Say(FString::Printf(TEXT("%d tiles from %s into %s; play %s %s, hold at %.1f s"), Shot->Tiles.Num(), *File, *Shot->Out, *Shot->Mode, *Shot->Map, Shot->HoldAt));
  FWorldDelegates::OnWorldPostActorTick.AddLambda([](UWorld* World, ELevelTick, float DeltaSeconds) { GMapShot->Tick(World, DeltaSeconds); });
});
}  // namespace

namespace CyberlaneMapShot {
const cl::view::Frame* Held() { return GMapShot && GMapShot->bHolding ? &GMapShot->HeldFrame : nullptr; }
void Pose(ACyberlaneCameraRig& Rig) {
  if (GMapShot && GMapShot->bHolding) GMapShot->ApplyPose(Rig);
}
}  // namespace CyberlaneMapShot
