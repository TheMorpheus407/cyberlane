// The frame's beats into effects. docs/unreal/modules/Fx.md, sections 4, 5 and 7.1;
// docs/unreal/modules/fx/shared.md, "BeatDispatch.{h,cpp}".
// Browser reference: game.ts (the hooks' call sites), heroFx/registry.ts, heroFx/heroKit.ts.
#pragma once

#include "CoreMinimal.h"

class UCyberlaneFxSubsystem;
struct FCyberlaneFxBeat;

namespace cl::view {
struct Frame;
struct Event;
}  // namespace cl::view

/**
 * Plays the frame: the kits' beats of Fx.md section 4, the cast releases that have become due, the shared ids of
 * Fx.md 7.1. UCyberlaneFxSubsystem::ApplyFrame calls it once per frame.
 */
void CyberlaneFxDispatchFrame(UCyberlaneFxSubsystem& Subsystem, const cl::view::Frame& Frame);

/**
 * The frame being dispatched: what a file of Private/Shared reads that its beat cannot carry. Valid inside a Play
 * call that CyberlaneFxDispatchFrame makes and never kept. Outside one (a beat played by a trial or a picture
 * harness) it is an empty frame: no entity, no event.
 */
const cl::view::Frame& CyberlaneFxFrame();

/**
 * The event a shared id of kind "event" was raised for (CyberlaneFxFrame().events[Beat.Id]); nullptr for every
 * other id and outside the dispatch.
 */
const cl::view::Event* CyberlaneFxEvent(const FCyberlaneFxBeat& Beat);
