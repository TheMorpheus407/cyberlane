// Where the rain lands: a spark and a small ring on the road, around the camera's focus (reference:
// world/atmosphere/rain.ts, splashes; numbers World.md 5.6). Instanced quads placed and drawn by M_RainSplash
// (Build/make_street_life.py); the streaks themselves are Layers/RainLayer.cpp. Drawn only where the scene has rain.
#include "CyberlaneJson.h"
#include "CyberlaneStreetAir.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace CyberlaneJson;

CYBERLANE_REGISTER(WorldLayer, RainSplash) {
  Registry.Add(TEXT("RainSplash"), FCyberlaneWorldLayerEntry{63, [](const FCyberlaneWorldBuild& B) {
    FString Kind;
    if (!B.Scene || !B.Scene->TryGetStringField(TEXT("rain"), Kind)) return;
    const FJsonObject& Look = Sub(*B.Scene, TEXT("streetLifeLook"));
    // The browser: 640 landing points over 46 x 32 m at its high setting. The count may rise (World.md 5.6).
    const int32 Count = static_cast<int32>(Num(Look, TEXT("splashes"), 1400));
    if (Count <= 0) return;
    ACyberlaneStreetAir* Splashes = B.World->SpawnActor<ACyberlaneStreetAir>();
    if (!Splashes->Setup(TEXT("M_RainSplash"), 0, true)) return;
    for (int32 I = 0; I < Count; ++I) Splashes->Add(FTransform::Identity);
    const float Strength = static_cast<float>(Num(Look, TEXT("splashStrength"), 1.0) * Num(*B.Scene, TEXT("rainStrength"), 1.0));
    Splashes->Look()->SetVectorParameterValue(TEXT("SplashColour"), FLinearColor(0.56f, 0.78f, 1.0f) * (0.5f * Strength));
    Splashes->FollowFocus(TEXT("SplashFocus"));
    UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE rain splashes: %d landing points"), Splashes->Commit());
  }});
}
