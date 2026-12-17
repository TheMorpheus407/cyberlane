#include "PointerTrace.h"
#include <string>
#include "Components/SkeletalMeshComponent.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFiguresSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Slate/SceneViewport.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlanePointer, Log, All);

namespace {
FString Rect(const FGeometry& Geometry) {
  const FVector2D At = Geometry.GetAbsolutePosition(), Size = Geometry.GetAbsoluteSize();
  return FString::Printf(TEXT("%.0f,%.0f %.0fx%.0f"), At.X, At.Y, Size.X, Size.Y);
}

FString Word(cl::view::Text Text) { return UTF8_TO_TCHAR(std::string(Text).c_str()); }

const TCHAR* KindName(cl::view::EntityKind Kind) {
  static const TCHAR* const Names[] = {TEXT("Operative"), TEXT("Drone"), TEXT("Neutral"), TEXT("Projectile"), TEXT("Pickup"), TEXT("Sensor")};
  return Names[FMath::Min<int32>(static_cast<int32>(Kind), 5)];
}

const TCHAR* RelationName(cl::view::Relation Relation) {
  static const TCHAR* const Names[] = {TEXT("Self"), TEXT("Ally"), TEXT("Enemy"), TEXT("Neutral")};
  return Names[FMath::Min<int32>(static_cast<int32>(Relation), 3)];
}

/** What a body is, for the log: "Neutral vendor (Neutral)", "Structure outer (Enemy)". */
FString Describe(const cl::view::Frame& Frame, cl::view::EntityId Id) {
  if (const cl::view::Entity* Body = Frame.find(Id)) return FString::Printf(TEXT("%s %s (%s)"), KindName(Body->kind), *Word(Body->subtype), RelationName(Body->relation));
  for (const cl::view::Structure& Building : Frame.structures)
    if (Building.id == Id) return FString::Printf(TEXT("Structure %s (%s)"), *Word(Building.kind), RelationName(Building.relation));
  return TEXT("not in the frame");
}

/** The game's own widgets are SCyberlane...; an engine button counts too. Layout and leaf widgets do not. */
bool IsControl(const SWidget& Widget) {
  const FString Type = Widget.GetTypeAsString();
  return Type.StartsWith(TEXT("SCyberlane")) || Type.Contains(TEXT("Button")) || Type.Contains(TEXT("Check")) || Type.Contains(TEXT("Slider"));
}

class FPressLog final : public IInputProcessor {
public:
  virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
  virtual const TCHAR* GetDebugName() const override { return TEXT("CyberlanePointerTrace"); }
  virtual bool HandleMouseButtonDownEvent(FSlateApplication& Slate, const FPointerEvent& Event) override {
    Say(Slate, Event, TEXT("press"));
    return false;
  }
  virtual bool HandleMouseButtonUpEvent(FSlateApplication& Slate, const FPointerEvent& Event) override {
    Say(Slate, Event, TEXT("release"));
    return false;
  }

private:
  static void Say(FSlateApplication& Slate, const FPointerEvent& Event, const TCHAR* What) {
    const FVector2D Desktop = Event.GetScreenSpacePosition();
    const FVector2D Platform = Slate.GetPlatformCursor().IsValid() ? Slate.GetPlatformCursor()->GetPosition() : FVector2D(-1, -1);
    FString Window = TEXT("no game window"), View = TEXT("no viewport");
    if (GEngine && GEngine->GameViewport) {
      if (const TSharedPtr<SWindow> Game = GEngine->GameViewport->GetWindow()) {
        const FVector2D At = Game->GetPositionInScreen(), Size = Game->GetSizeInScreen();
        Window = FString::Printf(TEXT("window %.0f,%.0f %.0fx%.0f dpi %.2f"), At.X, At.Y, Size.X, Size.Y, Game->GetDPIScaleFactor());
      }
      if (FSceneViewport* Scene = GEngine->GameViewport->GetGameViewport()) {
        FIntPoint Mouse;
        Scene->GetMousePos(Mouse);
        const TSharedPtr<SViewport> Widget = GEngine->GameViewport->GetGameViewportWidget();
        View = FString::Printf(TEXT("viewport %dx%d cursor %d,%d geometry scale %.2f widget scale %.2f"), Scene->GetSizeXY().X, Scene->GetSizeXY().Y, Mouse.X, Mouse.Y,
                               Scene->GetCachedGeometry().Scale, Widget.IsValid() ? Widget->GetCachedGeometry().Scale : -1.f);
      }
    }
    FString Under = TEXT("nothing");
    const FWidgetPath Path = Slate.LocateWindowUnderMouse(Desktop, Slate.GetInteractiveTopLevelWindows(), false, Event.GetUserIndex());
    if (Path.IsValid()) {
      const FArrangedWidget& Leaf = Path.Widgets.Last();
      Under = FString::Printf(TEXT("leaf %s at %s (scale %.2f, %s)"), *Leaf.Widget->GetTypeAsString(), *Rect(Leaf.Geometry), Leaf.Geometry.Scale, *Leaf.Widget->GetReadableLocation());
      for (int32 I = Path.Widgets.Num() - 1; I >= 0; --I) {
        const FArrangedWidget& Item = Path.Widgets[I];
        if (!IsControl(Item.Widget.Get())) continue;
        Under += FString::Printf(TEXT(", control %s at %s (%s)"), *Item.Widget->GetTypeAsString(), *Rect(Item.Geometry), *Item.Widget->GetReadableLocation());
        break;
      }
    }
    UE_LOG(LogCyberlanePointer, Display, TEXT("CYBERLANE pointer %s %s at desktop %.1f,%.1f (platform cursor %.1f,%.1f); %s; %s; %s"), What,
           *Event.GetEffectingButton().ToString(), Desktop.X, Desktop.Y, Platform.X, Platform.Y, *Window, *View, *Under);
  }
};
}  // namespace

