#include "CyberlaneFlowClient.h"

using namespace cl::view;

FCyberlaneFlowClient::FCyberlaneFlowClient(std::unique_ptr<FCyberlaneStreamClient> InStream, bool bStartInMatch)
  : Recorded(std::move(InStream)) {
  // The defaults of packages/client/src/keybindings.ts, by physical key.
  static const char* Row1[] = {"KeyQ", "KeyW", "KeyE", "KeyR", "KeyD", "KeyF"};
  static const char* Row2[] = {"Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6"};
  AddKey("attackMove", "KeyA");
  AddKey("stop", "KeyS");
  AddKey("shop", "KeyP");
  AddKey("uplink", "KeyB");
  AddKey("pauseScripts", "KeyX");
  AddKey("scoreboard", "Tab");
  AddKey("cameraCenter", "Space");
  AddKey("cameraLock", "KeyY");
  AddKey("panUp", "ArrowUp");
  AddKey("panDown", "ArrowDown");
  AddKey("panLeft", "ArrowLeft");
  AddKey("panRight", "ArrowRight");
  AddKey("menu", "Escape");
  for (int Layer = 0; Layer < 2; ++Layer) {
    for (int I = 0; I < 6; ++I) AddKey(("program" + std::to_string(Layer * 12 + I + 1)).c_str(), Row1[I], Layer == 1);
    for (int I = 0; I < 6; ++I) AddKey(("program" + std::to_string(Layer * 12 + I + 7)).c_str(), Row2[I], Layer == 1);
  }
  AddToggle("edgePan", true);
  AddToggle("mouseCapture", true);
  AddToggle("cameraLocked", false);
  AddToggle("screenShake", true);
  AddToggle("attackMoveClick", true);
  AddToggle("reducedMotion", false);
  FSetting Pan;
  Pan.Id = "panSpeed"; Pan.Category = "input"; Pan.Label = "Pan speed"; Pan.Kind = SettingKind::Slider;
  Pan.Value = 36.f; Pan.Min = 12.f; Pan.Max = 72.f; Pan.Step = 1.f; Pan.ValueText = "36";
  Stored.push_back(Pan);
  Enter(bStartInMatch ? Screen::Match : Screen::Boot);
  Publish();
}

void FCyberlaneFlowClient::AddKey(const char* Id, const char* Key, bool bShift) {
  FSetting S;
  S.Id = Id; S.Category = "keys"; S.Label = Id; S.Kind = SettingKind::Key; S.Key = Key; S.bShift = bShift;
  Stored.push_back(S);
}

void FCyberlaneFlowClient::AddToggle(const char* Id, bool bOn) {
  FSetting S;
  S.Id = Id; S.Category = "input"; S.Label = Id; S.Kind = SettingKind::Toggle; S.bOn = bOn;
  Stored.push_back(S);
}

FCyberlaneFlowClient::FSetting* FCyberlaneFlowClient::Find(const std::string& Id) {
  for (FSetting& S : Stored) if (S.Id == Id) return &S;
  return nullptr;
}

void FCyberlaneFlowClient::Enter(cl::view::Screen Next) {
  Screen = Next;
  EnteredAt = Wall;
  bLeaveAsked = false;
  if (Next == Screen::Loading) {
    Progress = LoadingProgress{};
    CountdownEndsAt = 0.0;
  }
  if (Next == Screen::Match && Recorded && Recorded->Now() >= Recorded->Duration() - 0.01) Recorded->Seek(0.0);
}

void FCyberlaneFlowClient::send(const Intent& Value) {
  if (std::holds_alternative<QuickPlay>(Value) || std::holds_alternative<RoomStart>(Value)) {
    if (Screen == Screen::Home || Screen == Screen::Room) {
      if (Recorded) Recorded->Seek(0.0);
      Enter(Screen::Loading);
    }
  } else if (const LoadingProgress* P = std::get_if<LoadingProgress>(&Value)) {
    Progress = *P;
  } else if (std::holds_alternative<LeaveMatch>(Value) || std::holds_alternative<RoomLeave>(Value)) {
    bLeaveAsked = true;
  } else if (const KeyBind* Bind = std::get_if<KeyBind>(&Value)) {
    // keybindings.ts rebind: the action that held the key takes the old one.
    FSetting* Target = Find(Bind->action);
    if (Target && Target->Kind == SettingKind::Key) {
      for (FSetting& Other : Stored) {
        if (&Other != Target && Other.Kind == SettingKind::Key && Other.Key == Bind->key && Other.bShift == Bind->shift) {
          Other.Key = Target->Key;
          Other.bShift = Target->bShift;
        }
      }
      Target->Key = Bind->key;
      Target->bShift = Bind->shift;
    }
  } else if (const SettingSet* Set = std::get_if<SettingSet>(&Value)) {
    if (FSetting* Target = Find(Set->id)) {
      if (Target->Kind == SettingKind::Toggle) Target->bOn = Set->on;
      if (Target->Kind == SettingKind::Slider) {
        Target->Value = std::min(Target->Max, std::max(Target->Min, Set->value));
        Target->ValueText = std::to_string(static_cast<int>(Target->Value + 0.5f));
      }
    }
  } else if (Recorded && Screen == Screen::Match) {
    Recorded->send(Value);
  }
}

