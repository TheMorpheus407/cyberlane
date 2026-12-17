/** World audio subsystem for Cyberlane. Design: docs/unreal/modules/Audio.md, section 3. Browser files: none. */
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/Function.h"
#include "client/view/frame.h"
#include "client/view/intents.h"
#include "CyberlaneAudioSubsystem.generated.h"

/** Plays sound, music, voices and the announcer from the frame's beats. */
UCLASS()
class CYBERLANEAUDIO_API UCyberlaneAudioSubsystem : public UWorldSubsystem {
  GENERATED_BODY()
public:
  /** CyberlaneGame calls this once per drawn frame after advancing the client and setting the listener,
   * in the order World, Figures, Fx, Audio, UI. The frame and its events are valid only during the call. */
  void ApplyFrame(const cl::view::Frame& Frame);

  /** Stores the camera's ground focus in map metres, its zoom factor (camera distance divided by 24) and how much
   * wider than 16:9 the view is (aspect / (16/9); 1 for 16:9 and narrower). The client's logic gets the same three
   * as the intent CameraFocus, so that it starts what is heard here. */
  void SetListener(const FVector2D& FocusMetres, float Zoom, float Width = 1.f);

  /** Stores the callback CyberlaneGame supplies once to send speech and dropped-voice intents to the client. */
  void SetSend(TFunction<void(const cl::view::Intent&)> Send);

  /** Reports completed and total sound counts to the loading screen. Both are zero before the first frame. */
  void PreloadProgress(int32& OutDone, int32& OutTotal) const;

  /** Releases this world's audio parts. */
  virtual void Deinitialize() override;

protected:
  /** Supports Game and PIE worlds only. */
  virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
  /** This world's audio state, created on the first ApplyFrame, SetListener or SetSend. */
  struct FCyberlaneAudioParts* Parts = nullptr;
};
