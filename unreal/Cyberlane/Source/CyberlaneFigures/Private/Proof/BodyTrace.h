#pragma once
#include "Anim/ClipDirector.h"
#include "CoreMinimal.h"
#include "client/view/entities.h"

/**
 * One line per frame and body in the log ("CYBERLANE trace ..."): what the frame says the body does and what it
 * plays (clip, time in the clip, weight of every track). Only with -CyberlaneTrace=<id,id,...> or
 * -CyberlaneTrace=all; a proof reads from it on which frame a clip crosses its marker.
 */
bool CyberlaneTraces(int32 Id);
void CyberlaneTraceBody(double Now, int32 Id, FName Model, const cl::view::Action& Action, float Speed,
                        const FCyberlaneClipWish& Wish, const TArray<FCyberlaneClipTrack>& Tracks);
