#pragma once
#include <memory>

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "client/view/client.h"
#include "CyberlaneClientSubsystem.generated.h"

/**
 * Owns the one client object (cl::view::Client) for the life of the game instance: across the menu, the map of a
 * match and back. Nothing else in Unreal makes or keeps a client; UCyberlaneMatchSubsystem borrows it each frame.
 *
 * Which client (Private/Client/ClientSubsystem.cpp): the real one of native/client when the game links it; until
 * then, and for a recorded match (-CyberlaneReplay=<file>), the flow stand-in of Private/Replay, which walks the
 * same screens. A still (-CyberlaneShot without a replay) has no client at all.
 */
UCLASS()
class CYBERLANEGAME_API UCyberlaneClientSubsystem : public UGameInstanceSubsystem {
  GENERATED_BODY()
public:
  virtual void Initialize(FSubsystemCollectionBase& Collection) override;
  virtual void Deinitialize() override;

  bool HasClient() const { return Client != nullptr; }
  cl::view::Client* Get() const { return Client.get(); }
  /** The frame of the last advance; only while HasClient(). */
  const cl::view::Frame& Frame() const { return Client->frame(); }
  /** Something the player did. Logged as "CYBERLANE intent ..." with -CyberlaneLogIntents; reaches the client at once. */
  void Send(const cl::view::Intent& Intent);
  /** A test or a tool puts its own client in. */
  void UseClient(std::unique_ptr<cl::view::Client> InClient);
  /** How many intents were sent since the start (the checks count them). */
  int32 NumSent() const { return Sent; }
  /** The recorded match the stand-in plays, or nullptr (stills of fixed moments seek in it). */
  class FCyberlaneStreamClient* Recorded() const { return RecordedMatch; }

private:
  std::unique_ptr<cl::view::Client> Client;
  class FCyberlaneStreamClient* RecordedMatch = nullptr;
  bool bLog = false;
  int32 Sent = 0;
  FString LastQuiet;
};
