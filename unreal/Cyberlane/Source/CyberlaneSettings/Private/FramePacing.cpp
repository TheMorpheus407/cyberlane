// The frame limit in force: the player's own, and with vertical sync on Linux the display's rate (EngineSwitches.h).
//
// The engine's Vulkan side shows the newest finished frame without tearing (mailbox) and holds the pace itself, by a
// display rate it asks the platform for; on Linux that answer is always 60, so a faster display never got more than
// 60 frames. Config/Linux/LinuxEngine.ini turns that pacer off, and this file holds the rate of the display the
// window is on, which SDL knows. Where it does not say, and in the editor's separate libraries, which cannot ask it,
// 60 stays: with that pacer off nothing else would hold the picture. Other platforms hold the display's rate in their
// swap chain.
#include "CyberlaneSettingsLog.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineSwitches.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "Widgets/SWindow.h"

#if CYBERLANE_READS_DISPLAY_RATE
#include <SDL3/SDL_video.h>
#endif

namespace FramePacing {
/** The window may move to another display, and exists only after the settings' first use: looked at this often. */
constexpr float LookSeconds = 1.f;

float Chosen = 0.f;
float InForce = -1.f;
bool bSync = false;
FTSTicker::FDelegateHandle Watch;

/** The rate to hold for the display the game's window is on; 0 without a window and where it is not this file's to hold. */
float DisplayRate() {
#if PLATFORM_LINUX
  if (!EngineSwitches::HasGameWindow() || FSlateApplication::Get().IsRenderingOffScreen()) return 0.f;
  float Known = 0.f;
#if CYBERLANE_READS_DISPLAY_RATE
  const TSharedPtr<FGenericWindow> Native = GEngine->GameViewport->GetWindow()->GetNativeWindow();
  SDL_Window* const Window = Native ? static_cast<SDL_Window*>(Native->GetOSWindowHandle()) : nullptr;
  const SDL_DisplayMode* const Mode = Window ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(Window)) : nullptr;
  if (Mode && FMath::IsFinite(Mode->refresh_rate)) Known = Mode->refresh_rate;
#endif
  return EngineSwitches::RateOf(Known);
#else
  return 0.f;
#endif
}

void Put() {
  if (!GEngine) return;
  const float Rate = bSync ? DisplayRate() : 0.f;
  const float Limit = EngineSwitches::LimitOf(Chosen, Rate);
  // Only a change is put in force: a limit set from the console stays.
  if (Limit == InForce) return;
  InForce = Limit;
  GEngine->SetMaxFPS(Limit);
  UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE frame limit %.2f: the player's %.0f, the display's %.2f (0 = none)"), Limit, Chosen, Rate);
}
}  // namespace FramePacing

float EngineSwitches::RateOf(float Known) {
  return Known > 0.f ? Known : 60.f;
}

float EngineSwitches::LimitOf(float Player, float Display) {
  if (Player <= 0.f) return FMath::Max(0.f, Display);
  return Display > 0.f ? FMath::Min(Player, Display) : Player;
}

void EngineSwitches::SetFrameLimit(float FramesPerSecond) {
  using namespace FramePacing;
  Chosen = FMath::Max(0.f, FramesPerSecond);
  // The record holds what the player chose, not the display's rate.
  if (UGameUserSettings* Settings = UserSettings()) Settings->SetFrameRateLimit(Chosen);
  InForce = -1.f;
  Put();
}

void EngineSwitches::SetVerticalSync(bool bOn) {
  using namespace FramePacing;
  bSync = bOn;
  SetVariable(TEXT("r.VSync"), bOn ? 1 : 0);
  if (UGameUserSettings* Settings = UserSettings()) Settings->SetVSyncEnabled(bOn);
  InForce = -1.f;
  Put();
#if PLATFORM_LINUX
  if (!Watch.IsValid()) {
    Watch = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) {
                                                   Put();
                                                   return true;
                                                 }),
                                                 LookSeconds);
  }
#endif
}
