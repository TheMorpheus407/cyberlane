#include "ClipSheet.h"
#include "Animation/AnimSequence.h"
#include "Bodies/Body.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFigureTable.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneWorldSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneClipSheet, Log, All);

bool UCyberlaneClipSheetSubsystem::ShouldCreateSubsystem(UObject* Outer) const {
  FString File;
  return (FParse::Value(FCommandLine::Get(), TEXT("CyberlaneClipSheet="), File) || FParse::Value(FCommandLine::Get(), TEXT("CyberlaneClipBurst="), File)) && Super::ShouldCreateSubsystem(Outer);
}

void UCyberlaneClipSheetSubsystem::Deinitialize() {
  Cells.Reset();
  Super::Deinitialize();
}

bool UCyberlaneClipSheetSubsystem::Load() {
  FString File, Text;
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneClipSheet="), File);
  if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Sheet) || !Sheet.IsValid()) {
    UE_LOG(LogCyberlaneClipSheet, Error, TEXT("CYBERLANE clip sheet unreadable: %s"), *File);
    return false;
  }
  OutDir = Sheet->GetStringField(TEXT("out"));
  Sheet->TryGetNumberField(TEXT("settle"), Settle);
  Sheet->TryGetNumberField(TEXT("hold"), Hold);
  return true;
}

void UCyberlaneClipSheetSubsystem::BuildPage(const FJsonObject& Page) {
  Cells.Reset();
  PageName = Page.GetStringField(TEXT("name"));
  PageFrames = 0;
  PageClock = 0.0;
  bClockRuns = false;
  BurstStills = 0;
  BurstEvery = 1;
  BurstDone = 0;
  AfterShot = -1;
  const TSharedPtr<FJsonObject>* Burst;
  if (Page.TryGetObjectField(TEXT("burst"), Burst)) {
    (*Burst)->TryGetNumberField(TEXT("stills"), BurstStills);
    (*Burst)->TryGetNumberField(TEXT("every"), BurstEvery);
    double Fps = 60.0;
    (*Burst)->TryGetNumberField(TEXT("fps"), Fps);
    // Motion is taken at a fixed step, so that a still stands for a known time whatever the still's writing costs.
    FApp::SetUseFixedTimeStep(true);
    FApp::SetFixedDeltaTime(1.0 / Fps);
  } else {
    FApp::SetUseFixedTimeStep(false);
  }
  UWorld* World = GetWorld();
  UCyberlaneFiguresSubsystem* Figures = World->GetSubsystem<UCyberlaneFiguresSubsystem>();
  const UCyberlaneWorldSubsystem* Ground = World->GetSubsystem<UCyberlaneWorldSubsystem>();
  const FCyberlaneFigureTable& Table = FCyberlaneFigureTable::Get();
  const auto LoadAsset = [Figures](const FString& Path) { return Figures->Asset(Path); };
  const TArray<TSharedPtr<FJsonValue>>* Entries;
  if (!Page.TryGetArrayField(TEXT("cells"), Entries)) return;
  for (const TSharedPtr<FJsonValue>& Value : *Entries) {
    const FJsonObject& Entry = *Value->AsObject();
    const FString Kind = Entry.GetStringField(TEXT("kind"));
    const FName Name(*Entry.GetStringField(TEXT("model")));
    FCell Cell;
    float Scale = 1.f, Lift = 0.f;
    if (Kind == TEXT("operative")) Cell.Model = Table.Operative(Name);
    else if (Kind == TEXT("unit")) Cell.Model = Table.Unit(Name, Scale, Lift);
    else Cell.Model = Table.Structure(Name);
    if (!Cell.Model) {
      UE_LOG(LogCyberlaneClipSheet, Error, TEXT("CYBERLANE clip sheet: no model %s %s"), *Kind, *Name.ToString());
      bFailed = true;
      continue;
    }
    double X = 0, Y = 0, FacingDeg = 0, GivenScale = 0;
    Entry.TryGetNumberField(TEXT("x"), X);
    Entry.TryGetNumberField(TEXT("y"), Y);
    Entry.TryGetNumberField(TEXT("facing"), FacingDeg);
    if (Entry.TryGetNumberField(TEXT("scale"), GivenScale)) Scale = GivenScale;
    const TArray<TSharedPtr<FJsonValue>>* Steps;
    if (Entry.TryGetArrayField(TEXT("script"), Steps)) {
      for (const TSharedPtr<FJsonValue>& StepValue : *Steps) {
        const FJsonObject& S = *StepValue->AsObject();
        FStep Step;
        S.TryGetNumberField(TEXT("from"), Step.From);
        S.TryGetNumberField(TEXT("at"), Step.At);
        Step.Serial = Cell.Script.Num() + 1;
        S.TryGetNumberField(TEXT("serial"), Step.Serial);
        Step.Clip = FName(*S.GetStringField(TEXT("clip")));
        S.TryGetBoolField(TEXT("timed"), Step.bTimed);
        S.TryGetBoolField(TEXT("dead"), Step.bDead);
        double Rate = 1.0;
        S.TryGetNumberField(TEXT("rate"), Rate);
        Step.Rate = Rate;
        Cell.Script.Add(Step);
      }
    } else {
      // A still pose: the clip stands at its time from the first frame on (a start below zero never ends).
      FStep Step;
      double Time = 0.0;
      Entry.TryGetNumberField(TEXT("time"), Time);
      Step.From = -Time;
      Step.Clip = FName(*Entry.GetStringField(TEXT("clip")));
      Cell.Script.Add(Step);
    }
    for (const FStep& Step : Cell.Script) {
      if (!Figures->Sequence(*Cell.Model, Step.Clip)) {
        UE_LOG(LogCyberlaneClipSheet, Error, TEXT("CYBERLANE clip sheet: %s has no clip %s"), *Name.ToString(), *Step.Clip.ToString());
        bFailed = true;
      }
    }
    const double Height = (Ground ? Ground->GroundHeight(X, Y) : 0.0) + Lift;
    Cell.Ground = CyberlaneCoords::MapToWorld(X, Y, Height);
    const double Radians = FMath::DegreesToRadians(FacingDeg);
    Cell.Facing = FVector2D(FMath::Sin(Radians), FMath::Cos(Radians));
    FCyberlaneBodyLook Look;
    double Rim = 0.0;
    Entry.TryGetNumberField(TEXT("rim"), Rim);
    Look.RimStrength = Rim;
    Look.Team = FLinearColor(0.686f, 0.913f, 0.042f);
    Cell.Body = MakeShared<FCyberlaneBody>(*World, *Cell.Model, Scale, Look, LoadAsset);
    const TArray<TSharedPtr<FJsonValue>>* Over;
    if (Cell.Body->IsValid() && Entry.TryGetArrayField(TEXT("layers"), Over)) {
      // Clips laid over the cell's own (a structure's states): { "clip", "time", "weight" }.
      TArray<FCyberlaneClipTrack> Layers;
      for (const TSharedPtr<FJsonValue>& LayerValue : *Over) {
        const FJsonObject& L = *LayerValue->AsObject();
        FCyberlaneClipTrack Track;
        Track.Sequence = Figures->Sequence(*Cell.Model, FName(*L.GetStringField(TEXT("clip"))));
        double Time = 0.0, Weight = 1.0;
        L.TryGetNumberField(TEXT("time"), Time);
        L.TryGetNumberField(TEXT("weight"), Weight);
        Track.Time = Time;
        Track.Weight = Weight;
        Track.bLayer = true;
        if (Track.Sequence) Layers.Add(Track);
      }
      Cell.Body->Overlay(Layers);
    }
    if (!Cell.Body->IsValid()) {
      bFailed = true;
      continue;
    }
    Cells.Add(MoveTemp(Cell));
  }
  PlayCells(0.f);
}

