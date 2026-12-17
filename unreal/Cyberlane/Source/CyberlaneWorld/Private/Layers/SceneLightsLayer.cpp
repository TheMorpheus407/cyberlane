// The scene description's lights: lamps as point, spot and rect lights.
#include "CyberlaneCoords.h"
#include "CyberlaneJson.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/RectLight.h"
#include "Engine/SpotLight.h"
#include "Engine/World.h"


using namespace CyberlaneJson;

static void BuildSceneLights(UWorld* W, const FJsonObject& Root) {
  const TArray<TSharedPtr<FJsonValue>>* Lights;
  if (!Root.TryGetArrayField(TEXT("lights"), Lights)) return;
  int32 Count = 0;
  for (const TSharedPtr<FJsonValue>& V : *Lights) {
    const FJsonObject& O = *V->AsObject();
    TArray<double> P, D;
    // "figuresOnly": the light reaches lighting channel 1 alone, which only figures are on. It lifts them off
    // the street (the browser client did the same with a rim term in the figures' shader) and leaves the world as lit.
    const bool bFiguresOnly = O.HasField(TEXT("figuresOnly")) && O.GetBoolField(TEXT("figuresOnly"));
    if (O.HasField(TEXT("kind")) && O.GetStringField(TEXT("kind")) == TEXT("directional")) {
      if (!Arr(O, TEXT("dir"), D) || D.Num() < 3) continue;
      ADirectionalLight* L = W->SpawnActor<ADirectionalLight>(FVector::ZeroVector, CyberlaneCoords::ThreeDir(D[0], D[1], D[2]).GetSafeNormal().Rotation());
      UDirectionalLightComponent* DC = CastChecked<UDirectionalLightComponent>(L->GetLightComponent());
      DC->SetMobility(EComponentMobility::Movable);
      DC->SetIntensity(Num(O, TEXT("lux"), 1.0));
      DC->SetLightColor(Col(O, TEXT("color"), FLinearColor::White));
      DC->SetCastShadows(O.HasField(TEXT("shadows")) && O.GetBoolField(TEXT("shadows")));
      DC->SetVolumetricScatteringIntensity(Num(O, TEXT("volumetric"), 0.0));
      DC->SetSpecularScale(Num(O, TEXT("specular"), 1.0));
      if (bFiguresOnly) DC->SetLightingChannels(false, true, false);
      ++Count;
      continue;
    }
    if (!Arr(O, TEXT("pos"), P) || P.Num() < 3) continue;
    const FVector Pos = CyberlaneCoords::ThreeToWorld(P[0], P[1], P[2]);
    FRotator Rot = FRotator(-90, 0, 0);
    if (Arr(O, TEXT("dir"), D) && D.Num() >= 3) Rot = CyberlaneCoords::ThreeDir(D[0], D[1], D[2]).GetSafeNormal().Rotation();
    const FString Kind = O.HasField(TEXT("kind")) ? O.GetStringField(TEXT("kind")) : TEXT("point");
    ALight* Light = nullptr;
    if (Kind == TEXT("spot")) {
      ASpotLight* L = W->SpawnActor<ASpotLight>(Pos, Rot);
      USpotLightComponent* C = CastChecked<USpotLightComponent>(L->GetLightComponent());
      C->SetMobility(EComponentMobility::Movable);
      C->SetOuterConeAngle(Num(O, TEXT("cone"), 50));
      C->SetInnerConeAngle(Num(O, TEXT("innerCone"), 20));
      Light = L;
    } else if (Kind == TEXT("rect")) {
      ARectLight* L = W->SpawnActor<ARectLight>(Pos, Rot);
      URectLightComponent* C = CastChecked<URectLightComponent>(L->GetLightComponent());
      C->SetMobility(EComponentMobility::Movable);
      C->SetSourceWidth(Num(O, TEXT("width"), 1) * 100);
      C->SetSourceHeight(Num(O, TEXT("height"), 1) * 100);
      Light = L;
    } else {
      Light = W->SpawnActor<APointLight>(Pos, Rot);
    }
    ULocalLightComponent* C = CastChecked<ULocalLightComponent>(Light->GetLightComponent());
    C->SetMobility(EComponentMobility::Movable);
    C->SetIntensityUnits(ELightUnits::Candelas);
    C->SetIntensity(Num(O, TEXT("candela"), 60));
    C->SetLightColor(Col(O, TEXT("color"), FLinearColor::White));
    C->SetAttenuationRadius(Num(O, TEXT("range"), 12) * 100);
    C->SetCastShadows(!O.HasField(TEXT("shadows")) || O.GetBoolField(TEXT("shadows")));
    C->SetVolumetricScatteringIntensity(Num(O, TEXT("volumetric"), 1.0));
    if (bFiguresOnly) C->SetLightingChannels(false, true, false);
    if (UPointLightComponent* PC = Cast<UPointLightComponent>(C)) {
      PC->SetSourceRadius(Num(O, TEXT("sourceRadius"), 0.12) * 100);
      PC->SetSoftSourceRadius(Num(O, TEXT("softRadius"), 0.0) * 100);
    }
    ++Count;
  }
  UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE lights: %d"), Count);
}

CYBERLANE_REGISTER(WorldLayer, SceneLights) {
  Registry.Add(TEXT("SceneLights"), FCyberlaneWorldLayerEntry{20, [](const FCyberlaneWorldBuild& B) { BuildSceneLights(B.World, *B.Scene); }});
}
