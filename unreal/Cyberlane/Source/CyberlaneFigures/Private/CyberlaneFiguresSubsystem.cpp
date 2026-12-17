#include "CyberlaneFiguresSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "CyberlaneFigureRegistry.h"
#include "Animation/AnimSequence.h"
#include "Bodies/Body.h"
#include "CyberlaneFigureTable.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneFiguresAssets, Log, All);

UObject* UCyberlaneFiguresSubsystem::Asset(const FString& Path) {
  if (TObjectPtr<UObject>* Found = Assets.Find(Path)) return Found->Get();
  UObject* Loaded = StaticLoadObject(UObject::StaticClass(), nullptr, *Path);
  if (!Loaded) UE_LOG(LogCyberlaneFiguresAssets, Error, TEXT("CYBERLANE figures: asset missing: %s"), *Path);
  Assets.Add(Path, Loaded);
  return Loaded;
}

UAnimSequence* UCyberlaneFiguresSubsystem::Sequence(const FCyberlaneModelInfo& Model, FName Clip) {
  const FCyberlaneClipInfo* Info = Model.Clip(Clip);
  return Info ? Cast<UAnimSequence>(Asset(Info->Asset)) : nullptr;
}

bool UCyberlaneFiguresSubsystem::Socket(cl::view::EntityId Entity, FName Name, FTransform& Out) const {
  const TSharedPtr<FCyberlaneBody>* Body = Bodies.Find(Entity);
  return Body && Body->IsValid() && (*Body)->Socket(Name, Out);
}

USkeletalMeshComponent* UCyberlaneFiguresSubsystem::BodyMesh(cl::view::EntityId Entity) const {
  const TSharedPtr<FCyberlaneBody>* Body = Bodies.Find(Entity);
  return Body && Body->IsValid() && (*Body)->IsValid() ? (*Body)->LeadMesh() : nullptr;
}

bool UCyberlaneFiguresSubsystem::Muzzle(cl::view::EntityId Entity, FVector& Out) const {
  const TSharedPtr<FCyberlaneBody>* Found = Bodies.Find(Entity);
  if (!Found || !Found->IsValid() || !(*Found)->IsValid()) return false;
  const FCyberlaneBody& Body = **Found;
  const USkeletalMeshComponent* Mesh = Body.LeadMesh();
  // An Operative's muzzle is its figure entry's socket plus an offset in the model's axes (x, up, front; metres):
  // Figures.md 4.9. A model's front is Unreal +Y and its up +Z (CyberlaneCoords.h).
  const FCyberlaneFigureEntry* Figure = CyberlaneFigureRegistry().Find(Body.Model().Id);
  FTransform Socket;
  if (Figure && !Figure->MuzzleSocket.IsNone() && Body.Socket(Figure->MuzzleSocket, Socket)) {
    constexpr double CentimetresPerMetre = 100.0;
    const FVector Offset(Figure->MuzzleOffset.X, Figure->MuzzleOffset.Z, Figure->MuzzleOffset.Y);
    Out = Socket.GetLocation() + Mesh->GetComponentTransform().TransformVector(Offset * CentimetresPerMetre);
    // Once per figure: where its shots leave, against its feet and its facing (the proof that the entry holds).
    static TSet<FName> Told;
    if (!Told.Contains(Body.Model().Id)) {
      Told.Add(Body.Model().Id);
      const FTransform Root = Mesh->GetComponentTransform();
      const FVector Local = Root.InverseTransformPosition(Out) / Root.GetScale3D();
      UE_LOG(LogCyberlaneFiguresAssets, Display, TEXT("CYBERLANE muzzle %s: socket %s, %.2f m above the feet, %.2f m in front, %.2f m to the side"),
             *Body.Model().Id.ToString(), *Figure->MuzzleSocket.ToString(), Local.Z / 100.0, Local.Y / 100.0, Local.X / 100.0);
    }
    return true;
  }
  if (Figure && !Figure->MuzzleSocket.IsNone()) {
    static TSet<FName> Missing;
    if (!Missing.Contains(Body.Model().Id)) {
      Missing.Add(Body.Model().Id);
      UE_LOG(LogCyberlaneFiguresAssets, Warning, TEXT("CYBERLANE muzzle %s: the model has no socket %s, the shot leaves the body's middle"), *Body.Model().Id.ToString(),
             *Figure->MuzzleSocket.ToString());
    }
  }
  // A body without a muzzle of its own (a Drone, a structure, a neutral) fires from the middle of its body.
  Out = Mesh->Bounds.Origin;
  return true;
}

