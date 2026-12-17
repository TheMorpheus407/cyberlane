// How each delivered model walks, and the pace that makes a walk fit the body's speed over the ground.
// The numbers are measured from the delivered files (Build/measure_stride.py) and travel in figures.json.
#include "Gait.h"
#include "AnimationRuntime.h"
#include "ReferenceSkeleton.h"
#include "Dom/JsonObject.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneGait, Log, All);

namespace {
/** Highest and lowest rate of a walk clip. Above 3 a cycle is shorter than a quarter second and reads as a blur. */
constexpr float kRateMax = 3.f, kRateMin = 0.45f;
/** The share of a speed-up that goes into the stride's length (the rest into the pace), as an exponent. */
constexpr float kStrideShare = 0.65f;
constexpr float kStrideMin = 0.12f;

FVector2D Point(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field) {
  const TArray<TSharedPtr<FJsonValue>>* Numbers;
  if (!Object->TryGetArrayField(Field, Numbers) || Numbers->Num() < 2) return FVector2D::ZeroVector;
  return FVector2D((*Numbers)[0]->AsNumber(), (*Numbers)[1]->AsNumber());
}

struct FGaits {
  TMap<FName, FCyberlaneGait> ByModel;

  FGaits() {
    const FString Path = FPaths::ProjectContentDir() / TEXT("Data/figures.json");
    FString Text;
    TSharedPtr<FJsonObject> Root;
    if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
    for (const TCHAR* Group : {TEXT("operatives"), TEXT("units")}) {
      const TSharedPtr<FJsonObject>* Models;
      if (!Root->TryGetObjectField(Group, Models)) continue;
      for (const auto& Pair : (*Models)->Values) {
        const TSharedPtr<FJsonObject>* Model;
        const TSharedPtr<FJsonObject>* G;
        if (!Pair.Value->TryGetObject(Model) || !(*Model)->TryGetObjectField(TEXT("gait"), G)) continue;
        FCyberlaneGait Gait;
        Gait.Clip = FName(*(*G)->GetStringField(TEXT("clip")));
        Gait.Length = (*G)->GetNumberField(TEXT("length"));
        Gait.Planted = (*G)->GetNumberField(TEXT("planted"));
        Gait.Reach = FMath::Max(0.5, (*G)->GetNumberField(TEXT("reach")));
        const TArray<TSharedPtr<FJsonValue>>* Legs;
        if ((*G)->TryGetArrayField(TEXT("legs"), Legs)) {
          for (const TSharedPtr<FJsonValue>& Value : *Legs) {
            const TSharedPtr<FJsonObject>* L;
            if (!Value->TryGetObject(L)) continue;
            FCyberlaneLeg Leg;
            Leg.Upper = FName(*(*L)->GetStringField(TEXT("upper")));
            Leg.Lower = FName(*(*L)->GetStringField(TEXT("lower")));
            Leg.Foot = FName(*(*L)->GetStringField(TEXT("foot")));
            Leg.Carrier = FName(*(*L)->GetStringField(TEXT("carrier")));
            Leg.Length = (*L)->GetNumberField(TEXT("length"));
            const TArray<TSharedPtr<FJsonValue>>* Rest;
            // The file is in glTF's axes (x, y up, z front); here the front is y and up is z.
            if ((*L)->TryGetArrayField(TEXT("rest"), Rest) && Rest->Num() == 3)
              Leg.Rest = FVector((*Rest)[0]->AsNumber(), (*Rest)[2]->AsNumber(), (*Rest)[1]->AsNumber());
            const TArray<TSharedPtr<FJsonValue>>* Stances;
            if ((*L)->TryGetArrayField(TEXT("stances"), Stances)) {
              for (const TSharedPtr<FJsonValue>& S : *Stances) {
                const TSharedPtr<FJsonObject>* O;
                if (!S->TryGetObject(O)) continue;
                FCyberlaneStance Stance;
                Stance.From = (*O)->GetNumberField(TEXT("from"));
                Stance.To = (*O)->GetNumberField(TEXT("to"));
                Stance.Down = Point(*O, TEXT("down"));
                Stance.Up = Point(*O, TEXT("up"));
                if (Stance.To > Stance.From) Leg.Stances.Add(Stance);
              }
            }
            if (Leg.Stances.Num()) Gait.Legs.Add(MoveTemp(Leg));
          }
        }
        if (Gait.Legs.Num() && Gait.Planted > 0.05f && Gait.Length > 0.05f) ByModel.Add(FName(*Pair.Key), MoveTemp(Gait));
      }
    }
    UE_LOG(LogCyberlaneGait, Display, TEXT("CYBERLANE gait: %d models walk with measured strides"), ByModel.Num());
  }
};

FName NameOf(cl::view::Text Text) {
  const FUTF8ToTCHAR Wide(Text.data(), static_cast<int32>(Text.size()));
  return FName(Wide.Length(), Wide.Get());
}
}  // namespace

