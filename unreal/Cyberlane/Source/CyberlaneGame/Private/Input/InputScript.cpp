#include "InputScript.h"
#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Input/HittestGrid.h"
#include "CyberlaneCameraRig.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneWorldSubsystem.h"
#include "Engine/World.h"
#include "HAL/PlatformProcess.h"
#include "MatchInput.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneScript, Log, All);

using namespace cl::view;

FCyberlaneInputScript::~FCyberlaneInputScript() {
  if (CaptureHandle.IsValid()) {
    UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHandle);
    CaptureHandle.Reset();
  }
  if (PendingSaves.IsValid()) {
    for (int32 Wait = 0; Wait < 200 && PendingSaves->Load() > 0; ++Wait) FPlatformProcess::Sleep(0.02f);
  }
}

namespace {
TSharedPtr<SWindow> GameWindow() {
  return GEngine && GEngine->GameViewport && FSlateApplication::IsInitialized() ? GEngine->GameViewport->GetWindow() : nullptr;
}

/** The widgets under a pixel of the view, the way the pointer finds them (with the disabled ones, if asked). */
FWidgetPath PathAt(SWindow& Window, const FVector2D& At, bool bWithDisabled = false) {
  FSlateApplication& Slate = FSlateApplication::Get();
  const FVector2D Desktop = Window.GetPositionInScreen() + At;
  FWidgetPath Path = Slate.LocateWindowUnderMouse(Desktop, Slate.GetInteractiveTopLevelWindows(), bWithDisabled, 0);
  // A game without a screen has a window the application does not find under the pointer: its own grid answers.
  if (!Path.IsValid()) Path = FWidgetPath(Window.GetHittestGrid().GetBubblePath(Desktop, 0.f, bWithDisabled, 0));
  return Path;
}

/**
 * A left click at a pixel of the view through the engine's own input path, the way a mouse takes: move, press,
 * release, routed by the application to the widget under the pixel. Returns the type of that widget.
 */
FString ClickAt(SWindow& Window, const FVector2D& At) {
  FSlateApplication& Slate = FSlateApplication::Get();
  const FVector2D Desktop = Window.GetPositionInScreen() + At;
  FWidgetPath Path = PathAt(Window, At);
  Slate.SetCursorPos(Desktop);
  Slate.RoutePointerMoveEvent(Path, FPointerEvent(0, FSlateApplication::CursorPointerIndex, Desktop, Desktop, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState()), false);
  TSet<FKey> Held;
  Held.Add(EKeys::LeftMouseButton);
  Slate.RoutePointerDownEvent(Path, FPointerEvent(0, FSlateApplication::CursorPointerIndex, Desktop, Desktop, Held, EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
  Slate.RoutePointerUpEvent(Path, FPointerEvent(0, FSlateApplication::CursorPointerIndex, Desktop, Desktop, TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
  return Path.IsValid() ? Path.GetLastWidget()->GetTypeAsString() : FString(TEXT("nothing"));
}

/**
 * Every shown text block that reads Label (case ignored: the interface shows some labels in upper case), each with
 * the nearest control around it (a button or a tile), depth first in the order the widgets are listed.
 */
void FindLabelled(const TSharedRef<SWidget>& Widget, const FString& Label, const TSharedPtr<SWidget>& Around, TArray<TSharedRef<SWidget>>& Found) {
  if (!Widget->GetVisibility().IsVisible()) return;
  TSharedPtr<SWidget> Control = Around;
  const FString Type = Widget->GetTypeAsString();
  if (Type.Contains(TEXT("Button")) || Type.Contains(TEXT("Tile")) || Type.Contains(TEXT("Check"))) Control = Widget;
  if (Widget->GetType() == FName(TEXT("STextBlock")) && static_cast<const STextBlock&>(Widget.Get()).GetText().ToString().Equals(Label, ESearchCase::IgnoreCase)) {
    Found.Add(Control.IsValid() ? Control.ToSharedRef() : Widget);
    return;
  }
  FChildren* Children = Widget->GetChildren();
  for (int32 I = 0; Children && I < Children->Num(); ++I) FindLabelled(Children->GetChildAt(I), Label, Control, Found);
}

/** The shown widget with that tag (the shop's step buttons carry their row's key and their sign), or none. */
TSharedPtr<SWidget> FindTagged(const TSharedRef<SWidget>& Widget, const FName& Tag) {
  if (!Widget->GetVisibility().IsVisible()) return nullptr;
  if (Widget->GetTag() == Tag) return Widget;
  FChildren* Children = Widget->GetChildren();
  for (int32 I = 0; Children && I < Children->Num(); ++I)
    if (TSharedPtr<SWidget> Found = FindTagged(Children->GetChildAt(I), Tag)) return Found;
  return nullptr;
}
}  // namespace
bool FCyberlaneInputScript::Load(const FString& File) {
  TArray<FString> Raw;
  if (!FFileHelper::LoadFileToStringArray(Raw, *File)) return false;
  for (const FString& Text : Raw) {
    FLine Line;
    Text.TrimStartAndEnd().ParseIntoArrayWS(Line.Words);
    if (Line.Words.Num() < 2 || Line.Words[0].StartsWith(TEXT("#"))) continue;
    Line.At = FCString::Atod(*Line.Words[0]);
    Line.Words.RemoveAt(0);
    Lines.Add(MoveTemp(Line));
  }
  return Lines.Num() > 0;
}

bool FCyberlaneInputScript::Run(double DeltaSeconds, const Frame& Frame, FCyberlaneMatchInput& Input, ACyberlaneCameraRig& Rig,
                                const UCyberlaneFiguresSubsystem& Figures, const FVector2D& ViewSize, const FString& ShotFile,
                                TFunctionRef<void(const cl::view::Intent&)> Send) {
  Clock += DeltaSeconds;
  ++SpanFrames;
  SpanSeconds += DeltaSeconds;
  SpanWorst = FMath::Max(SpanWorst, DeltaSeconds);
  SpanSlow += DeltaSeconds > 0.1 ? 1 : 0;
  bool bGoOn = true;
  // A match ends when it ends: once the result shows, the lines still waiting for their time before the next
  // `wait result` are left out, so that what follows it runs from the result's first frame.
  if (Frame.result.shown) {
    for (int32 Index = Next; Index < Lines.Num(); ++Index) {
      const TArray<FString>& Words = Lines[Index].Words;
      if (Words[0] != TEXT("wait") || Words.Num() < 2 || Words[1] != TEXT("result")) continue;
      if (Index > Next) {
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: the result shows, %d lines left out"), Index - Next);
        Next = Index;
        Clock = Lines[Index].At;
      }
      break;
    }
  }
  while (Next < Lines.Num() && Lines[Next].At <= Clock) {
    const TArray<FString>& W = Lines[Next].Words;
    const FString& Command = W[0];
    if (Command == TEXT("wait") && W.Num() >= 3 && W[1] == TEXT("clock")) {
      // `clock <seconds>`: the frame's clock (the match's seconds) has reached that time. The script's own clock counts
      // the frames' time and falls behind the match's when frames are slow (a still, a full card).
      if (Frame.now < FCString::Atod(*W[2])) break;
      Clock = 0.0;
    } else if (Command == TEXT("wait") && W.Num() >= 3 && W[1] == TEXT("humans")) {
      // `humans <n>`: the room shows at least that many seated humans (a host waits for its guests).
      int32 Humans = 0;
      for (const cl::view::RoomTeam& Team : Frame.room.teams) {
        for (const cl::view::RoomSeat& Seat : Team.seats) Humans += Seat.empty ? 0 : 1;
      }
      if (Frame.screen != Screen::Room || Humans < FCString::Atoi(*W[2])) break;
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: %d humans sit in the room"), Humans);
      Clock = 0.0;
    } else if (Command == TEXT("wait") && W.Num() >= 3 && W[1] == TEXT("lan")) {
      // `lan off|starting|hosting|joining|joined|notice|error`: the game in the local network has reached that state,
      // or the menu shows a notice or an error about it.
      // Words after `notice` or `error` must stand in that text (a second error is not taken for the first).
      const cl::view::LanState State = Frame.lan.state;
      const FString Part = W.Num() >= 4 ? FString::Join(TArrayView<const FString>(W).RightChop(3), TEXT(" ")) : FString();
      const auto Says = [&Part](cl::view::Text Text) {
        return !Text.empty() && (Part.IsEmpty() || FString(UTF8_TO_TCHAR(std::string(Text).c_str())).Contains(Part));
      };
      const bool bThere = W[2] == TEXT("notice")   ? Says(Frame.lan.notice)
                          : W[2] == TEXT("error")   ? Says(Frame.lan.error)
                          : W[2] == TEXT("off")     ? State == cl::view::LanState::Off
                          : W[2] == TEXT("hosting") ? State == cl::view::LanState::Hosting
                          : W[2] == TEXT("joining") ? State == cl::view::LanState::Joining
                          : W[2] == TEXT("joined")  ? State == cl::view::LanState::Joined
                                                    : State == cl::view::LanState::Starting;
      if (!bThere) break;
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: lan %s (address \"%s\", notice \"%s\", error \"%s\", %d games heard)"), *W[2],
             UTF8_TO_TCHAR(std::string(Frame.lan.hostAddress).c_str()), UTF8_TO_TCHAR(std::string(Frame.lan.notice).c_str()),
             UTF8_TO_TCHAR(std::string(Frame.lan.error).c_str()), static_cast<int32>(Frame.lan.games.size()));
      Clock = 0.0;
    } else if (Command == TEXT("wait") && W.Num() >= 2 && W[1] == TEXT("connected")) {
      // `connected`: the client's connection is open. A still can stall the game for longer than the server waits
      // for a sign of life; what the script does next would fall into the reconnect.
      if (!Frame.connected) break;
      Clock = 0.0;
    } else if (Command == TEXT("wait") && W.Num() >= 3 && W[1] == TEXT("games")) {
      // `games <n>`: the menu lists at least that many games heard in the local network.
      if (static_cast<int32>(Frame.lan.games.size()) < FCString::Atoi(*W[2])) break;
      for (const cl::view::LanGame& Game : Frame.lan.games)
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: game heard: %s at %s (%s)"), UTF8_TO_TCHAR(std::string(Game.name).c_str()),
               UTF8_TO_TCHAR(std::string(Game.address).c_str()), UTF8_TO_TCHAR(std::string(Game.line).c_str()));
      Clock = 0.0;
    } else if (Command == TEXT("wait")) {
      // `countdown`: the server counts down to the match clock (a phase of the loading).
      const bool bCountdown = W.Num() >= 2 && W[1] == TEXT("countdown");
      const Screen Wanted = W.Num() < 2              ? Screen::Match
                            : W[1] == TEXT("home")    ? Screen::Home
                            : W[1] == TEXT("room")    ? Screen::Room
                            : W[1] == TEXT("loading") || bCountdown ? Screen::Loading
                            : W[1] == TEXT("result")  ? Screen::Result
                                                      : Screen::Match;
      const bool bResult = Wanted == Screen::Result && Frame.result.shown;
      if (!bResult && (Frame.screen != Wanted || (bCountdown && Frame.loading.phase != LoadingPhase::Countdown))) break;
      Clock = 0.0;
    } else if (Command == TEXT("key") && W.Num() >= 3) {
      const FKey Key{FName(*W[1])};
      if (!Key.IsValid()) UE_LOG(LogCyberlaneScript, Error, TEXT("CYBERLANE script: no key named %s"), *W[1]);
      if (W[2] != TEXT("up")) Input.Key(Key, true);
      if (W[2] != TEXT("down")) Input.Key(Key, false);
    } else if (Command == TEXT("ground") && W.Num() >= 3) {
      bInside = Rig.ToScreen(FCString::Atod(*W[1]), 0.0, FCString::Atod(*W[2]), ViewSize.X, ViewSize.Y, Pixel);
    } else if (Command == TEXT("pixel") && W.Num() >= 3) {
      const double X = FCString::Atod(*W[1]), Y = FCString::Atod(*W[2]);
      Pixel = FVector2D(X < 0 ? ViewSize.X + X : X, Y < 0 ? ViewSize.Y + Y : Y);
      bInside = true;
    } else if (Command == TEXT("over") && W.Num() >= 2 && W[1] != TEXT("enemy") && W[1] != TEXT("ally") && W[1] != TEXT("structure") && W[1] != TEXT("self")) {
      // A body by its subtype (vendor, hounds, melee, a figure id): the nearest listed one to the view's middle that
      // is not the own Operative and not dead, the pointer over its middle (0.6 m above its map point).
      const cl::view::Entity* Best = nullptr;
      double BestDistance = 1e18;
      for (const cl::view::Entity& Body : Frame.entities) {
        if (Body.relation == Relation::Self || Body.action.kind == ActionKind::Dead || FString(UTF8_TO_TCHAR(std::string(Body.subtype).c_str())) != W[1]) continue;
        const double Distance = FVector2D::DistSquared(FVector2D(Body.pos.x, Body.pos.y), FVector2D(Rig.FocusX, Rig.FocusY));
        if (Distance < BestDistance) {
          BestDistance = Distance;
          Best = &Body;
        }
      }
      if (Best) {
        bInside = Rig.ToScreen(Best->pos.x, 0.6, Best->pos.y, ViewSize.X, ViewSize.Y, Pixel);
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: pointer over %s %d at %.1f/%.1f (pixel %.0f,%.0f)"), *W[1], Best->id, Best->pos.x, Best->pos.y, Pixel.X, Pixel.Y);
      } else {
        UE_LOG(LogCyberlaneScript, Warning, TEXT("CYBERLANE script: no %s in the frame"), *W[1]);
      }
    } else if (Command == TEXT("over") && W.Num() >= 2) {
      FVector2D At;
      int32 Id = -1;
      const int32 What = W[1] == TEXT("enemy") ? 0 : W[1] == TEXT("ally") ? 1 : W[1] == TEXT("structure") ? 2 : 3;
      if (Figures.Nearest(What, FVector2D(Rig.FocusX, Rig.FocusY), At, Id)) {
        bInside = Rig.ToScreen(At.X, 0.0, At.Y, ViewSize.X, ViewSize.Y, Pixel);
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: pointer over %s %d at %.1f/%.1f"), *W[1], Id, At.X, At.Y);
      } else {
        UE_LOG(LogCyberlaneScript, Warning, TEXT("CYBERLANE script: no %s in the frame"), *W[1]);
      }
    } else if (Command == TEXT("beside") && W.Num() >= 3) {
      // The pointer over the ground beside the own Operative (metres east and south of it).
      FVector2D At;
      int32 Id = -1;
      if (Figures.Nearest(3, FVector2D(Rig.FocusX, Rig.FocusY), At, Id)) {
        // A narrower view shows less ground: there the point moves towards the Operative until the view has it.
        const FVector2D Own = At;
        FVector2D Beside(FCString::Atod(*W[1]), FCString::Atod(*W[2]));
        for (int32 Try = 0; Try < 20; ++Try, Beside *= 0.9) {
          At = Own + Beside;
          bInside = Rig.ToScreen(At.X, 0.0, At.Y, ViewSize.X, ViewSize.Y, Pixel);
          if (bInside) break;
        }
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: pointer beside the own Operative %d at %.1f/%.1f"), Id, At.X, At.Y);
      } else {
        UE_LOG(LogCyberlaneScript, Warning, TEXT("CYBERLANE script: the own Operative is not in the frame"));
      }
    } else if (Command == TEXT("wheel") && W.Num() >= 2) {
      Input.Wheel(FCString::Atof(*W[1]));
    } else if (Command == TEXT("look") && W.Num() >= 2) {
      if (W[1] == TEXT("off")) {
        bLookFight = false;
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE look: off, focus %.1f/%.1f"), Rig.FocusX, Rig.FocusY);
      } else if (W[1] == TEXT("fight") && W.Num() >= 4) {
        if (!bLookFight) Fight = W.Num() >= 6 ? FVector2D(FCString::Atod(*W[4]), FCString::Atod(*W[5])) : FVector2D(Rig.FocusX, Rig.FocusY);
        FightOffset = FVector2D(-FCString::Atod(*W[2]), -FCString::Atod(*W[3]));
        bLookFight = true;
        FightLogAt = 0.0;
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE look: the fight %s m east and %s m south of the focus"), *W[2], *W[3]);
      } else if (W.Num() >= 3) {
        bLookFight = false;
        Rig.JumpTo(FCString::Atod(*W[1]), FCString::Atod(*W[2]));
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE look: focus %.1f/%.1f"), Rig.FocusX, Rig.FocusY);
      }
    } else if (Command == TEXT("shot") && W.Num() >= 2 && !ShotFile.IsEmpty()) {
      if (CaptureHandle.IsValid()) {
        UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHandle);
        CaptureHandle.Reset();
      }
      const FString File = FPaths::GetPath(ShotFile) / FString::Printf(TEXT("%s-%s.png"), *FPaths::GetBaseFilename(ShotFile), *W[1]);
      FScreenshotRequest::RequestScreenshot(File, true, false);
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: still %s (focus %.1f/%.1f, distance %.1f)"), *File, Rig.FocusX, Rig.FocusY, Rig.Distance);
    } else if (Command == TEXT("burst") && W.Num() >= 4 && !ShotFile.IsEmpty()) {
      BurstPrefix = FPaths::GetPath(ShotFile) / FString::Printf(TEXT("%s-%s"), *FPaths::GetBaseFilename(ShotFile), *W[1]);
      BurstEnd = Clock + FCString::Atod(*W[2]);
      BurstInterval = FMath::Max(0.01, FCString::Atod(*W[3]));
      BurstNext = Clock;
      BurstIndex = 0;
      if (!PendingSaves.IsValid()) PendingSaves = MakeShared<TAtomic<int32>>(0);
      if (!CaptureHandle.IsValid()) {
        CaptureHandle = UGameViewportClient::OnScreenshotCaptured().AddLambda(
          [this](int32 Width, int32 Height, const TArray<FColor>& Bitmap) {
            if (PendingBurstFile.IsEmpty() || Width <= 0 || Height <= 0 || Bitmap.Num() < Width * Height) return;
            FString TargetFile = MoveTemp(PendingBurstFile);
            TArray<FColor> Copy = Bitmap;
            TSharedPtr<TAtomic<int32>> Counter = PendingSaves;
            Counter->IncrementExchange();
            Async(EAsyncExecution::ThreadPool, [TargetFile = MoveTemp(TargetFile), Width, Height, Copy = MoveTemp(Copy), Counter]() {
              const FString Header = FString::Printf(TEXT("P6\n%d %d\n255\n"), Width, Height);
              FTCHARToUTF8 HeaderUtf8(*Header);
              TArray<uint8> Bytes;
              Bytes.SetNumUninitialized(HeaderUtf8.Length() + Width * Height * 3);
              FMemory::Memcpy(Bytes.GetData(), HeaderUtf8.Get(), HeaderUtf8.Length());
              uint8* Dst = Bytes.GetData() + HeaderUtf8.Length();
              const FColor* Src = Copy.GetData();
              const int32 Pixels = Width * Height;
              for (int32 I = 0; I < Pixels; ++I) {
                *Dst++ = Src[I].R;
                *Dst++ = Src[I].G;
                *Dst++ = Src[I].B;
              }
              FFileHelper::SaveArrayToFile(Bytes, *TargetFile);
              Counter->DecrementExchange();
            });
          });
      }
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: burst %s for %.2f s every %.3f s"), *BurstPrefix, BurstEnd - Clock, BurstInterval);
    } else if (Command == TEXT("say")) {
      FString Text;
      for (int32 I = 1; I < W.Num(); ++I) Text += W[I] + TEXT(" ");
      FVector2D Own = FVector2D::ZeroVector;
      int32 OwnId = -1;
      Figures.Nearest(3, FVector2D(Rig.FocusX, Rig.FocusY), Own, OwnId);
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: %s(focus %.1f/%.1f, distance %.1f, own Operative %d at %.2f/%.2f, match %.1f s)"), *Text, Rig.FocusX, Rig.FocusY, Rig.Distance, OwnId, Own.X, Own.Y, Frame.now);
      // Every human of the match as this side's frame has it: a game with several machines shows on each what the others do.
      FString Humans;
      for (const cl::view::Player& Player : Frame.players) {
        if (Player.bot) continue;
        const cl::view::Entity* Body = Frame.find(Player.entity);
        Humans += FString::Printf(TEXT(" [%s seat %d %s]"), UTF8_TO_TCHAR(std::string(Player.name).c_str()), static_cast<int32>(Player.seat),
                                  Body ? *FString::Printf(TEXT("at %.2f/%.2f"), Body->pos.x, Body->pos.y) : TEXT("not in the frame"));
      }
      if (!Humans.IsEmpty()) UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: humans:%s"), *Humans);
      // The own Operative's Integrity and whether the rules count it as at home (healing, shop).
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: own Integrity %.1f of %.1f, at home %d, can shop %d, alive %d"), Frame.self.integrity.value, Frame.self.integrity.max,
             Frame.self.inBase ? 1 : 0, Frame.self.canShop ? 1 : 0, Frame.self.alive ? 1 : 0);
      // The toast with its end and flag, and every filled slot's next charge (seconds from now; none when full).
      FString Slots;
      for (const cl::view::ProgramSlot& P : Frame.self.programs) {
        if (P.id.empty()) continue;
        Slots += FString::Printf(TEXT(" [%s %s charges %d/%d fill %.2f countdown '%s' next charge %s]"), UTF8_TO_TCHAR(std::string(P.key).c_str()),
                                 UTF8_TO_TCHAR(std::string(P.id).c_str()), P.charges, P.maxCharges, P.fill, UTF8_TO_TCHAR(std::string(P.chargeTime).c_str()),
                                 P.chargeReadyAt > 0 ? *FString::Printf(TEXT("in %.2f s"), P.chargeReadyAt - Frame.now) : TEXT("none"));
      }
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: toast '%s' shown %d, goes in %.2f s, bad %d; slots:%s"), UTF8_TO_TCHAR(std::string(Frame.hud.toast.text).c_str()),
             Frame.hud.toast.shown ? 1 : 0, Frame.hud.toast.shown ? Frame.hud.toast.until - Frame.now : 0.0, Frame.hud.toast.bad ? 1 : 0, *Slots);
      // The structures the frame lists: kind, side, place and Integrity.
      FString Built;
      for (const cl::view::Structure& S : Frame.structures) {
        Built += FString::Printf(TEXT(" [%s at %.1f/%.1f status %d vulnerable %d seen %d integrity %.0f/%.0f]"), UTF8_TO_TCHAR(std::string(S.mapId).c_str()), S.pos.x, S.pos.y,
                                 static_cast<int32>(S.status), S.vulnerable ? 1 : 0, S.visible ? 1 : 0, S.integrity, S.maxIntegrity);
      }
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: structures:%s"), *Built);
      // Who the frame lists: every Operative with its seat, side and place, and how many other bodies.
      FString Listed;
      int32 Others = 0;
      for (const cl::view::Entity& E : Frame.entities) {
        if (E.kind != cl::view::EntityKind::Operative) { ++Others; continue; }
        Listed += FString::Printf(TEXT(" [%d %s seat %d team %d relation %d at %.1f/%.1f presence %.2f action %d bar %d above %.2f]"), E.id, UTF8_TO_TCHAR(std::string(E.subtype).c_str()),
                                  static_cast<int32>(E.seat), static_cast<int32>(E.team), static_cast<int32>(E.relation), E.pos.x, E.pos.y, E.presence, static_cast<int32>(E.action.kind), E.bar.shown ? 1 : 0, E.bar.above);
      }
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: frame lists %d entities, %d structures, %d zones, %d programLooks; aim shown=%d slot=%d shape=%d range=%.1f width=%.2f angle=%.1fdeg radius=%.1f valid=%d; Operatives:%s; others %d"),
             static_cast<int32>(Frame.entities.size()), static_cast<int32>(Frame.structures.size()), static_cast<int32>(Frame.zones.size()),
             static_cast<int32>(Frame.programs.size()), Frame.self.aim.shown ? 1 : 0, Frame.self.aim.slot, static_cast<int32>(Frame.self.aim.shape),
             Frame.self.aim.range, Frame.self.aim.width, FMath::RadiansToDegrees(Frame.self.aim.angle), Frame.self.aim.radius,
             Frame.self.aim.valid ? 1 : 0, *Listed, Others);
    } else if (Command == TEXT("compare")) {
      // `compare <tag>`: what a match on several machines must agree on, one line per value group, to be laid beside
      // the same lines of the other machines' logs: the own Operative's meters, credits and charges (what only this
      // side is told), every human's body as this side's frame has it, and the scoreboard's rows while it is held.
      const FString Tag = W.Num() >= 2 ? W[1] : FString(TEXT("-"));
      const cl::view::Self& Me = Frame.self;
      FString Slots;
      for (const cl::view::ProgramSlot& P : Me.programs) {
        if (P.id.empty()) continue;
        Slots += FString::Printf(TEXT(" %s:%d/%d:%s"), UTF8_TO_TCHAR(std::string(P.id).c_str()), P.charges, P.maxCharges,
                                 P.chargeReadyAt > 0 ? *FString::Printf(TEXT("%.2f"), P.chargeReadyAt) : TEXT("-"));
      }
      UE_LOG(LogCyberlaneScript, Display,
             TEXT("CYBERLANE compare %s t=%.3f self seat=%d team=%d alive=%d respawnAt=%.2f integrity=%.1f/%.1f shield=%.1f bandwidth=%.1f/%.1f energy=%.1f/%.1f credits=%.1f price=%.0f connected=%d slots:%s"),
             *Tag, Frame.now, static_cast<int32>(Me.seat), static_cast<int32>(Me.team), Me.alive ? 1 : 0, Me.respawnAt, Me.integrity.value, Me.integrity.max, Me.shield,
             Me.bandwidth.value, Me.bandwidth.max, Me.energy.value, Me.energy.max, Me.credits, Me.buildPrice, Frame.connected ? 1 : 0, *Slots);
      for (const cl::view::Player& Player : Frame.players) {
        if (Player.bot) continue;
        const cl::view::Entity* Body = Frame.find(Player.entity);
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE compare %s t=%.3f human seat=%d name=%s figure=%s team=%d relation=%d %s"), *Tag, Frame.now,
               static_cast<int32>(Player.seat), UTF8_TO_TCHAR(std::string(Player.name).c_str()), UTF8_TO_TCHAR(std::string(Player.figure).c_str()),
               static_cast<int32>(Player.team), static_cast<int32>(Player.relation),
               Body ? *FString::Printf(TEXT("pos=%.2f/%.2f integrity=%.1f/%.1f shield=%.1f action=%d"), Body->pos.x, Body->pos.y, Body->integrity, Body->maxIntegrity,
                                       Body->shield, static_cast<int32>(Body->action.kind))
                    : TEXT("unseen"));
      }
      // The frames since the last `compare` of this script: how many, in what time, the longest, those over 100 ms.
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE compare %s t=%.3f frames=%d seconds=%.2f fps=%.1f worst=%.0fms over100ms=%d"), *Tag, Frame.now, SpanFrames, SpanSeconds,
             SpanSeconds > 0.0 ? SpanFrames / SpanSeconds : 0.0, SpanWorst * 1000.0, SpanSlow);
      SpanFrames = SpanSlow = 0;
      SpanSeconds = SpanWorst = 0.0;
      for (const cl::view::ScoreRow& Row : Frame.hud.scoreboard.rows) {
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE compare %s t=%.3f score seat=%d name=%s figure=%s relation=%d kda=%d/%d/%d lasthits=%d credits=%s price=%s"), *Tag,
               Frame.now, static_cast<int32>(Row.seat), UTF8_TO_TCHAR(std::string(Row.name).c_str()), UTF8_TO_TCHAR(std::string(Row.figure).c_str()),
               static_cast<int32>(Row.relation), Row.kills, Row.deaths, Row.assists, Row.lastHits, UTF8_TO_TCHAR(std::string(Row.credits).c_str()),
               UTF8_TO_TCHAR(std::string(Row.price).c_str()));
      }
    } else if (Command == TEXT("unload")) {
      // Takes the world down (as a change of map does); the next loading builds it again.
      Figures.GetWorld()->GetSubsystem<UCyberlaneWorldSubsystem>()->Unload();
    } else if (Command == TEXT("click") && W.Num() >= 3) {
      // A left click at a pixel of the view through the engine's own input path, the way a mouse takes: what a
      // widget of the interface gets (a button of the menu, a slot, a row of the shop). Negative counts from the
      // right or the bottom edge.
      const double X = FCString::Atod(*W[1]), Y = FCString::Atod(*W[2]);
      const FVector2D At(X < 0 ? ViewSize.X + X : X, Y < 0 ? ViewSize.Y + Y : Y);
      if (const TSharedPtr<SWindow> Window = GameWindow()) {
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: click at %.0f/%.0f on %s"), At.X, At.Y, *ClickAt(*Window, At));
      }
    } else if (Command == TEXT("press") && W.Num() >= 2) {
      // A click on the measured middle of the shown control labelled so (a button, a tile), wherever the layout put
      // it: the first such control the pointer can reach there. The log says where it was and whether it was enabled.
      const FString Label = FString::Join(TArrayView<const FString>(W).RightChop(1), TEXT(" "));
      if (const TSharedPtr<SWindow> Window = GameWindow()) {
        TArray<TSharedRef<SWidget>> Found;
        FindLabelled(Window.ToSharedRef(), Label, nullptr, Found);
        bool bPressed = false;
        for (const TSharedRef<SWidget>& Control : Found) {
          const FGeometry& Geometry = Control->GetTickSpaceGeometry();
          const FVector2D At = Geometry.GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5)) - Window->GetPositionInScreen();
          if (!PathAt(*Window, At, true).ContainsWidget(&Control.Get())) continue;
          const FVector2D Size = Geometry.GetAbsoluteSize();
          const bool bEnabled = Control->IsEnabled();
          UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: press \"%s\": %s at %.0f/%.0f, %.0f x %.0f px, %s; click on %s"), *Label,
                 *Control->GetTypeAsString(), At.X, At.Y, Size.X, Size.Y, bEnabled ? TEXT("enabled") : TEXT("disabled"), *ClickAt(*Window, At));
          bPressed = true;
          break;
        }
        if (!bPressed) UE_LOG(LogCyberlaneScript, Warning, TEXT("CYBERLANE script: press \"%s\": no shown control with that label (%d hidden)"), *Label, Found.Num());
      }
    } else if (Command == TEXT("type") && W.Num() >= 2) {
      // The text as typed characters into whatever holds the keyboard focus (a field clicked before), through the
      // engine's input path. `type` alone with `clear` first: `type clear` empties the field (select all, delete).
      FSlateApplication& Slate = FSlateApplication::Get();
      const FString Typed = FString::Join(TArrayView<const FString>(W).RightChop(1), TEXT(" "));
      if (Typed == TEXT("clear")) {
        const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
        Slate.ProcessKeyDownEvent(FKeyEvent(EKeys::A, Control, 0, false, 'a', 'A'));
        Slate.ProcessKeyUpEvent(FKeyEvent(EKeys::A, Control, 0, false, 'a', 'A'));
        Slate.ProcessKeyDownEvent(FKeyEvent(EKeys::Delete, FModifierKeysState(), 0, false, 0, 46));
        Slate.ProcessKeyUpEvent(FKeyEvent(EKeys::Delete, FModifierKeysState(), 0, false, 0, 46));
      } else {
        for (const TCHAR Character : Typed) Slate.ProcessKeyCharEvent(FCharacterEvent(Character, FModifierKeysState(), 0, false));
      }
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: typed \"%s\""), *Typed);
    } else if (Command == TEXT("field") && W.Num() >= 2) {
      // A click into the first shown text field whose hint reads so (a field has no label of its own to press).
      const FString Hint = FString::Join(TArrayView<const FString>(W).RightChop(1), TEXT(" "));
      if (const TSharedPtr<SWindow> Window = GameWindow()) {
        TArray<TSharedRef<SWidget>> Found;
        FindLabelled(Window.ToSharedRef(), Hint, nullptr, Found);
        if (Found.Num() > 0) {
          const FVector2D At = Found[0]->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5)) - Window->GetPositionInScreen();
          UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: field \"%s\" at %.0f/%.0f; click on %s"), *Hint, At.X, At.Y, *ClickAt(*Window, At));
        } else {
          UE_LOG(LogCyberlaneScript, Warning, TEXT("CYBERLANE script: field \"%s\": no shown field with that hint"), *Hint);
        }
      }
    } else if (Command == TEXT("lan") && W.Num() >= 2) {
      // The intents of a game in the local network without the menu's controls: lan host | join <address> | leave.
      if (W[1] == TEXT("host")) Send(cl::view::LanHost{});
      else if (W[1] == TEXT("join")) Send(cl::view::LanJoin{W.Num() >= 3 ? std::string(TCHAR_TO_UTF8(*W[2])) : std::string()});
      else if (W[1] == TEXT("leave")) Send(cl::view::LanLeave{});
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: lan %s %s"), *W[1], W.Num() >= 3 ? *W[2] : TEXT(""));
    } else if (Command == TEXT("seat") && W.Num() >= 2) {
      // Takes a seat of the room by its number (RoomSeatTake; -1 stands up).
      Send(cl::view::RoomSeatTake{FCString::Atoi(*W[1])});
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: seat %s"), *W[1]);
    } else if (Command == TEXT("walk") && W.Num() >= 3) {
      // A walk order to a map point, as a right click on that ground sends it; for points the view does not show.
      Send(cl::view::MoveTo{cl::view::Vec2{FCString::Atof(*W[1]), FCString::Atof(*W[2])}, false});
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: walk to %s/%s"), *W[1], *W[2]);
    } else if (Command == TEXT("figure") && W.Num() >= 2) {
      Send(cl::view::RoomFigure{TCHAR_TO_UTF8(*W[1])});
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: chose figure %s"), *W[1]);
    } else if (Command == TEXT("shop") && W.Num() >= 3 && W[1] == TEXT("click")) {
      const bool bLess = W.Num() >= 4 && W[3] == TEXT("-");
      const TSharedPtr<SWindow> Window = GameWindow();
      const TSharedPtr<SWidget> Button = Window ? FindTagged(Window.ToSharedRef(), FName(*(W[2] + (bLess ? TEXT(" -") : TEXT(" +"))))) : nullptr;
      const FVector2D At = Button ? Button->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5)) - Window->GetPositionInScreen() : FVector2D::ZeroVector;
      if (Button && PathAt(*Window, At, true).ContainsWidget(Button.Get())) {
        const bool bEnabled = Button->IsEnabled();
        UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: shop click %s at %.0f/%.0f, %s; click on %s"), *W[2], At.X, At.Y,
               bEnabled ? TEXT("enabled") : TEXT("disabled"), *ClickAt(*Window, At));
      } else {
        UE_LOG(LogCyberlaneScript, Warning, TEXT("CYBERLANE script: shop click %s: %s"), *W[2], Button ? TEXT("the pointer cannot reach the button") : TEXT("no such row is shown"));
      }
    } else if (Command == TEXT("shop") && W.Num() >= 3) {
      const std::string Row = TCHAR_TO_UTF8(*W[2]);
      if (W[1] == TEXT("toggle")) Send(cl::view::ShopRowToggle{Row});
      else if (W[1] == TEXT("up")) Send(cl::view::ShopStep{Row, true, false});
      else if (W[1] == TEXT("down")) Send(cl::view::ShopStep{Row, false, false});
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: shop %s %s"), *W[1], *W[2]);
    } else if (Command == TEXT("exec") && W.Num() >= 2) {
      FString Line;
      for (int32 I = 1; I < W.Num(); ++I) Line += (I > 1 ? TEXT(" ") : TEXT("")) + W[I];
      if (GEngine) GEngine->Exec(Figures.GetWorld(), *Line);
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: exec %s"), *Line);
    } else if (Command == TEXT("fight") && W.Num() >= 3) {
      // An attack-move to a map point (as `walk` is a walk order to one), for points the view does not show.
      const cl::view::Vec2 To{FCString::Atof(*W[1]), FCString::Atof(*W[2])};
      Send(cl::view::AttackMoveTo{To, cl::view::kNoEntity});
      UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE script: fight to %.1f/%.1f"), To.x, To.y);
    } else if (Command == TEXT("leave")) {
      Input.bLeaveAsked = true;
    } else if (Command == TEXT("quit")) {
      if (PendingSaves.IsValid()) {
        for (int32 Wait = 0; Wait < 200 && PendingSaves->Load() > 0; ++Wait) FPlatformProcess::Sleep(0.02f);
      }
      bGoOn = false;
    }
    ++Next;
  }
  if (BurstEnd >= 0.0) {
    if (Clock > BurstEnd) {
      BurstEnd = -1.0;
    } else if (Clock >= BurstNext && PendingBurstFile.IsEmpty()) {
      BurstNext = Clock + BurstInterval;
      PendingBurstFile = FString::Printf(TEXT("%s-%04d.ppm"), *BurstPrefix, BurstIndex);
      FScreenshotRequest::RequestScreenshot(true, false);
      const Entity* Own = Frame.find(Frame.self.entity);
      FString Evs;
      for (const Event& Ev : Frame.events) {
        if (const Uplink* U = std::get_if<Uplink>(&Ev.beat))
          Evs += FString::Printf(TEXT(" Uplink(e=%d,step=%d,pos=%.1f/%.1f)"), U->entity, static_cast<int32>(U->step), U->pos.x, U->pos.y);
        else if (const Relocation* R = std::get_if<Relocation>(&Ev.beat))
          Evs += FString::Printf(TEXT(" Reloc(%.1f/%.1f->%.1f/%.1f)"), R->from.x, R->from.y, R->to.x, R->to.y);
      }
      UE_LOG(LogCyberlaneScript, Display,
             TEXT("CYBERLANE burst %04d t=%.4f frame=%llu pos=%.2f/%.2f act=%d prog=%.3f ant=%.3f focus=%.2f/%.2f%s"),
             BurstIndex, Frame.now, static_cast<unsigned long long>(GFrameCounter), Own ? Own->pos.x : 0.f, Own ? Own->pos.y : 0.f,
             Own ? static_cast<int32>(Own->action.kind) : -1, Own ? Own->action.progress : 0.f, Own ? Own->action.anticipation : 0.f,
             Rig.FocusX, Rig.FocusY, *Evs);
      ++BurstIndex;
    }
  }
  if (bLookFight) LookAtFight(DeltaSeconds, Frame, Rig);
  if (Pixel.X >= 0) Input.Pointer(Pixel, ViewSize, bInside);
  return bGoOn;
}

