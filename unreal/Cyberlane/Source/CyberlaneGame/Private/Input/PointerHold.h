#pragma once
#include "CoreMinimal.h"

class SWindow;
class UGameViewportClient;

/**
 * The pointer held in the game window while a match is played (Game.md 6.4), by SDL's mouse grab of the window.
 *
 * Why not the engine's lock: Unreal 5.8's Linux cursor (FLinuxCursor::Lock, LinuxCursor.cpp) hands Slate's clip
 * rectangle, which is in desktop pixels, to SDL_SetWindowMouseRect, which takes it relative to the window. On a
 * screen that does not start at the desktop's origin (measured: one at +2160+2160) the pointer was held in the
 * window's lower right corner instead: every press above or left of that corner reached the game at its edge, so a
 * right click walked elsewhere, the marker appeared elsewhere, and in the shop another control took the click, also
 * after the shop had freed the pointer, because the engine took the rectangle away only at the next release
 * (measured with real pointer events on a layout of several screens).
 *
 * On Linux the engine's lock stays off (EMouseLockMode::DoNotLock) and this takes SDL's mouse grab of the window:
 * under X11 an active pointer grab confined to the window, which Xwayland hands to the compositor as a Wayland
 * pointer confinement of the window's surface. A mouse rectangle (XFixes pointer barriers, the engine's way and this
 * file's first) holds only Xwayland's own pointer: on a Wayland desktop KWin's pointer went on to the screens
 * above, left and right of the game's while the game saw it at its edge and kept panning; a click there went to
 * another program (measured with a relative mouse on a layout of several screens). SDL drops the grab when the
 * window loses the focus and takes it again when the focus comes back; this asks every frame, so a grab the engine
 * took away (UngrabAllInput) comes back too. Elsewhere it hands the hold to the engine's lock as before.
 */
namespace CyberlanePointerHold {
/** Once per frame: bHeld keeps the pointer inside the whole game window, false frees it. */
void Apply(UGameViewportClient& Viewport, bool bHeld);
/**
 * The game window has the keyboard's focus. On Linux asked of SDL: Slate's own FSlateApplication::IsActive stayed
 * false after Alt+Tab away and back under KWin, which would have ended the edge pan for good.
 */
bool InFront(UGameViewportClient& Viewport);
/** For -CyberlanePointerLog: what the window system holds for the game window (focus, grab, rectangle, pointer). */
FString Describe(UGameViewportClient& Viewport);
}