const FCyberlaneGait* CyberlaneGaitOf(FName Model) {
  static const FGaits Gaits;
  return Gaits.ByModel.Find(Model);
}

bool CyberlaneGaitOff() {
  static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("CyberlaneGaitOff"));
  return bOff;
}

bool CyberlaneGaitProbe() {
  static const bool bProbe = FParse::Param(FCommandLine::Get(), TEXT("CyberlaneGaitProbe"));
  return bProbe;
}

FCyberlanePace CyberlanePace(const FCyberlaneGait* Gait, float TableSpeed, float Speed, float Scale, bool bOperative) {
  FCyberlanePace Pace;
  if (!Gait || CyberlaneGaitOff()) {
    // No measured legs (a hovering disc, the vendor's rigid feet): the clip's pace by the table's speed.
    if (bOperative) Pace.Rate = FMath::Min(2.6f, Speed / FMath::Max(0.5f, TableSpeed));
    else Pace.Rate = TableSpeed > 0.1f ? FMath::Clamp(Speed / TableSpeed, 0.5f, 2.6f) : 1.f;
    return Pace;
  }
  // How many times faster than the delivered walk the body moves.
  const float Wanted = FMath::Max(0.f, Speed) / (Gait->Planted * FMath::Max(0.1f, Scale));
  Pace.Stride = FMath::Clamp(FMath::Pow(FMath::Max(Wanted, 1e-3f), kStrideShare), kStrideMin, Gait->Reach);
  Pace.Rate = FMath::Clamp(Wanted / Pace.Stride, kRateMin, kRateMax);
  // Where the pace is at a bound, the stride takes the rest as far as the legs allow.
  Pace.Stride = FMath::Clamp(Wanted / Pace.Rate, kStrideMin, Gait->Reach);
  // What pace and stride cannot carry is flown: the feet stand for a shorter share of each stance.
  Pace.Plant = Wanted > 1e-3f ? FMath::Clamp(Pace.Rate * Pace.Stride / Wanted, 0.3f, 1.f) : 1.f;
  return Pace;
}

float CyberlaneGaitMirror(const FCyberlaneGait& Gait, const FReferenceSkeleton& Skeleton, FName Model) {
  double Same = 0.0, Mirrored = 0.0;
  int32 Found = 0;
  for (const FCyberlaneLeg& Leg : Gait.Legs) {
    const int32 Bone = Skeleton.FindBoneIndex(Leg.Foot);
    if (Bone == INDEX_NONE) continue;
    const FVector At = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Bone).GetLocation() / 100.0;
    Same = FMath::Max(Same, FVector::Dist(At, Leg.Rest));
    Mirrored = FMath::Max(Mirrored, FVector::Dist(At, FVector(-Leg.Rest.X, Leg.Rest.Y, Leg.Rest.Z)));
    ++Found;
  }
  const float Mirror = Mirrored < Same ? -1.f : 1.f;
  static TSet<FName> Told;
  if (!Told.Contains(Model)) {
    Told.Add(Model);
    const double Off = FMath::Min(Same, Mirrored);
    if (Found != Gait.Legs.Num() || Off > 0.02) {
      UE_LOG(LogCyberlaneGait, Warning, TEXT("CYBERLANE gait %s: %d of %d feet found, rest pose %.3f m from the delivered file's (side axis %+.0f)"), *Model.ToString(), Found, Gait.Legs.Num(), Off, Mirror);
    } else {
      UE_LOG(LogCyberlaneGait, Display, TEXT("CYBERLANE gait %s: %d feet, rest pose within %.3f m of the delivered file's (side axis %+.0f), planted %.2f m/s, reach %.2f"), *Model.ToString(), Found, Off, Mirror, Gait.Planted, Gait.Reach);
    }
  }
  return Mirror;
}

float CyberlaneBodyScale(const cl::view::Entity& Body) {
  if (Body.kind == cl::view::EntityKind::Operative) return FMath::Max(1.f, Body.radius / 0.5f);
  float Scale = 1.f, Lift = 0.f;
  FCyberlaneFigureTable::Get().Unit(NameOf(Body.subtype), Scale, Lift);
  return Scale;
}

FCyberlanePace CyberlaneWalkPace(const FCyberlaneModelInfo& Model, const cl::view::Entity& Body) {
  return CyberlanePace(CyberlaneGaitOf(Model.Id), Model.RunSpeed, Body.speed, CyberlaneBodyScale(Body), Body.kind == cl::view::EntityKind::Operative);
}
