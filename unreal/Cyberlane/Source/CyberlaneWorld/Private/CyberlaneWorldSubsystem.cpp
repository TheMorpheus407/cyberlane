// World scene lifecycle and layer dispatch, from World.md section 4. No browser file counterpart.
#include "CyberlaneWorldSubsystem.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "UObject/UObjectAnnotation.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneWorld, Log, All);

namespace {
const FName WorldTag(TEXT("CyberlaneWorld"));

struct FFogGrid {
  int32 Cols = 0, Rows = 0;
  double Cell = 0;
  uint32 Revision = 0;
  TArray<float> Values;
};

struct FFogAnnotation {
  TSharedPtr<FFogGrid> Grid;
  bool IsDefault() const { return !Grid; }
};

// Each annotation is released with its subsystem, including during world teardown.
FUObjectAnnotationSparse<FFogAnnotation, true> FogBySubsystem;

const TArray<FName>& OrderedLayerIds() {
  static const TArray<FName> Ids = [] {
    const auto& Layers = CyberlaneWorldLayerRegistry();
    TArray<FName> Sorted = Layers.Ids();
    Sorted.StableSort([&Layers](FName A, FName B) { return Layers.Find(A)->Order < Layers.Find(B)->Order; });
    return Sorted;
  }();
  return Ids;
}

void BuildLayers(const FCyberlaneWorldBuild& Context, TArray<TWeakObjectPtr<AActor>>& Actors) {
  const auto& Layers = CyberlaneWorldLayerRegistry();
  const FDelegateHandle Spawned =
      Context.World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(Context.Subsystem, [&Actors](AActor* Actor) {
        Actor->Tags.AddUnique(WorldTag);
        Actors.Add(Actor);
      }));
  for (FName Id : OrderedLayerIds()) {
    const auto& Layer = *Layers.Find(Id);
    if (Layer.Build) Layer.Build(Context);
  }
  Context.World->RemoveOnActorSpawnedHandler(Spawned);
}

void DestroyWorldActors(UWorld* World, TArray<TWeakObjectPtr<AActor>>& Built) {
  int32 Gone = 0;
  for (const TWeakObjectPtr<AActor>& Actor : Built) {
    if (AActor* Live = Actor.Get()) {
      Live->Destroy();
      ++Gone;
    }
  }
  Built.Reset();
  // Frame hooks can add tagged actors after the build handler has been removed.
  for (TActorIterator<AActor> It(World); It; ++It) {
    if (It->ActorHasTag(WorldTag) && It->Destroy()) ++Gone;
  }
  UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE world taken down: %d actors"), Gone);
}

void WarnScene(const FString& File) {
  static TSet<FString> Reported;
  if (!Reported.Contains(File)) {
    Reported.Add(File);
    UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE missing or invalid scene data in %s"), *File);
  }
}

int32 GridSize(int32 Cols, int32 Rows) {
  const int64 Count = int64(Cols) * Rows;
  return Cols > 0 && Rows > 0 && Count <= MAX_int32 ? int32(Count) : 0;
}
}  // namespace

bool UCyberlaneWorldSubsystem::LoadScene(const FString& File) {
  if (Scene.IsValid() || BuiltRevision.IsSet()) Unload();
  FString Text;
  if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Scene) || !Scene) {
    WarnScene(File);
    Scene.Reset();
    return false;
  }

  const TSharedPtr<FJsonObject>* Map;
  if (Scene->TryGetObjectField(TEXT("map"), Map) && Map->IsValid()) {
    if (!(*Map)->TryGetStringField(TEXT("id"), MapId)) WarnScene(File);
    auto ReadPositive = [&](const TCHAR* Key, double& Value) {
      double Number;
      if ((*Map)->TryGetNumberField(Key, Number) && FMath::IsFinite(Number) && Number > 0)
        Value = Number;
      else
        WarnScene(File);
    };
    ReadPositive(TEXT("width"), MapWidth);
    ReadPositive(TEXT("height"), MapHeight);
    const TArray<TSharedPtr<FJsonValue>>* Runs;
    if ((*Map)->TryGetNumberField(TEXT("cols"), WalkCols) && (*Map)->TryGetNumberField(TEXT("rows"), WalkRows) && GridSize(WalkCols, WalkRows) &&
        (*Map)->TryGetArrayField(TEXT("walk"), Runs)) {
      ReadPositive(TEXT("cell"), WalkCell);
      // Runs alternate closed and open across successive rows, starting closed.
      Walk.Init(false, GridSize(WalkCols, WalkRows));
      int32 At = 0;
      bool bOpen = false;
      for (const auto& Run : *Runs) {
        const bool bNumeric = Run && Run->Type == EJson::Number;
        const double Number = bNumeric ? Run->AsNumber() : 0.0;
        if (!bNumeric || !FMath::IsFinite(Number) || Number < 0 || Number > MAX_int32 || Number != int32(Number)) {
          Walk.Reset();
          WarnScene(File);
          break;
        }
        const int32 Count = FMath::Min(int32(Number), Walk.Num() - At);
        if (Count != Number) WarnScene(File);
        if (bOpen && Count) Walk.SetRange(At, Count, true);
        At += Count;
        bOpen = !bOpen;
      }
      if (At != Walk.Num()) WarnScene(File);
    } else
      WarnScene(File);
  } else
    WarnScene(File);

  BuildLayers({GetWorld(), nullptr, Scene.Get(), this}, Built);
  const TArray<TSharedPtr<FJsonValue>>* Commands;
  if (GEngine && Scene->TryGetArrayField(TEXT("console"), Commands)) {
    for (const auto& Command : *Commands) {
      if (Command && Command->Type == EJson::String) {
        const FString Line = Command->AsString();
        GEngine->Exec(GetWorld(), *Line);
      } else
        WarnScene(File);
    }
  }
  return true;
}

