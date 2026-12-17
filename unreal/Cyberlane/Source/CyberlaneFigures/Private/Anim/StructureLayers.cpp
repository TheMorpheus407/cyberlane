#include "StructureLayers.h"
#include "Animation/AnimSequence.h"
#include "CyberlaneFigureBeats.h"

namespace {
const FName ClipDamaged("damaged"), ClipReboot("reboot"), ClipOpen("open"), ClipClose("close");
/** A state that began before the structure was first seen stands at its end. */
constexpr double LongAgo = 1000.0;

void Add(TArray<FCyberlaneClipTrack>& Out, UAnimSequence* Clip, double Time, float Weight) {
  if (!Clip || Weight <= 0.f) return;
  FCyberlaneClipTrack Track;
  Track.Sequence = Clip;
  Track.Time = FMath::Clamp(static_cast<float>(Time), 0.f, FMath::Max(0.f, Clip->GetPlayLength() - 0.001f));
  Track.Weight = Weight;
  Track.bLayer = true;
  Out.Add(Track);
}
}  // namespace

void FCyberlaneStructureLayers::Update(const FCyberlaneModelInfo& Model, const cl::view::Structure& Body, double Now,
                                       TFunctionRef<UAnimSequence*(FName)> Sequence, TArray<FCyberlaneClipTrack>& Out) {
  Out.Reset();
  const bool bFirst = !bStarted;
  bStarted = true;
  const bool bUp = Body.status == cl::view::StructureStatus::Up;
  const bool bGate = Model.Clip(ClipReboot) != nullptr;
  const bool bCore = Model.Clip(ClipOpen) != nullptr;
  if (bUp && bWasDown) {
    // Back online: the plates are back, the reboot plays once.
    UpAt = Now;
    DamagedAt = -1.0;
  }
  if (!bUp) UpAt = -1.0;
  bWasDown = Body.status == cl::view::StructureStatus::Down;
  // Integrity is unknown in fog: the last shown state stays.
  if (bUp && Body.visible && Body.maxIntegrity > 0.f) {
    const bool bDamaged = Body.integrity < kCyberlaneStructureDamagedBelow * Body.maxIntegrity;
    if (bDamaged && DamagedAt < 0.0) DamagedAt = bFirst ? Now - LongAgo : Now;
    if (!bDamaged) DamagedAt = -1.0;
  }
  if (bCore && Body.status != cl::view::StructureStatus::Destroyed) {
    if (Body.vulnerable && (!bWasVulnerable || bFirst)) {
      OpenAt = bFirst ? Now - LongAgo : Now;
      CloseAt = -1.0;
    }
    if (!Body.vulnerable && bWasVulnerable && !bFirst) {
      CloseAt = Now;
      OpenAt = -1.0;
    }
    bWasVulnerable = Body.vulnerable;
  }
  // Destroyed (Node, Core): the destroyed clip alone. A Gate has none: it stays shut down.
  if (Body.status == cl::view::StructureStatus::Destroyed && !bGate) return;
  if (bGate && !bUp) {
    // Down: the shutdown plays below (the body's own clip), on the damaged end pose.
    Add(Out, Sequence(ClipDamaged), LongAgo, 1.f);
    return;
  }
  if (bGate && UpAt >= 0.0) {
    UAnimSequence* Reboot = Sequence(ClipReboot);
    if (Reboot && Now - UpAt < Reboot->GetPlayLength()) Add(Out, Reboot, Now - UpAt, 1.f);
    else UpAt = -1.0;
  }
  if (DamagedAt >= 0.0) Add(Out, Sequence(ClipDamaged), Now - DamagedAt, FMath::SmoothStep(0.f, 0.22f, static_cast<float>(Now - DamagedAt)));
  if (bCore) {
    if (OpenAt >= 0.0) Add(Out, Sequence(ClipOpen), Now - OpenAt, 1.f);
    else if (CloseAt >= 0.0) Add(Out, Sequence(ClipClose), Now - CloseAt, 1.f);
  }
}
