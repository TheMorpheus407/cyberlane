#pragma once
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "CoreMinimal.h"
#include "CyberlaneStreamClient.h"
#include "client/view/client.h"

/**
 * A stand-in for the client object that walks the screens the real client walks, so that the game's flow, its
 * loading and its input can be built and checked before native/client exists:
 *
 *   Boot -> Home -(QuickPlay, RoomStart)-> Loading (waits for LoadingProgress::ready, then the countdown of
 *   three seconds: the common start of protocol 9) -> Match -(the recording ends, or LeaveMatch)-> Result
 *   -(LeaveMatch, RoomLeave)-> Home
 *
 * The match itself is a recorded one (FCyberlaneStreamClient) or, without a recording, an empty map. It keeps the
 * settings the engine side reads (the key bindings of keybindings.ts, edge pan, camera lock, pan speed, screen
 * shake) and answers KeyBind and SettingSet as the real client does. It sends nothing anywhere.
 */
class FCyberlaneFlowClient final : public cl::view::Client {
public:
  /** `Stream` may be null. `bStartInMatch`: no menu and no loading (stills of fixed moments). */
  explicit FCyberlaneFlowClient(std::unique_ptr<FCyberlaneStreamClient> InStream, bool bStartInMatch = false);

  virtual const cl::view::Frame& advance(double Seconds) override;
  virtual const cl::view::Frame& frame() const override { return Out; }
  virtual void send(const cl::view::Intent& Intent) override;

  FCyberlaneStreamClient* Stream() const { return Recorded.get(); }
  /** Seconds the countdown lasts (loading.ts DEFAULT_LOADING.countdownMs). */
  static constexpr double CountdownSeconds = 3.0;

private:
  struct FSetting {
    std::string Id, Category, Label, Key, ValueText;
    cl::view::SettingKind Kind = cl::view::SettingKind::Toggle;
    bool bOn = false, bShift = false;
    float Value = 0.f, Min = 0.f, Max = 1.f, Step = 0.f;
  };
  void AddKey(const char* Id, const char* Key, bool bShift = false);
  void AddToggle(const char* Id, bool bOn);
  FSetting* Find(const std::string& Id);
  void Enter(cl::view::Screen Screen);
  void Publish();

  std::unique_ptr<FCyberlaneStreamClient> Recorded;
  cl::view::Frame Out;
  cl::view::Screen Screen = cl::view::Screen::Boot;
  double Wall = 0.0, EnteredAt = 0.0, CountdownEndsAt = 0.0;
  cl::view::LoadingProgress Progress;
  bool bLeaveAsked = false;

  std::deque<FSetting> Stored;
  std::vector<cl::view::Setting> SettingRows;
  std::vector<cl::view::LoadingSeat> SeatRows;
  std::vector<std::string> SeatLabels;
  std::string Status;
};