void UCyberlaneWorldSubsystem::Unload() {
  DestroyWorldActors(GetWorld(), Built);
  FogBySubsystem.RemoveAnnotation(this);
  Scene.Reset();
  BuiltRevision.Reset();
  Walk.Reset();
  const auto* Defaults = GetDefault<UCyberlaneWorldSubsystem>();
  WalkCell = Defaults->WalkCell;
  MapWidth = Defaults->MapWidth;
  MapHeight = Defaults->MapHeight;
  WalkCols = WalkRows = 0;
  MapId.Reset();
}

bool UCyberlaneWorldSubsystem::IsWalkable(double X, double Y) const {
  if (Walk.Num() == 0) return X >= 0 && Y >= 0 && X < MapWidth && Y < MapHeight;
  const int32 Cx = FMath::FloorToInt32(X / WalkCell), Cy = FMath::FloorToInt32(Y / WalkCell);
  return Cx >= 0 && Cy >= 0 && Cx < WalkCols && Cy < WalkRows && Walk[Cy * WalkCols + Cx];
}

void UCyberlaneWorldSubsystem::ApplyFrame(const cl::view::Frame& Frame) {
  UWorld* World = GetWorld();
  // Frame::world carries the map's grid, lanes, cover and bases for the minimap even while the 3D scene still comes
  // from a scene file (LoadScene); only rebuild the 3D world layers when the layout actually supplies placements.
  if (Frame.world && !Frame.world->placed.empty() && (!BuiltRevision.IsSet() || BuiltRevision.GetValue() != Frame.world->revision)) {
    DestroyWorldActors(World, Built);
    FogBySubsystem.RemoveAnnotation(this);
    BuildLayers({World, Frame.world, nullptr, this}, Built);
    BuiltRevision = Frame.world->revision;
  }

  const auto& Fog = Frame.fog;
  const int32 Count = GridSize(Fog.cols, Fog.rows);
  if (Count && FMath::IsFinite(Fog.cell) && Fog.cell > 0 && Fog.value.size() == static_cast<SIZE_T>(Count)) {
    auto Grid = FogBySubsystem.GetAnnotation(this).Grid;
    if (!Grid || Grid->Revision != Fog.revision || Grid->Cols != Fog.cols || Grid->Rows != Fog.rows || Grid->Cell != Fog.cell) {
      if (!Grid) {
        Grid = MakeShared<FFogGrid>();
        FogBySubsystem.AddAnnotation(this, {Grid});
      }
      Grid->Cols = Fog.cols;
      Grid->Rows = Fog.rows;
      Grid->Cell = Fog.cell;
      Grid->Revision = Fog.revision;
      Grid->Values.Reset(Count);
      Grid->Values.Append(Fog.value.data(), Count);
    }
  } else {
    FogBySubsystem.RemoveAnnotation(this);
  }

  const auto& Layers = CyberlaneWorldLayerRegistry();
  for (FName Id : OrderedLayerIds()) {
    const auto& Layer = *Layers.Find(Id);
    if (Layer.Frame) Layer.Frame(Frame, World);
  }
}

float UCyberlaneWorldSubsystem::Seen(double X, double Y) const {
  const auto Grid = FogBySubsystem.GetAnnotation(this).Grid;
  if (!Grid) return 0.f;
  const double Col = X / Grid->Cell, Row = Y / Grid->Cell;
  if (!(Col >= 0 && Col < Grid->Cols && Row >= 0 && Row < Grid->Rows)) return 0.f;
  return FMath::Clamp(Grid->Values[int32(Row) * Grid->Cols + int32(Col)], 0.f, 1.f);
}
