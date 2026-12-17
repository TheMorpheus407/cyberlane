#pragma once
#include "CoreMinimal.h"
#include "client/view/frame.h"

class APlayerController;
class ACyberlaneCameraRig;
class UCyberlaneFiguresSubsystem;

/**
 * -CyberlanePointerLog: what the real pointer path gives the game, for the checks of where a click lands.
 * Off by default; nothing of it runs without the switch.
 * - Every button press Slate receives is logged before any widget sees it ("CYBERLANE pointer press"): the desktop
 *   pixel of the event and of the platform's cursor, the game window's place, size and DPI scale, the viewport's
 *   pixels and cursor, the scale of its geometry and of the interface, and the widget under the pointer with the
 *   control around it (type and the source line that made it).
 * - In a match, every new order of the own Operative ("CYBERLANE pointer order"): the order point on the ground, the
 *   pixel the drawn view puts it at, and the pointer's pixel when it was given. Every new attack order on a unit or
 *   structure ("CYBERLANE pointer attack order": the target, its kind, subtype and relation) and every attack the own
 *   Operative starts ("CYBERLANE pointer own attack": its target).
 * -CyberlaneTargets=<file> (for the checks that click on bodies with a real pointer): five times a second the file
 *   is written anew with the own Operative and every listed body and camp, each with its map point and the viewport
 *   pixel its drawn middle is at, and the pixels of the ground around the own Operative (every 6 m out to 12 m).
 */
namespace CyberlanePointerTrace {
bool IsOn();
/** Registers the press log with Slate (once; does nothing without the switch or without Slate). */
void Install();
/** After the frame's input: a new order point is logged against the pointer (Pixel: the pointer in viewport pixels). */
void NoteOrder(const cl::view::Frame& Last, APlayerController* Player, const FVector2D& Pixel);
/** After the camera's step: the bodies' pixels into the file of -CyberlaneTargets (does nothing without it). */
void NoteBodies(const cl::view::Frame& Frame, APlayerController* Player, const UCyberlaneFiguresSubsystem& Figures, const FVector2D& ViewSize);
/**
 * Once per frame of the player's controller ("CYBERLANE pointer frame", at most ten lines a second and only when
 * something changed), for the checks of the pointer's hold: whether the
 * pointer should be held, its pixel in the viewport and whether it is inside, the pan the edges and keys gave, the
 * camera's focus, and the window system's side (CyberlanePointerHold::Describe).
 */
void NoteFrame(bool bHeld, const FVector2D& Pixel, const FVector2D& ViewSize, bool bInside, const FVector2D& Pan, const FVector2D& Focus, const FString& System);
}
