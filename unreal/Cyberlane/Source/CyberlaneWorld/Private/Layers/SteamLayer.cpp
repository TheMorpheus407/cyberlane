// Steam from the storm grates, from the vents in the mouth of District's central alley and from the kitchen flues
// of the Bao houses (reference: world/atmosphere/steam.ts, world/atmosphere.ts:137-153, world/plates/steam.ts,
// world/kitchenVents.ts). Every vent breathes a string of wisps: instanced quads moved and torn by M_Steam
// (Build/make_street_life.py). Under each grate sits a small light in the colour of its drain, so that the column
// is lit from below as the browser painted it, and the wet road around the grate takes the colour too.
// Places come from the scene file's "streetLife" (Build/street_life.ts); numbers: World.md 5.6.
#include "Components/PointLightComponent.h"
#include "CyberlaneCoords.h"
#include "CyberlaneJson.h"
#include "CyberlaneStreetAir.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace CyberlaneJson;

namespace {
/** The browser's placement hash (atmosphere/hash.ts). */
double SteamHash(double N) {
  const double S = FMath::Sin(N * 127.1 + 311.7) * 43758.5453;
  return S - FMath::FloorToDouble(S);
}

struct FSteamSource {
  FVector At;                    // cm
  float Spread, Rise;            // metres
  FLinearColor Tint;
  float Slots, Size, Wind;
  int32 Puffs;
};

void AddSource(ACyberlaneStreetAir& Air, const FSteamSource& S, int32& Index, int32 Source) {
  for (int32 P = 0; P < S.Puffs; ++P, ++Index) {
    // Phases are evenly stratified with mild jitter inside each bin so a vent breathes continuously without bursts;
    // Vary uses a golden-ratio-like coprime permutation so consecutive billows spread evenly across the grate slots.
    const float Phase = static_cast<float>((P + 0.15 + 0.70 * SteamHash(Index * 3.7)) / S.Puffs);
    const int32 SlotBin = (P * 19 + Source * 7) % S.Puffs;
    const float Vary = static_cast<float>((SlotBin + 0.15 + 0.70 * SteamHash(Index * 9.1 + Source * 17.3)) / S.Puffs);
    const float Numbers[10] = {
      S.Spread, S.Rise, Phase, Vary,
      S.Tint.R, S.Tint.G, S.Tint.B, S.Slots, S.Size, S.Wind};
    Air.Add(FTransform(S.At), MakeArrayView(Numbers, 10));
  }
}
}

CYBERLANE_REGISTER(WorldLayer, Steam) {
  Registry.Add(TEXT("Steam"), FCyberlaneWorldLayerEntry{61, [](const FCyberlaneWorldBuild& B) {
    if (!B.Scene) return;
    const FJsonObject& Life = Sub(*B.Scene, TEXT("streetLife"));
    const FJsonObject& Look = Sub(*B.Scene, TEXT("streetLifeLook"));
    const TArray<TSharedPtr<FJsonValue>>* Vents = nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Flues = nullptr;
    Life.TryGetArrayField(TEXT("vents"), Vents);
    Life.TryGetArrayField(TEXT("flues"), Flues);
    if (!Vents && !Flues) return;
    ACyberlaneStreetAir* Air = B.World->SpawnActor<ACyberlaneStreetAir>();
    if (!Air->Setup(TEXT("M_Steam"), 10, true)) return;
    // 28 cohesive billowing wisps per vent keep the rising column airy and translucent without crowding or popping.
    const int32 Puffs = static_cast<int32>(Num(Look, TEXT("steamPuffs"), 28));
    const double Candela = Num(Look, TEXT("steamLight"), 8.0);
    int32 Index = 0, Source = 0, Lights = 0;
    if (Vents) {
      for (const TSharedPtr<FJsonValue>& V : *Vents) {
        const FJsonObject& O = *V->AsObject();
        const double X = Num(O, TEXT("x"), 0), Y = Num(O, TEXT("y"), 0);
        const FLinearColor Tint = Col(O, TEXT("color"), FLinearColor(1.f, 0.76f, 0.44f));
        AddSource(*Air, FSteamSource{CyberlaneCoords::MapToWorld(X, Y, 0.0), static_cast<float>(Num(O, TEXT("spread"), 0.5)), static_cast<float>(Num(O, TEXT("rise"), 2.6)),
          Tint, static_cast<float>(Num(O, TEXT("angle"), 0)), 1.f, 1.f, Puffs}, Index, Source);
        ++Source;
        if (Candela > 0) {
          // The drain's own light: low, short, without a shadow. A wider source radius keeps the lighting gradient
          // smooth across rising billows while still tinting the wet road around the grate without a mirrored glare.
          APointLight* Light = B.World->SpawnActor<APointLight>(CyberlaneCoords::MapToWorld(X, Y, 0.9), FRotator::ZeroRotator);
          UPointLightComponent* C = CastChecked<UPointLightComponent>(Light->GetLightComponent());
          C->SetMobility(EComponentMobility::Movable);
          C->SetIntensityUnits(ELightUnits::Candelas);
          C->SetIntensity(Candela);
          C->SetLightColor(Tint);
          C->SetAttenuationRadius(380.f);
          C->SetSourceRadius(55.f);
          C->SetSpecularScale(0.15f);
          C->SetCastShadows(false);
          C->SetVolumetricScatteringIntensity(0.6f);
          ++Lights;
        }
      }
    }
    int32 FlueCount = 0;
    if (Flues) {
      for (const TSharedPtr<FJsonValue>& V : *Flues) {
        const FJsonObject& O = *V->AsObject();
        // A flue's plume is narrow and short (a card of 1.3 x 1.8 m in the browser) and warm from the kitchen below.
        AddSource(*Air, FSteamSource{CyberlaneCoords::MapToWorld(Num(O, TEXT("x"), 0), Num(O, TEXT("y"), 0), Num(O, TEXT("height"), 4.7)), 0.08f, 1.8f,
          FLinearColor(1.f, 0.78f, 0.5f), 0.f, 0.46f, 0.4f, FMath::Max(8, Puffs / 2)}, Index, Source);
        ++Source;
        ++FlueCount;
      }
    }
    if (UMaterialInstanceDynamic* M = Air->Look()) {
      M->SetScalarParameterValue(TEXT("Opacity"), Num(Look, TEXT("steamOpacity"), 0.26));
      M->SetScalarParameterValue(TEXT("Glow"), Num(Look, TEXT("steamGlow"), 0.16));
    }
    const int32 Wisps = Air->Commit();
    UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE steam: %d vents, %d flues, %d wisps, %d drain lights"), Vents ? Vents->Num() : 0, FlueCount, Wisps, Lights);
  }});
}
