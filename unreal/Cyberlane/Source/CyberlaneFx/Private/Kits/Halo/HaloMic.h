// HALO's microphone cable, swing ribbon and remembered mic head.
// Design: docs/unreal/modules/fx/halo.md, "HaloMic.cpp", and docs/unreal/modules/Fx.md, section 6.
// Browser reference: packages/client/src/game/haloFx/micFx.ts, lines 1-135.
#pragma once

#include "CoreMinimal.h"
#include "Misc/Optional.h"
#include "client/view/types.h"

/** Sag at the cable midpoint in metres for ends Apart metres apart and cable Length in metres.
 *  A taut cable has zero sag. Slack gives 0.2 times sqrt(Length² - Apart²), capped at 0.32 m. */
float CableSag(float Apart, float Length = 1.7f);

/** Extend the unit's mic-head ribbon through at least Now + Seconds on the display clock (seconds),
 *  and set its Width in metres. */
void SwingRibbon(cl::view::EntityId Unit, double Now, float Seconds, float Width = 0.3f);

/** Record the wind-up charge drawn for the unit at display time Now in seconds. */
void NotePrep(cl::view::EntityId Unit, double Now);

/** True if the unit's wind-up charge was drawn less than 0.4 s before display time Now in seconds. */
bool SawPrep(cl::view::EntityId Unit, double Now);

/** Remembered mic head in world centimetres if seen less than 0.25 s before display time Now in seconds. */
TOptional<FVector> MicHeadOf(cl::view::EntityId Unit, double Now);

/** Returns the mic head of the HALO standing nearest to Ground. Both positions are in world centimetres.
 *  Requires a horizontal distance below Within metres and a sighting less than 0.25 s before display time Now in seconds. */
TOptional<FVector> MicHeadNear(const FVector& Ground, double Now, float Within = 1.2f);