void FCyberlaneInputScript::LookAtFight(double DeltaSeconds, const Frame& Frame, ACyberlaneCameraRig& Rig) {
  // The middle of the bodies that attack within 18 m of the fight as last seen (Drones, Operatives, neutrals; not the
  // own Operative); the fight moves there within about half a second, so that the camera does not jump with every
  // swing that starts or ends.
  FVector2D Sum = FVector2D::ZeroVector;
  int32 Count = 0;
  for (const cl::view::Entity& Body : Frame.entities) {
    if (Body.relation == Relation::Self || Body.action.kind != ActionKind::Attack) continue;
    if (Body.kind != EntityKind::Drone && Body.kind != EntityKind::Operative && Body.kind != EntityKind::Neutral) continue;
    const FVector2D At(Body.pos.x, Body.pos.y);
    if (FVector2D::Distance(At, Fight) > 18.0) continue;
    Sum += At;
    ++Count;
  }
  if (Count > 0) Fight += (Sum / Count - Fight) * FMath::Min(1.0, DeltaSeconds * 2.0);
  Rig.JumpTo(Fight.X + FightOffset.X, Fight.Y + FightOffset.Y);
  FightLogAt -= DeltaSeconds;
  if (FightLogAt <= 0.0) {
    FightLogAt = 1.0;
    UE_LOG(LogCyberlaneScript, Display, TEXT("CYBERLANE look: fight at %.1f/%.1f (%d attacking), focus %.1f/%.1f, distance %.1f, match %.1f s"), Fight.X, Fight.Y,
           Count, Rig.FocusX, Rig.FocusY, Rig.Distance, Frame.now);
  }
}
