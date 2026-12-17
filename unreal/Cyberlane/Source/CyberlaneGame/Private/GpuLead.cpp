// How far the CPU may run ahead of the graphics card, and why: Game.md section 4.2.
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "RHICommandList.h"
#include "RHIResources.h"
#include "RenderingThread.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneGpuLead, Log, All);

namespace {
constexpr int32 kMaxLead = 4;

TAutoConsoleVariable<int32> CVarGpuLead(TEXT("Cyberlane.GpuLead"), 2,
                                        TEXT("Render frames the CPU may run ahead of the graphics card (1 to 4); 0 leaves it unbounded, as the engine does without a swap chain."),
                                        ECVF_RenderThreadSafe);

struct FGpuLead {
  FGPUFenceRHIRef Fences[kMaxLead + 1];
  uint64 Frame = 0;
  int32 Waits = 0;
  double WaitSeconds = 0.0;
};

FGpuLead Lead;
FDelegateHandle EndFrameHandle;

void EndFrame() {
  const int32 Frames = FMath::Clamp(CVarGpuLead.GetValueOnRenderThread(), 0, kMaxLead);
  if (Frames == 0) return;
  FRHICommandListImmediate& RHICmdList = FRHICommandListImmediate::Get();
  const int32 Slots = kMaxLead + 1;
  // The slot of this frame held the fence of a frame further back than any lead allows: passed already.
  FGPUFenceRHIRef& Mine = Lead.Fences[Lead.Frame % Slots];
  if (!Mine) Mine = RHICreateGPUFence(TEXT("CyberlaneGpuLead"));
  Mine->Clear();
  RHICmdList.WriteGPUFence(Mine);
  // The fence of the frame `Frames` back.
  if (Lead.Frame >= static_cast<uint64>(Frames)) {
    if (FRHIGPUFence* Back = Lead.Fences[(Lead.Frame - Frames) % Slots]) {
      if (!Back->Poll()) {
        const double Began = FPlatformTime::Seconds();
        // Its write must have reached the card before the wait can end.
        if (Back->NumPendingWriteCommands.GetValue() != 0) RHICmdList.ImmediateFlush(EImmediateFlushType::FlushRHIThread);
        Back->Wait(RHICmdList, FRHIGPUMask::GPU0());
        Lead.WaitSeconds += FPlatformTime::Seconds() - Began;
        ++Lead.Waits;
      }
    }
  }
  // How often the render thread waited for the card, said once per 3600 frames (about a minute of play).
  if (++Lead.Frame % 3600 == 0) {
    UE_LOG(LogCyberlaneGpuLead, Display, TEXT("CYBERLANE gpu lead %d: waited for the card in %d of 3600 frames, %.2f ms each"), Frames, Lead.Waits,
           Lead.Waits ? Lead.WaitSeconds / Lead.Waits * 1000.0 : 0.0);
    Lead.Waits = 0;
    Lead.WaitSeconds = 0.0;
  }
}

void Shutdown() {
  // Release RHI fences before RHIExit tears down the graphics device.
  FCoreDelegates::OnEndFrameRT.Remove(EndFrameHandle);
  EndFrameHandle.Reset();
  for (FGPUFenceRHIRef& Fence : Lead.Fences) Fence.SafeRelease();
}

FDelayedAutoRegisterHelper GRegisterGpuLead(EDelayedRegisterRunPhase::EndOfEngineInit, [] {
  if (!FApp::CanEverRender()) return;
  EndFrameHandle = FCoreDelegates::OnEndFrameRT.AddStatic(&EndFrame);
  FCoreDelegates::OnPreExit.AddStatic(&Shutdown);
});
}  // namespace
