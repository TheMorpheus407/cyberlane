#include "PointerHold.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericWindow.h"
#include "Widgets/SWindow.h"
#if PLATFORM_LINUX
#include <SDL3/SDL.h>
#endif

void CyberlanePointerHold::Apply(UGameViewportClient& Viewport, bool bHeld) {
#if PLATFORM_LINUX
  // The engine's lock would hold the pointer in the wrong rectangle (PointerHold.h); clicks still capture the mouse
  // while a button is down (the viewport's capture mode).
  if (Viewport.GetMouseLockMode() != EMouseLockMode::DoNotLock) Viewport.SetMouseLockMode(EMouseLockMode::DoNotLock);
  const TSharedPtr<SWindow> Window = Viewport.GetWindow();
  const TSharedPtr<FGenericWindow> Native = Window.IsValid() ? Window->GetNativeWindow() : nullptr;
  SDL_Window* Handle = Native.IsValid() ? static_cast<SDL_Window*>(Native->GetOSWindowHandle()) : nullptr;
  if (!Handle) return;
  // The grab is what holds: SDL's X11 grab names the window as the pointer's confinement, which Xwayland hands to
  // the compositor as a Wayland pointer confinement of the window's surface. SDL takes it while the window has the
  // focus and takes it again when the focus comes back. A mouse rectangle alone (XFixes barriers) holds only
  // Xwayland's own pointer: the compositor's went on to the next screen (PointerHold.h).
  if (SDL_GetWindowMouseRect(Handle)) SDL_SetWindowMouseRect(Handle, nullptr);  // the engine's lock may have left one
  if (SDL_GetWindowMouseGrab(Handle) != bHeld) SDL_SetWindowMouseGrab(Handle, bHeld);
#else
  const EMouseLockMode Mode = bHeld ? EMouseLockMode::LockAlways : EMouseLockMode::DoNotLock;
  if (Viewport.GetMouseLockMode() != Mode) Viewport.SetMouseLockMode(Mode);
#endif
}

bool CyberlanePointerHold::InFront(UGameViewportClient& Viewport) {
#if PLATFORM_LINUX
  const TSharedPtr<SWindow> Window = Viewport.GetWindow();
  const TSharedPtr<FGenericWindow> Native = Window.IsValid() ? Window->GetNativeWindow() : nullptr;
  SDL_Window* Handle = Native.IsValid() ? static_cast<SDL_Window*>(Native->GetOSWindowHandle()) : nullptr;
  return !Handle || (SDL_GetWindowFlags(Handle) & SDL_WINDOW_INPUT_FOCUS) != 0;
#else
  return FSlateApplication::Get().IsActive();
#endif
}

FString CyberlanePointerHold::Describe(UGameViewportClient& Viewport) {
#if PLATFORM_LINUX
  const TSharedPtr<SWindow> Window = Viewport.GetWindow();
  const TSharedPtr<FGenericWindow> Native = Window.IsValid() ? Window->GetNativeWindow() : nullptr;
  SDL_Window* Handle = Native.IsValid() ? static_cast<SDL_Window*>(Native->GetOSWindowHandle()) : nullptr;
  if (!Handle) return TEXT("no window");
  const SDL_WindowFlags Flags = SDL_GetWindowFlags(Handle);
  const SDL_Rect* Rect = SDL_GetWindowMouseRect(Handle);
  float Gx = 0, Gy = 0, Wx = 0, Wy = 0;
  SDL_GetGlobalMouseState(&Gx, &Gy);
  SDL_GetMouseState(&Wx, &Wy);
  return FString::Printf(TEXT("focus %s%s grab %d relative %d rect %s sdl pointer window %.0f,%.0f desktop %.0f,%.0f"), (Flags & SDL_WINDOW_INPUT_FOCUS) ? TEXT("key") : TEXT("-"),
                         (Flags & SDL_WINDOW_MOUSE_FOCUS) ? TEXT("+mouse") : TEXT(""), SDL_GetWindowMouseGrab(Handle) ? 1 : 0, SDL_GetWindowRelativeMouseMode(Handle) ? 1 : 0,
                         Rect ? *FString::Printf(TEXT("%d,%d %dx%d"), Rect->x, Rect->y, Rect->w, Rect->h) : TEXT("none"), Wx, Wy, Gx, Gy);
#else
  return FString::Printf(TEXT("lock mode %d"), static_cast<int32>(Viewport.GetMouseLockMode()));
#endif
}
