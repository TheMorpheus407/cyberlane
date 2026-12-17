#include "CyberlaneDpiRule.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneDpi, Log, All);

float UCyberlaneDpiRule::GetDPIScaleBasedOnSize(FIntPoint Size) const {
  static float Forced = -1.f;
  static bool bAsked = false;
  if (!bAsked) {
    bAsked = true;
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneUiScale="), Forced);
  }
  float Scale = 1.f;
  if (Forced > 0.f) {
    Scale = Forced;
  } else if (GEngine && GEngine->GameViewport) {
    // The monitor the window's centre is on.
    if (const TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow()) {
      const FVector2D Centre = Window->GetPositionInScreen() + Window->GetSizeInScreen() * 0.5;
      Scale = FPlatformApplicationMisc::GetDPIScaleFactorAtPoint(static_cast<float>(Centre.X), static_cast<float>(Centre.Y));
    }
  }
  Scale = FMath::Clamp(Scale, 0.5f, 4.f);
  static float Logged = -1.f;
  if (!FMath::IsNearlyEqual(Logged, Scale)) {
    Logged = Scale;
    UE_LOG(LogCyberlaneDpi, Display, TEXT("CYBERLANE interface scale %.2f (%s) for a view of %d x %d"), Scale, Forced > 0.f ? TEXT("from the command line") : TEXT("the system's"), Size.X, Size.Y);
  }
  return Scale;
}
