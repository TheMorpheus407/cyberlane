#pragma once
#include "ClipDirector.h"
#include "CoreMinimal.h"
#include "client/view/frame.h"

/**
 * What an Operative's body shows of its Uplink beyond the channel's loop (Figures.md 4.2, rules 4 and 8; the
 * browser client's figureAnim.ts):
 *   - the channel: `uplink` looped at 1 + 0.55 x progress (the clip director's own rule, untouched);
 *   - the last moments before the departure (`Action::anticipation` above 0.01): `uplink_depart`, held at
 *     anticipation x its length, never running backwards and never falling back into the loop;
 *   - the arrival (beat `Uplink::Arrive`): `uplink_arrive` from its start; it ends with the clip, or when the
 *     body walks later than its marker `land` + 0.08 s. A death or a respawn ends it at once;
 *   - an abort (beat `Uplink::Break`, or the action simply ending): nothing of its own, the body blends back into
 *     what it does next over that clip's fade-in, as the browser did.
 * It keeps what the frame does not say: when a body arrived and how far its departure got.
 */
class FCyberlaneUplinkPoses {
public:
  /** Once per frame before the bodies: takes the frame's Uplink beats and forgets bodies that are no longer listed. */
  void TakeBeats(const cl::view::Frame& Frame);
  /** True and `Out` when the Uplink decides this body's clip this frame; false leaves it to the clip director. */
  bool Wish(const FCyberlaneModelInfo& Model, const cl::view::Entity& Body, double Now, FCyberlaneClipLength Length, FCyberlaneClipWish& Out);

private:
  struct FState {
    /** Display clock of the arrival; negative: none is shown. */
    double ArrivedAt = -1.0;
    /** The furthest anticipation of the running channel, 0 outside one. */
    float Departure = 0.f;
    uint32 Arrivals = 0;
  };
  TMap<cl::view::EntityId, FState> States;
};