const Frame& FCyberlaneFlowClient::advance(double Seconds) {
  Wall += Seconds;
  switch (Screen) {
    case Screen::Boot:
      if (Wall - EnteredAt >= 0.3) Enter(Screen::Home);
      break;
    case Screen::Loading:
      if (CountdownEndsAt <= 0.0 && Progress.ready) CountdownEndsAt = Wall + CountdownSeconds;
      if (CountdownEndsAt > 0.0 && Wall >= CountdownEndsAt) Enter(Screen::Match);
      break;
    case Screen::Match:
      if (Recorded) {
        Recorded->advance(Seconds);
        if (Recorded->Now() >= Recorded->Duration() - 0.01) Enter(Screen::Result);
      }
      if (bLeaveAsked) Enter(Screen::Result);
      break;
    case Screen::Result:
      if (bLeaveAsked) Enter(Screen::Home);
      break;
    default:
      break;
  }
  Publish();
  Out.delta = Seconds;
  return Out;
}

void FCyberlaneFlowClient::Publish() {
  const bool bInMatch = Screen == Screen::Match || Screen == Screen::Result;
  if (Recorded && (bInMatch || Screen == Screen::Loading)) Out = Recorded->frame();
  else Out = Frame{};
  Out.screen = Screen;
  if (!bInMatch) {
    // Before the common start nothing of the match is drawn; the map is known, so that the world can be built.
    Out.entities = {};
    Out.structures = {};
    Out.now = 0;
  }
  if (!Recorded && (bInMatch || Screen == Screen::Loading)) {
    Out.map.id = "district";
    Out.map.mode = "1v1";
    Out.map.width = 240.f;
    Out.map.height = 150.f;
  }

  SettingRows.clear();
  for (const FSetting& S : Stored) {
    Setting Row;
    Row.id = S.Id; Row.category = S.Category; Row.label = S.Label; Row.kind = S.Kind;
    Row.on = S.bOn; Row.value = S.Value; Row.min = S.Min; Row.max = S.Max; Row.step = S.Step;
    Row.valueText = S.ValueText; Row.key = S.Key; Row.shift = S.bShift;
    SettingRows.push_back(Row);
  }
  Out.settings.settings = SettingRows;

  SeatRows.clear();
  SeatLabels.clear();
  if (Screen == Screen::Loading) {
    // The drawing side's own measure of the whole when it gives one (ScreenFlow.cpp), as the session takes it.
    const float Own = Progress.ready ? 1.f : Progress.share >= 0.f ? FMath::Min(0.99f, Progress.share)
      : 0.25f * (Progress.modelsTotal > 0 ? static_cast<float>(Progress.modelsDone) / Progress.modelsTotal : 0.f) + 0.5f * Progress.built + 0.25f * Progress.warm;
    SeatLabels.reserve(Out.players.size() + 1);
    for (const Player& P : Out.players) {
      LoadingSeat Seat;
      Seat.seat = P.seat; Seat.name = P.name; Seat.figure = P.figure; Seat.team = P.team; Seat.relation = P.relation;
      Seat.own = P.relation == Relation::Self;
      Seat.bot = !Seat.own;
      Seat.progress = Seat.own ? Own : 1.f;
      Seat.ready = Seat.own ? Progress.ready : true;
      SeatLabels.push_back(Seat.bot ? "Bot" : Seat.ready ? "Ready" : std::to_string(static_cast<int>(Own * 100.f)) + " %");
      Seat.label = SeatLabels.back();
      SeatRows.push_back(Seat);
    }
    Out.loading.phase = CountdownEndsAt > 0.0 ? LoadingPhase::Countdown : LoadingPhase::Loading;
    Out.loading.map = Out.map.id;
    Out.loading.mapName = Out.map.id;
    Out.loading.mode = Out.map.mode;
    Out.loading.seats = SeatRows;
    // The loading screen has its own clock: `now` is that clock here, and the countdown ends on it.
    Out.now = Wall;
    Out.loading.countdownEndsAt = CountdownEndsAt;
    Status = CountdownEndsAt > 0.0 ? "Everybody is in" : Progress.built < 1.f ? "building the world" : "warming up";
    Out.loading.status = Status;
  }
  if (Screen == Screen::Result) {
    Out.result.shown = true;
    Out.result.title = "Match over";
    Out.result.winnerLine = "the recording ended";
  }
}