bool CyberlanePointerTrace::IsOn() {
  static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("CyberlanePointerLog"));
  return bOn;
}

void CyberlanePointerTrace::Install() {
  static bool bInstalled = false;
  if (bInstalled || !IsOn() || !FSlateApplication::IsInitialized()) return;
  bInstalled = true;
  FSlateApplication::Get().RegisterInputPreProcessor(MakeShared<FPressLog>());
  UE_LOG(LogCyberlanePointer, Display, TEXT("CYBERLANE pointer trace on"));
}

void CyberlanePointerTrace::NoteOrder(const cl::view::Frame& Last, APlayerController* Player, const FVector2D& Pixel) {
  if (!IsOn()) return;
  // An attack order on a body (the marker's ring closes on it), and every attack the own Operative starts.
  static cl::view::EntityId LastTarget = cl::view::kNoEntity;
  static double LastTargetAt = -1.0;
  if (Last.self.orderTarget != cl::view::kNoEntity && (Last.self.orderTarget != LastTarget || Last.self.orderAt != LastTargetAt)) {
    LastTarget = Last.self.orderTarget;
    LastTargetAt = Last.self.orderAt;
    UE_LOG(LogCyberlanePointer, Display, TEXT("CYBERLANE pointer attack order on %d, %s, at match %.2f s; pointer at pixel %.1f,%.1f"), Last.self.orderTarget,
           *Describe(Last, Last.self.orderTarget), Last.now, Pixel.X, Pixel.Y);
  }
  static uint32 LastSerial = 0;
  if (const cl::view::Entity* Own = Last.find(Last.self.entity)) {
    if (Own->action.kind == cl::view::ActionKind::Attack && Own->action.serial != LastSerial) {
      LastSerial = Own->action.serial;
      UE_LOG(LogCyberlanePointer, Display, TEXT("CYBERLANE pointer own attack on %d, %s (action %u from match %.2f s, reach %.2f m%s)"), Own->action.target,
             *Describe(Last, Own->action.target), Own->action.serial, Own->action.startedAt, Own->action.reach, Own->action.predicted ? TEXT(", predicted") : TEXT(""));
    }
  }

  static double LastAt = -1.0;
  if (!Last.self.hasOrderPoint || Last.self.orderAt == LastAt) return;
  LastAt = Last.self.orderAt;
  FVector2D Drawn(-1, -1);
  const bool bOnScreen = Player && Player->ProjectWorldLocationToScreen(CyberlaneCoords::MapToWorld(Last.self.orderPoint.x, Last.self.orderPoint.y, 0.0), Drawn, false);
  UE_LOG(LogCyberlanePointer, Display, TEXT("CYBERLANE pointer order at map %.2f/%.2f drawn at pixel %.1f,%.1f%s; pointer at pixel %.1f,%.1f; off by %.1f px"),
         Last.self.orderPoint.x, Last.self.orderPoint.y, Drawn.X, Drawn.Y, bOnScreen ? TEXT("") : TEXT(" (off screen)"), Pixel.X, Pixel.Y, FVector2D::Distance(Drawn, Pixel));
}