void UCyberlaneClipSheetSubsystem::PlayCells(float DeltaSeconds) {
  UCyberlaneFiguresSubsystem* Figures = GetWorld()->GetSubsystem<UCyberlaneFiguresSubsystem>();
  for (FCell& Cell : Cells) {
    const FStep* Now = &Cell.Script[0];
    for (int32 I = 1; I < Cell.Script.Num(); ++I)
      if (PageClock >= Cell.Script[I].From) Now = &Cell.Script[I];
    FCyberlaneClipWish Wish;
    Wish.Clip = Now->Clip;
    Wish.Serial = Now->Serial;
    Wish.bTimed = Now->bTimed;
    Wish.Time = FMath::Max(0.0, Now->At + PageClock - Now->From);
    Wish.Rate = Now->Rate;
    const FCyberlaneModelInfo* Model = Cell.Model;
    if (Now->bDead) {
      // A death as the live path chooses its clip: the Operative died at `from`.
      cl::view::Entity Dead;
      Dead.action.kind = cl::view::ActionKind::Dead;
      Dead.action.serial = Now->Serial;
      Dead.action.startedAt = Now->From;
      Wish = CyberlaneOperativeClip(*Model, Dead, PageClock, [Figures, Model](FName Clip) {
        const UAnimSequence* Asset = Figures->Sequence(*Model, Clip);
        return Asset ? Asset->GetPlayLength() : 0.f;
      });
    }
    Cell.Body->Place(Cell.Ground, cl::view::Vec2{static_cast<float>(Cell.Facing.X), static_cast<float>(Cell.Facing.Y)}, DeltaSeconds);
    Cell.Body->Play(Wish, DeltaSeconds, [Figures, Model](FName Clip) { return Figures->Sequence(*Model, Clip); });
  }
}

