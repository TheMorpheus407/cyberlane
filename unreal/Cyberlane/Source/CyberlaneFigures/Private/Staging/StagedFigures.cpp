#include "CyberlaneFiguresSubsystem.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CyberlaneCoords.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneFigures, Log, All);

// Figures of a scene file, standing where the file puts them in one clip: the staging for stills and for the
// checks of this module before a match drives it. Entry: { "mesh": asset path, "clip": asset path,
// "parts": further meshes on the same skeleton, "matrix": three.js world matrix (16 numbers), "at": seconds
// into the clip, "paused": bool }.
int32 UCyberlaneFiguresSubsystem::Stage(const FJsonObject& Scene) {
  const TArray<TSharedPtr<FJsonValue>>* Entries;
  if (!Scene.TryGetArrayField(TEXT("figures"), Entries)) return 0;
  int32 Count = 0;
  for (const TSharedPtr<FJsonValue>& Value : *Entries) {
    const TSharedPtr<FJsonObject>* Entry;
    if (!Value->TryGetObject(Entry)) continue;
    const FString MeshPath = (*Entry)->GetStringField(TEXT("mesh"));
    USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *MeshPath);
    if (!Mesh) {
      UE_LOG(LogCyberlaneFigures, Error, TEXT("CYBERLANE staged figure without mesh: %s"), *MeshPath);
      continue;
    }
    TArray<double> M;
    const TArray<TSharedPtr<FJsonValue>>* Numbers;
    if ((*Entry)->TryGetArrayField(TEXT("matrix"), Numbers))
      for (const TSharedPtr<FJsonValue>& N : *Numbers) M.Add(N->AsNumber());
    if (M.Num() != 16) continue;
    AActor* Actor = GetWorld()->SpawnActor<AActor>();
    USkeletalMeshComponent* Body = NewObject<USkeletalMeshComponent>(Actor);
    Actor->SetRootComponent(Body);
    Body->SetSkeletalMesh(Mesh);
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetCastShadow(true);
    Body->bReceivesDecals = false;   // the street's stains stay on the street
    Body->bCastContactShadow = true;
    // Staged figures are also on lighting channel 1, where a scene's figure lights reach only them.
    Body->SetLightingChannels(true, true, false);
    Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body->RegisterComponent();
    Body->SetWorldTransform(CyberlaneCoords::FromThreeMatrix(M));
    FString ClipPath;
    if ((*Entry)->TryGetStringField(TEXT("clip"), ClipPath)) {
      if (UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *ClipPath)) {
        double At = 0;
        bool bPaused = false;
        (*Entry)->TryGetNumberField(TEXT("at"), At);
        (*Entry)->TryGetBoolField(TEXT("paused"), bPaused);
        Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Body->SetAnimation(Clip);
        Body->SetPosition(FMath::Fmod(At, FMath::Max(0.01f, Clip->GetPlayLength())), false);
        if (!bPaused) Body->Play(true);
      } else {
        UE_LOG(LogCyberlaneFigures, Error, TEXT("CYBERLANE staged figure without clip: %s"), *ClipPath);
      }
    }
    // A figure delivered in several skinned pieces (clothes, hair, a prop) is several meshes on one skeleton:
    // the pieces follow the leading mesh's pose.
    TArray<USkeletalMeshComponent*> Pieces;
    Pieces.Add(Body);
    const TArray<TSharedPtr<FJsonValue>>* Parts;
    if ((*Entry)->TryGetArrayField(TEXT("parts"), Parts)) {
      for (const TSharedPtr<FJsonValue>& PartPath : *Parts) {
        USkeletalMesh* PartMesh = LoadObject<USkeletalMesh>(nullptr, *PartPath->AsString());
        if (!PartMesh) continue;
        USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(Actor);
        Part->SetSkeletalMesh(PartMesh);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->bCastContactShadow = true;
        Part->bReceivesDecals = false;
        Part->SetLightingChannels(true, true, false);
        Part->SetupAttachment(Body);
        Part->RegisterComponent();
        Part->SetLeaderPoseComponent(Body);
        Pieces.Add(Part);
      }
    }
    // "rim": the figure's outline in its team's colour (the rim term of the figures' materials,
    // Build/make_figure_materials.py). "ring": the team ring on the ground with its soft dark disc.
    const TArray<TSharedPtr<FJsonValue>>* Rim;
    if ((*Entry)->TryGetArrayField(TEXT("rim"), Rim) && Rim->Num() >= 3) {
      const FLinearColor Colour((*Rim)[0]->AsNumber(), (*Rim)[1]->AsNumber(), (*Rim)[2]->AsNumber());
      double Strength = 1.0;
      (*Entry)->TryGetNumberField(TEXT("rimStrength"), Strength);
      for (USkeletalMeshComponent* Piece : Pieces) {
        for (int32 I = 0; I < Piece->GetNumMaterials(); ++I) {
          if (UMaterialInstanceDynamic* Dynamic = Piece->CreateAndSetMaterialInstanceDynamic(I)) {
            Dynamic->SetVectorParameterValue(TEXT("RimColour"), Colour);
            Dynamic->SetScalarParameterValue(TEXT("RimStrength"), Strength);
          }
        }
      }
    }
    const TArray<TSharedPtr<FJsonValue>>* Ring;
    if ((*Entry)->TryGetArrayField(TEXT("ring"), Ring) && Ring->Num() >= 3) {
      UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
      UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_FxRing.M_FxRing"));
      if (Plane && Look) {
        double Radius = 0.6;
        (*Entry)->TryGetNumberField(TEXT("ringRadius"), Radius);
        AActor* RingActor = GetWorld()->SpawnActor<AActor>();
        UStaticMeshComponent* Disc = NewObject<UStaticMeshComponent>(RingActor);
        RingActor->SetRootComponent(Disc);
        Disc->SetStaticMesh(Plane);
        Disc->SetMobility(EComponentMobility::Movable);
        Disc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Disc->SetCastShadow(false);
        UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(Look, Disc);
        Dynamic->SetVectorParameterValue(TEXT("RingColour"), FLinearColor((*Ring)[0]->AsNumber(), (*Ring)[1]->AsNumber(), (*Ring)[2]->AsNumber()));
        Disc->SetMaterial(0, Dynamic);
        Disc->RegisterComponent();
        const FVector At = Body->GetComponentLocation();
        Disc->SetWorldTransform(FTransform(FRotator::ZeroRotator, FVector(At.X, At.Y, At.Z + 2.5), FVector(Radius * 2.0 / 0.86)));
      }
    }
    ++Count;
  }
  UE_LOG(LogCyberlaneFigures, Display, TEXT("CYBERLANE staged %d figures"), Count);
  return Count;
}
