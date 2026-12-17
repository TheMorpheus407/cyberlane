// The night: moon, sky fill, height fog with volumetric scattering, exposure and Lumen settings.
#include "CyberlaneCoords.h"
#include "CyberlaneJson.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"


using namespace CyberlaneJson;

static void BuildEnvironment(UWorld* W, const FJsonObject& Root) {
  const FJsonObject& E = Sub(Root, TEXT("env"));

  // Moon: a dim, cool key light that gives the roofs their shape and the wet ground its long shadows.
  TArray<double> D;
  FVector MoonDir = CyberlaneCoords::ThreeDir(-0.45, -0.75, 0.35);
  if (Arr(E, TEXT("moonDir"), D) && D.Num() >= 3) MoonDir = CyberlaneCoords::ThreeDir(D[0], D[1], D[2]);
  ADirectionalLight* Moon = W->SpawnActor<ADirectionalLight>(FVector::ZeroVector, MoonDir.GetSafeNormal().Rotation());
  UDirectionalLightComponent* MC = CastChecked<UDirectionalLightComponent>(Moon->GetLightComponent());
  MC->SetMobility(EComponentMobility::Movable);
  MC->SetIntensity(Num(E, TEXT("moonLux"), 0.6));
  MC->SetLightColor(Col(E, TEXT("moonColor"), FLinearColor(0.55, 0.68, 1.0)));
  MC->SetVolumetricScatteringIntensity(Num(E, TEXT("moonVolumetric"), 1.0));

  // Sky fill: a constant night tone from all directions; Lumen adds the bounce of every lamp and window on top.
  ASkyLight* Sky = W->SpawnActor<ASkyLight>(FVector::ZeroVector, FRotator::ZeroRotator);
  USkyLightComponent* SC = Sky->GetLightComponent();
  SC->SetMobility(EComponentMobility::Movable);
  SC->bLowerHemisphereIsBlack = false;
  // The sky itself is black at night: an even grey cube, tinted, stands in for the overcast glow of the city.
  if (UTextureCube* Cube = LoadObject<UTextureCube>(nullptr, TEXT("/Engine/EngineResources/GrayLightTextureCube.GrayLightTextureCube"))) {
    SC->SourceType = ESkyLightSourceType::SLS_SpecifiedCubemap;
    SC->SetCubemap(Cube);
  } else {
    UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE sky cube missing: the sky light captures the (black) scene"));
  }
  SC->SetIntensity(Num(E, TEXT("skyIntensity"), 0.25));
  SC->SetLightColor(Col(E, TEXT("skyColor"), FLinearColor(0.20, 0.30, 0.60)));
  SC->RecaptureSky();

  AExponentialHeightFog* Fog = W->SpawnActor<AExponentialHeightFog>(CyberlaneCoords::ThreeToWorld(0, Num(E, TEXT("fogHeight"), 2.0), 0), FRotator::ZeroRotator);
  UExponentialHeightFogComponent* FC = Fog->GetComponent();
  FC->SetMobility(EComponentMobility::Movable);
  FC->SetFogDensity(Num(E, TEXT("fogDensity"), 0.02));
  FC->SetFogHeightFalloff(Num(E, TEXT("fogFalloff"), 0.08));
  FC->SetFogInscatteringColor(Col(E, TEXT("fogColor"), FLinearColor(0.03, 0.06, 0.12)));
  FC->SetVolumetricFog(true);
  FC->SetVolumetricFogScatteringDistribution(Num(E, TEXT("fogAnisotropy"), 0.55));
  FC->SetVolumetricFogExtinctionScale(Num(E, TEXT("fogExtinction"), 1.0));
  FC->SetVolumetricFogDistance(Num(E, TEXT("fogDistance"), 200) * 100);
  FC->SetVolumetricFogAlbedo(Col(E, TEXT("fogAlbedo"), FLinearColor(0.85, 0.9, 1.0)).ToFColor(true));

  APostProcessVolume* PP = W->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
  PP->bUnbound = true;
  FPostProcessSettings& S = PP->Settings;
  S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Manual;
  S.bOverride_AutoExposureBias = true; S.AutoExposureBias = Num(E, TEXT("exposure"), 0.0);
  S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
  S.bOverride_BloomIntensity = true; S.BloomIntensity = Num(E, TEXT("bloom"), 0.9);
  S.bOverride_BloomThreshold = true; S.BloomThreshold = Num(E, TEXT("bloomThreshold"), -1.0);
  S.bOverride_VignetteIntensity = true; S.VignetteIntensity = Num(E, TEXT("vignette"), 0.35);
  S.bOverride_DynamicGlobalIlluminationMethod = true; S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
  S.bOverride_ReflectionMethod = true; S.ReflectionMethod = EReflectionMethod::Lumen;
  S.bOverride_LumenSceneLightingQuality = true; S.LumenSceneLightingQuality = Num(E, TEXT("lumenSceneQuality"), 2.0);
  S.bOverride_LumenSceneDetail = true; S.LumenSceneDetail = Num(E, TEXT("lumenSceneDetail"), 4.0);
  S.bOverride_LumenFinalGatherQuality = true; S.LumenFinalGatherQuality = Num(E, TEXT("lumenGatherQuality"), 4.0);
  S.bOverride_LumenReflectionQuality = true; S.LumenReflectionQuality = Num(E, TEXT("lumenReflectionQuality"), 4.0);
  S.bOverride_LumenMaxReflectionBounces = true; S.LumenMaxReflectionBounces = 2;
  S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = Num(E, TEXT("ao"), 0.6);
  // Local exposure keeps detail in lit shop fronts and in the dark road in one frame.
  S.bOverride_LocalExposureHighlightContrastScale = true; S.LocalExposureHighlightContrastScale = Num(E, TEXT("localHighlights"), 1.0);
  S.bOverride_LocalExposureShadowContrastScale = true; S.LocalExposureShadowContrastScale = Num(E, TEXT("localShadows"), 1.0);
  S.bOverride_BloomSizeScale = true; S.BloomSizeScale = Num(E, TEXT("bloomSize"), 4.0);
  S.bOverride_FilmShoulder = true; S.FilmShoulder = Num(E, TEXT("filmShoulder"), 0.26);
  S.bOverride_FilmSlope = true; S.FilmSlope = Num(E, TEXT("filmSlope"), 0.88);
  S.bOverride_FilmToe = true; S.FilmToe = Num(E, TEXT("filmToe"), 0.55);
  S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(1, 1, 1, Num(E, TEXT("saturation"), 1.05));
  S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1, 1, 1, Num(E, TEXT("contrast"), 1.05));
  // The figures' drawn look: a post-process material over every pixel a figure covers (Build/make_figure_toon.py).
  // "figureToon": { "scalars": {...}, "colors": {...} } of the scene sets its parameters; "Amount" 0 switches it off.
  // "figureToon": { "off": true } leaves the pass out altogether (the lowest quality level, and for measuring it).
  const bool bToonOff = Sub(Root, TEXT("figureToon")).HasField(TEXT("off")) && Sub(Root, TEXT("figureToon")).GetBoolField(TEXT("off"));
  if (UMaterialInterface* Toon = bToonOff ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_FigureToon.M_FigureToon"))) {
    UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Toon, PP);
    const FJsonObject& T = Sub(Root, TEXT("figureToon"));
    for (const auto& KV : Sub(T, TEXT("scalars")).Values) Mid->SetScalarParameterValue(FName(*KV.Key), KV.Value->AsNumber());
    for (const auto& KV : Sub(T, TEXT("colors")).Values) {
      const TArray<TSharedPtr<FJsonValue>>& A = KV.Value->AsArray();
      if (A.Num() >= 3) Mid->SetVectorParameterValue(FName(*KV.Key), FLinearColor(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()));
    }
    S.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, Mid));
  }
}

CYBERLANE_REGISTER(WorldLayer, Environment) {
  Registry.Add(TEXT("Environment"), FCyberlaneWorldLayerEntry{0, [](const FCyberlaneWorldBuild& B) { BuildEnvironment(B.World, *B.Scene); }});
}