void UCyberlaneClipSheetSubsystem::WritePixels() const {
  // Where each cell stands in the still: its ground point and the point one metre above it, in pixels, so that
  // the rows can be cut out without knowing the camera.
  const APlayerController* Player = GetWorld()->GetFirstPlayerController();
  if (!Player) return;
  FString Text = TEXT("[");
  for (const FCell& Cell : Cells) {
    FVector2D Foot, Above;
    Player->ProjectWorldLocationToScreen(Cell.Ground, Foot);
    Player->ProjectWorldLocationToScreen(Cell.Ground + FVector(0, 0, 100), Above);
    Text += FString::Printf(TEXT("%s[%.1f,%.1f,%.1f,%.1f]"), Text.Len() > 1 ? TEXT(",") : TEXT(""), Foot.X, Foot.Y, Above.X, Above.Y);
  }
  FFileHelper::SaveStringToFile(Text + TEXT("]"), *(OutDir / (PageName + TEXT(".json"))));
}

void UCyberlaneClipSheetSubsystem::Tick(float DeltaSeconds) {
  Super::Tick(DeltaSeconds);
  UWorld* World = GetWorld();
  if (!World || !World->IsGameWorld()) return;
  if (!bLoaded && !bLive) {
    FString Burst;
    if (FParse::Value(FCommandLine::Get(), TEXT("CyberlaneClipBurst="), Burst, false)) {
      // A played match in motion: <first still, seconds after the start>,<stills>,<every n frames>,<frames per second>,<file prefix>.
      TArray<FString> P;
      Burst.ParseIntoArray(P, TEXT(","));
      if (P.Num() >= 5) {
        bLive = true;
        Settle = FCString::Atod(*P[0]);
        BurstStills = FCString::Atoi(*P[1]);
        BurstEvery = FMath::Max(1, FCString::Atoi(*P[2]));
        FApp::SetUseFixedTimeStep(true);
        FApp::SetFixedDeltaTime(1.0 / FCString::Atod(*P[3]));
        OutDir = P[4];
      }
    }
  }
  if (bLive) {
    Elapsed += DeltaSeconds;
    if (Elapsed < Settle || BurstDone >= BurstStills) return;
    if (PageFrames++ % BurstEvery == 0) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%03d.png"), *OutDir, BurstDone++), false, false);
    return;
  }
  if (!bLoaded) {
    bLoaded = true;
    if (!Load()) {
      FPlatformMisc::RequestExitWithStatus(false, 3);
      return;
    }
  }
  if (!Sheet.IsValid()) return;
  Elapsed += DeltaSeconds;
  const UCyberlaneWorldSubsystem* Ground = World->GetSubsystem<UCyberlaneWorldSubsystem>();
  if (!Ground || !Ground->IsLoaded() || Elapsed < Settle) return;
  const TArray<TSharedPtr<FJsonValue>>& Pages = Sheet->GetArrayField(TEXT("pages"));
  if (PageIndex < 0) {
    PageIndex = 0;
    if (Pages.Num()) BuildPage(*Pages[0]->AsObject());
  }
  if (PageIndex >= Pages.Num()) return;
  ++PageFrames;
  if (bClockRuns) PageClock += DeltaSeconds;
  PlayCells(DeltaSeconds);
  if (AfterShot >= 0) {
    // The last still was asked for: a few frames for it to be taken, then the next page or the end.
    if (++AfterShot < 6) return;
    if (++PageIndex >= Pages.Num()) {
      UE_LOG(LogCyberlaneClipSheet, Display, TEXT("CYBERLANE clip sheet done: %d pages%s"), Pages.Num(), bFailed ? TEXT(", WITH FAILURES") : TEXT(""));
      Cells.Reset();
      FPlatformMisc::RequestExitWithStatus(false, bFailed ? 4 : 0);
      return;
    }
    BuildPage(*Pages[PageIndex]->AsObject());
    return;
  }
  if (PageFrames < Hold) return;
  if (BurstStills > 0) {
    // Motion: the clock starts with the first still; one still every `BurstEvery` frames.
    const int32 Since = PageFrames - Hold;
    bClockRuns = true;
    if (Since % BurstEvery != 0) return;
    FScreenshotRequest::RequestScreenshot(OutDir / FString::Printf(TEXT("%s-%03d.png"), *PageName, BurstDone), false, false);
    if (++BurstDone >= BurstStills) AfterShot = 0;
    return;
  }
  FScreenshotRequest::RequestScreenshot(OutDir / (PageName + TEXT(".png")), false, false);
  WritePixels();
  UE_LOG(LogCyberlaneClipSheet, Display, TEXT("CYBERLANE clip sheet page %s: %d bodies"), *PageName, Cells.Num());
  AfterShot = 0;
}