bool UCyberlaneFiguresSubsystem::Pick(const FVector2D& MapPoint, cl::view::EntityId& OutId, cl::view::Relation& OutRelation) const {
  double Best = 1e9;
  for (const FPickable& P : Pickable) {
    if (P.bOwn) continue;
    const double Over = FVector2D::Distance(P.At, MapPoint) - P.Radius;
    if (Over <= 0.0 && Over < Best) {
      Best = Over;
      OutId = P.Id;
      OutRelation = P.Relation;
    }
  }
  return Best < 1e9;
}

bool UCyberlaneFiguresSubsystem::PickRay(const FVector& Origin, const FVector& Direction, cl::view::EntityId& OutId, cl::view::Relation& OutRelation) const {
  return PickRay(Origin, Direction, OutId, OutRelation, [](cl::view::EntityId) { return true; });
}

bool UCyberlaneFiguresSubsystem::PickRay(const FVector& Origin, const FVector& Direction, cl::view::EntityId& OutId, cl::view::Relation& OutRelation,
                                         TFunctionRef<bool(cl::view::EntityId)> Counts) const {
  if (FMath::Abs(Direction.Y) < 1e-9) return false;
  double Best = 1e9;
  for (const FPickable& P : Pickable) {
    if (P.bOwn || !Counts(P.Id)) continue;
    // The pick radius already holds the tolerance (set where the list is made).
    double Dist = 1e9;
    for (int32 K = 0; K <= 4; ++K) {
      const double T = (P.Height * K / 4.0 - Origin.Y) / Direction.Y;
      Dist = FMath::Min(Dist, FVector2D::Distance(FVector2D(Origin.X + Direction.X * T, Origin.Z + Direction.Z * T), P.At));
    }
    if (Dist > P.Radius) continue;
    const double Score = Dist / P.Radius - (P.bOperative ? 0.15 : 0.0);
    if (Score < Best) {
      Best = Score;
      OutId = P.Id;
      OutRelation = P.Relation;
    }
  }
  return Best < 1e9;
}

bool UCyberlaneFiguresSubsystem::Nearest(int32 What, const FVector2D& MapPoint, FVector2D& OutAt, int32& OutId) const {
  double Best = 1e18;
  for (const FPickable& P : Pickable) {
    const bool bFits = What == 3 ? P.bOwn : What == 2 ? P.bStructure
      : !P.bStructure && !P.bOwn && (What == 0 ? P.Relation == cl::view::Relation::Enemy : P.Relation == cl::view::Relation::Ally);
    const double D = FVector2D::DistSquared(P.At, MapPoint);
    if (bFits && D < Best) {
      Best = D;
      OutAt = P.At;
      OutId = P.Id;
    }
  }
  return Best < 1e18;
}

void UCyberlaneFiguresSubsystem::Preload(int32 What, FName Name) {
  const FCyberlaneFigureTable& Table = FCyberlaneFigureTable::Get();
  float Scale = 1.f, Lift = 0.f;
  const FCyberlaneModelInfo* Model = What == 0 ? Table.Operative(Name) : What == 1 ? Table.Unit(Name, Scale, Lift) : Table.Structure(Name);
  if (!Model) return;
  Asset(Model->Mesh);
  for (const FString& Part : Model->Parts) Asset(Part);
  for (const auto& Clip : Model->Clips) Asset(Clip.Value.Asset);
}

void UCyberlaneFiguresSubsystem::Deinitialize() {
  Bodies.Reset();
  StructureBodies.Reset();
  Assets.Reset();
  Super::Deinitialize();
}