void CyberlanePointerTrace::NoteBodies(const cl::view::Frame& Frame, APlayerController* Player, const UCyberlaneFiguresSubsystem& Figures, const FVector2D& ViewSize) {
  static const FString File = [] {
    FString Path;
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneTargets="), Path);
    return Path;
  }();
  static double Next = 0.0;
  if (File.IsEmpty() || !Player || FPlatformTime::Seconds() < Next) return;
  Next = FPlatformTime::Seconds() + 0.2;
  // A point's viewport pixel through the drawn view (the one the pointer's ray is cast through); "on" when inside.
  const auto Place = [Player, &ViewSize](const FVector& World) {
    FVector2D Pixel(-1, -1);
    const bool bFront = Player->ProjectWorldLocationToScreen(World, Pixel, false);
    const bool bOn = bFront && Pixel.X >= 0 && Pixel.Y >= 0 && Pixel.X < ViewSize.X && Pixel.Y < ViewSize.Y;
    return FString::Printf(TEXT("px=%.1f,%.1f on=%d"), Pixel.X, Pixel.Y, bOn ? 1 : 0);
  };
  FString Text = FString::Printf(TEXT("frame now=%.2f screen=%d view=%.0fx%.0f team=%d self=%d alive=%d order=%d orderTarget=%d\n"), Frame.now,
                                 static_cast<int32>(Frame.screen), ViewSize.X, ViewSize.Y, static_cast<int32>(Frame.self.team), Frame.self.entity,
                                 Frame.self.alive ? 1 : 0, static_cast<int32>(Frame.self.order), Frame.self.orderTarget);
  for (const cl::view::Entity& Body : Frame.entities) {
    if (Body.kind == cl::view::EntityKind::Projectile || Body.kind == cl::view::EntityKind::Pickup) continue;
    // The drawn middle: the body's bounds as it is posed this frame; without a drawn body, 0.6 m above its map point.
    FVector Middle = CyberlaneCoords::MapToWorld(Body.pos.x, Body.pos.y, 0.6);
    if (const USkeletalMeshComponent* Mesh = Figures.BodyMesh(Body.id)) Middle = Mesh->Bounds.Origin;
    Text += FString::Printf(TEXT("body id=%d kind=%s sub=%s rel=%s inert=%d at=%.2f,%.2f %s action=%d target=%d hp=%.0f\n"), Body.id, KindName(Body.kind),
                            *Word(Body.subtype), RelationName(Body.relation), Body.inert ? 1 : 0, Body.pos.x, Body.pos.y, *Place(Middle),
                            static_cast<int32>(Body.action.kind), Body.action.target, Body.integrity);
  }
  for (const cl::view::Structure& Building : Frame.structures)
    Text += FString::Printf(TEXT("structure id=%d kind=%s rel=%s status=%d at=%.2f,%.2f %s\n"), Building.id, *Word(Building.kind), RelationName(Building.relation),
                            static_cast<int32>(Building.status), Building.pos.x, Building.pos.y, *Place(CyberlaneCoords::MapToWorld(Building.pos.x, Building.pos.y, 2.0)));
  // The ground around the own Operative, every 6 m out to 12 m: where a click on open ground near it lands.
  if (const cl::view::Entity* Own = Frame.find(Frame.self.entity)) {
    for (int32 Dy = -12; Dy <= 12; Dy += 6)
      for (int32 Dx = -12; Dx <= 12; Dx += 6)
        Text += FString::Printf(TEXT("ground dx=%d dy=%d at=%.2f,%.2f %s\n"), Dx, Dy, Own->pos.x + Dx, Own->pos.y + Dy,
                                *Place(CyberlaneCoords::MapToWorld(Own->pos.x + Dx, Own->pos.y + Dy, 0.0)));
  }
  for (const cl::view::Camp& Camp : Frame.camps)
    Text += FString::Printf(TEXT("camp id=%s type=%s state=%d at=%.2f,%.2f %s\n"), *Word(Camp.id), *Word(Camp.type), static_cast<int32>(Camp.state), Camp.pos.x,
                            Camp.pos.y, *Place(CyberlaneCoords::MapToWorld(Camp.pos.x, Camp.pos.y, 0.0)));
  // Written beside and moved over the file, so that a reader never sees half of it.
  const FString Part = File + TEXT(".part");
  if (FFileHelper::SaveStringToFile(Text, *Part)) IFileManager::Get().Move(*File, *Part, true, true);
}

void CyberlanePointerTrace::NoteFrame(bool bHeld, const FVector2D& Pixel, const FVector2D& ViewSize, bool bInside, const FVector2D& Pan, const FVector2D& Focus, const FString& System) {
  if (!IsOn()) return;
  static FString LastLine;
  static double LastAt = 0.0;
  const double Now = FPlatformTime::Seconds();
  if (Now - LastAt < 0.1) return;
  const FString Line = FString::Printf(TEXT("%s pixel %.0f,%.0f of %.0fx%.0f %s pan %.0f,%.0f focus %.2f/%.2f; %s"), bHeld ? TEXT("held") : TEXT("free"), Pixel.X, Pixel.Y, ViewSize.X, ViewSize.Y,
                                       bInside ? TEXT("inside") : TEXT("outside"), Pan.X, Pan.Y, Focus.X, Focus.Y, *System);
  if (Line == LastLine) return;
  LastLine = Line;
  LastAt = Now;
  UE_LOG(LogCyberlanePointer, Display, TEXT("CYBERLANE pointer frame %s"), *Line);
}
