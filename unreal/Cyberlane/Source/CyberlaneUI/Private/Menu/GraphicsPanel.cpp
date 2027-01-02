// The body of the Graphics tile and the "Graphics" fold of the in-match menu: the preset, who chose it, one row per
// registered graphics setting with its cost line, what waits for a restart or the next match, and the adapter lines.
// Its model is CyberlaneSettings' (UCyberlaneSettingsSubsystem and the setting registry), not the view.
// Design: docs/unreal/modules/ui/menus.md, section GraphicsPanel.cpp; docs/unreal/modules/settings/sheet.md, sections
// 2.2, 4.2, 4.5 and 7; docs/unreal/modules/UI.md, section 5 ("After a restart", "Restart now").
// Browser reference (the browser client's graphics variant, not in this tree): menu/graphicsMenu.ts, menu/graphicsPanel.ts, ui/graphics.css,
// game/render/graphicsText.ts:104-109 (who chose), game/render/rendererInfo.ts:69-72 (the frame-time line).
#include "MenuParts.h"
#include "SettingRows.h"

#include "Common/SButton.h"
#include "Common/SField.h"
#include "CyberlaneSettingRegistry.h"
#include "CyberlaneSettingsSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/SBoxPanel.h"

namespace GraphicsPanel {

constexpr float MaxWidth = 640.f, StatusMaxWidth = 560.f;
// A row's title column: 13 em of the panel's text.
constexpr float TitleEm = 13.f;
constexpr int32 PresetTitleWeight = 650, SoftwareWeight = 700;
// The field of a setting that is a number: its width in em of the panel's text, and the most digits it takes.
constexpr float NumberEm = 7.f;
constexpr int32 NumberDigits = 4;
// Inside a match a row is one column: title, select and cost 2 px apart.
constexpr float StackedGap = 2.f;
// Inside a match the frame-time line is read anew every 500 ms.
constexpr double LiveStatusSeconds = 0.5;
// The panel is updated once per frame while it is seen; after this many frames without an update it was not seen.
constexpr uint64 UnseenAfterFrames = 2;

// The preset select's order; "Custom" follows as a fifth entry only while the options are custom.
constexpr ECyberlanePreset PresetOrder[] = {ECyberlanePreset::Ultra, ECyberlanePreset::High, ECyberlanePreset::Medium, ECyberlanePreset::Low};

const TCHAR* PresetName(ECyberlanePreset Preset) {
  switch (Preset) {
    case ECyberlanePreset::Low: return TEXT("Low");
    case ECyberlanePreset::Medium: return TEXT("Medium");
    case ECyberlanePreset::High: return TEXT("High");
    case ECyberlanePreset::Ultra: return TEXT("Ultra");
    default: return TEXT("Custom");
  }
}

/**
 * The settings of the running game. The subsystem belongs to the game instance and the interface's context names
 * neither a world nor the instance, so the way is the engine's own from the game's viewport to its instance.
 * Null where no game runs (a still, a test): the panel then shows nothing.
 */
UCyberlaneSettingsSubsystem* FindSettings() {
  const UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport.Get() : nullptr;
  return Viewport ? UGameInstance::GetSubsystem<UCyberlaneSettingsSubsystem>(Viewport->GetGameInstance()) : nullptr;
}

/** "Restart now": the engine restarts the game where the platform can; elsewhere the game is started again and this one closes. */
void RestartGame() {
  if (FPlatformMisc::RestartApplication()) return;
  FProcHandle Started = FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(), FCommandLine::GetOriginal(), true, false, false, nullptr, 0, nullptr, nullptr);
  if (!Started.IsValid()) return;
  FPlatformProcess::CloseProc(Started);
  FPlatformMisc::RequestExit(false, TEXT("CyberlaneMenu graphics: Restart now"));
}

/** The level a typed number stands for: none for nothing or 0, else the option nearest to it; INDEX_NONE for text that is no whole number. */
int32 LevelOfNumber(const TArray<FCyberlaneOption>& Numbers, const FString& Typed) {
  const FString Digits = Typed.TrimStartAndEnd();
  for (const TCHAR Letter : Digits) {
    if (Letter < TEXT('0') || Letter > TEXT('9')) return INDEX_NONE;
  }
  const int32 Number = FCString::Atoi(*Digits);
  if (Number <= 0 || Numbers.Num() < 2) return 0;
  int32 Best = 1;
  for (int32 Index = 1; Index < Numbers.Num(); ++Index) {
    const auto Away = [&](int32 Of) { return FMath::Abs(FCString::Atoi(*Numbers[Of].Value.ToString()) - Number); };
    if (Away(Index) < Away(Best)) Best = Index;
  }
  return Best;
}

/** Sets a line's text when it differs from the one shown. */
void ShowLine(STextBlock& Block, FString& Shown, FString&& Now) {
  if (Shown == Now) return;
  Shown = MoveTemp(Now);
  Block.SetText(FText::FromString(Shown));
}

class SGraphicsPanel final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SGraphicsPanel) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& Context, bool bInMatchMenu) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    bInMatch = bInMatchMenu;
    const float TitleWidth = TitleEm * Style.TSmall;
    const auto Line = [&](const FLinearColor& Colour) {
      const TSharedRef<STextBlock> Block = CyberlaneMenu::Text(Context, Style.TSmall, 400, Colour);
      Block->SetAutoWrapText(true);
      return Block;
    };
    // A row: title and select side by side with the cost line under the select; inside a match the three stacked.
    const auto Row = [&](const TSharedRef<STextBlock>& Title, const TSharedRef<SWidget>& Select, const TSharedPtr<STextBlock>& Cost) -> TSharedRef<SWidget> {
      const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
      if (bInMatch) {
        Lines->AddSlot().AutoHeight()[Title];
        Lines->AddSlot().AutoHeight().Padding(0.f, StackedGap, 0.f, 0.f)[Select];
        if (Cost) Lines->AddSlot().AutoHeight().Padding(0.f, StackedGap, 0.f, 0.f)[Cost.ToSharedRef()];
      } else {
        Lines->AddSlot().AutoHeight()[
          SNew(SHorizontalBox)
          + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(TitleWidth)[Title]]
          + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(Style.S3, 0.f, 0.f, 0.f)[Select]
        ];
        if (Cost) Lines->AddSlot().AutoHeight().Padding(TitleWidth + Style.S3, Style.S1, 0.f, 0.f)[Cost.ToSharedRef()];
      }
      return Lines;
    };

    Stack = SNew(CyberlaneMenu::SCyberlaneRowStack).Gap(Style.S2);

    // 1. The preset.
    const TSharedRef<STextBlock> PresetTitle = CyberlaneMenu::Text(Context, Style.TSmall, PresetTitleWeight, Style.CAccent);
    PresetTitle->SetText(INVTEXT("Preset"));
    Stack->Add(Row(PresetTitle, SAssignNew(PresetSelect, SCyberlaneSelect).Context(&Context).OnSelectionChanged_Lambda([this](int32 Index) {
      // "Custom" is what the options are, never what a player chooses.
      if (UCyberlaneSettingsSubsystem* Model = Settings.Get(); Model && Index >= 0 && Index < static_cast<int32>(UE_ARRAY_COUNT(PresetOrder))) {
        Model->ChoosePreset(PresetOrder[Index]);
      }
      bStale = true;
    }), nullptr));

    // 2. Who chose.
    ChosenLine = Line(Style.CInk2);
    Stack->Add(ChosenLine.ToSharedRef());

    // 3. One row per setting of the menu's order that is registered.
    Options = SNew(CyberlaneMenu::SCyberlaneRowStack).Gap(bInMatch ? Style.S3 : Style.S2);
    const FCyberlaneSettingRegistry& Registry = CyberlaneSettingRegistry();
    for (const FName Id : UCyberlaneSettingsSubsystem::MenuOrder()) {
      const FCyberlaneSettingEntry* Entry = Registry.Find(Id);
      if (!Entry) continue;
      FOptionRow& Made = Rows.Emplace_GetRef();
      Made.Id = Id;
      const TSharedRef<STextBlock> Title = Line(Style.CInk);
      Title->SetText(Entry->Label);
      TSharedPtr<STextBlock> Cost;
      if (!Entry->Cost.IsEmpty()) {
        Cost = Line(Style.CInk2);
        Cost->SetText(Entry->Cost);
      }
      if (Entry->bNumber) {
        const TSharedRef<SCyberlaneField> Field = SNew(SCyberlaneField).Context(&Context).MaxLength(NumberDigits).HintText(Entry->Options[0].Label)
          .OnTextCommitted_Lambda([this, Id, Entry](const FText& Typed, ETextCommit::Type) {
            if (UCyberlaneSettingsSubsystem* Model = Settings.Get()) {
              const int32 Level = LevelOfNumber(Entry->Options, Typed.ToString());
              // Letters are no wish for "no limit": what was chosen stays, and the field shows it again.
              if (Level != INDEX_NONE && Level != Model->Chosen(Id)) Model->Choose(Id, Level);
            }
            bStale = true;
          });
        Made.Field = Field;
        Options->Add(Row(Title, SNew(SBox).HAlign(HAlign_Left)[SNew(SBox).WidthOverride(NumberEm * Style.TSmall)[Field]], Cost));
        continue;
      }
      Options->Add(Row(Title, SAssignNew(Made.Select, SCyberlaneSelect).Context(&Context).OnSelectionChanged_Lambda([this, Id](int32 Index) {
        if (UCyberlaneSettingsSubsystem* Model = Settings.Get()) Model->Choose(Id, Index);
        bStale = true;
      }), Cost));
    }
    Options->SetVisibility(Rows.IsEmpty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    Stack->Add(Options.ToSharedRef());

    // 5. What waits, and 6. the restart (main menu only, only while a change waits for one).
    PendingLine = Line(Style.CAccent);
    Stack->Add(PendingLine.ToSharedRef());
    if (!bInMatch) {
      Stack->Add(SAssignNew(Restart, SCyberlaneButton).Context(&Context).Text(INVTEXT("Restart now")).Visibility(EVisibility::Collapsed).OnClicked_Lambda([] { RestartGame(); }),
                 0.f, HAlign_Left);
    }

    // 8. The adapter lines.
    const TSharedRef<SGridPanel> Status = SNew(SGridPanel).FillColumn(1, 1.f);
    int32 StatusRows = 0;
    const auto Pair = [&](const FText& Name) {
      const TSharedRef<STextBlock> NameBlock = CyberlaneMenu::Text(Context, Style.TSmall, 400, Style.CInk2);
      NameBlock->SetText(Name);
      const TSharedRef<STextBlock> Value = Line(Style.CInk);
      const float Above = StatusRows == 0 ? 0.f : Style.S1;
      Status->AddSlot(0, StatusRows).Padding(0.f, Above, 0.f, 0.f)[NameBlock];
      Status->AddSlot(1, StatusRows).Padding(Style.S3, Above, 0.f, 0.f)[Value];
      ++StatusRows;
      return Value;
    };
    DrawnBy = Pair(INVTEXT("Drawn by"));
    Adapter = Pair(INVTEXT("Adapter"));
    FrameTime = Pair(bInMatch ? INVTEXT("Frame time") : INVTEXT("Frame time, last match"));
    Stack->Add(CyberlaneMenu::UpToWidth(StatusMaxWidth, Status));

    ChildSlot[SAssignNew(Content, SBox).Visibility(EVisibility::Collapsed)[CyberlaneMenu::UpToWidth(MaxWidth, Stack.ToSharedRef())]];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    UCyberlaneSettingsSubsystem* Model = Settings.Get();
    if (!Model) {
      Model = FindSettings();
      if (!Model) return;
      Settings = Model;
      Model->OnChanged.AddSP(this, &SGraphicsPanel::SettingCameIntoForce);
      Content->SetVisibility(EVisibility::SelfHitTestInvisible);
      bStale = true;
    }
    // Seen again after a time unseen: the other form of this panel or a match's start may have changed what holds.
    if (GFrameCounter > SeenAtFrame + UnseenAfterFrames) bStale = true;
    // A field that was left shows what is chosen: a number out of range was moved into it, Escape changed nothing.
    for (FOptionRow& Row : Rows) {
      const bool bTyping = Row.Field && Row.Field->HasFieldFocus();
      if (Row.bTyping && !bTyping) bStale = true;
      Row.bTyping = bTyping;
    }
    SeenAtFrame = GFrameCounter;
    const double Time = FPlatformTime::Seconds();
    if (bStale) {
      bStale = false;
      StatusAt = Time;
      ShowChoices(*Model);
      ShowStatus(*Model, *Now.Style);
      Stack->Settle();
    } else if (bInMatch && Time - StatusAt >= LiveStatusSeconds) {
      StatusAt = Time;
      ShowStatus(*Model, *Now.Style);
    }
  }

private:
  struct FOptionRow {
    FName Id;
    /** One of the two: the select of the options, or the field a number is typed into. */
    TSharedPtr<SCyberlaneSelect> Select;
    TSharedPtr<SCyberlaneField> Field;
    /** The labels the select holds. */
    TArray<FText> Labels;
    bool bTyping = false;
  };

  void SettingCameIntoForce(FName, int32) { bStale = true; }

  /** The preset, who chose, every row's choice and what waits: read when something changed, never per frame. */
  void ShowChoices(const UCyberlaneSettingsSubsystem& Model) {
    const ECyberlanePreset Preset = Model.Preset();
    const bool bCustom = Preset == ECyberlanePreset::Custom;
    if (!bPresetsListed || bCustom != bCustomListed) {
      bPresetsListed = true;
      bCustomListed = bCustom;
      TArray<FText> Names;
      for (const ECyberlanePreset Listed : PresetOrder) Names.Add(FText::FromString(PresetName(Listed)));
      if (bCustom) Names.Add(FText::FromString(PresetName(ECyberlanePreset::Custom)));
      PresetSelect->SetOptions(Names);
    }
    int32 PresetIndex = static_cast<int32>(UE_ARRAY_COUNT(PresetOrder));
    for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(PresetOrder)); ++Index) {
      if (PresetOrder[Index] == Preset) PresetIndex = Index;
    }
    PresetSelect->SetSelectedIndex(PresetIndex);

    FString Chosen = PresetName(Preset);
    switch (Model.Hardware().By) {
      case ECyberlaneChosenBy::Player: Chosen += TEXT(", set by you"); break;
      case ECyberlaneChosenBy::Hardware: Chosen += TEXT(", chosen for this machine at the first start"); break;
      case ECyberlaneChosenBy::Unset: break;
    }
    ShowLine(*ChosenLine, ChosenShown, MoveTemp(Chosen));

    for (FOptionRow& Row : Rows) {
      if (Row.Field) {
        // What is being typed is the player's until it is committed; none is the empty field with its hint.
        const FCyberlaneSettingEntry* Entry = CyberlaneSettingRegistry().Find(Row.Id);
        const int32 Level = Model.Chosen(Row.Id);
        if (!Row.Field->HasFieldFocus()) Row.Field->SetText(Level > 0 && Entry ? Entry->Options[Level].Label : FText::GetEmpty());
        continue;
      }
      const TArray<FCyberlaneOption> Choices = Model.Options(Row.Id);
      bool bSame = Choices.Num() == Row.Labels.Num();
      for (int32 Index = 0; bSame && Index < Choices.Num(); ++Index) bSame = Choices[Index].Label.EqualTo(Row.Labels[Index]);
      if (!bSame) {
        Row.Labels.Reset(Choices.Num());
        for (const FCyberlaneOption& Choice : Choices) Row.Labels.Add(Choice.Label);
        Row.Select->SetOptions(Row.Labels);
      }
      Row.Select->SetSelectedIndex(Choices.IsEmpty() ? INDEX_NONE : Model.Chosen(Row.Id));
    }

    const TArray<FName> ForRestart = Model.Waiting(ECyberlaneApply::Restart), ForMatch = Model.Waiting(ECyberlaneApply::NextMatch);
    FString Pending;
    const auto Waits = [&](const TCHAR* Lead, const TArray<FName>& Ids) {
      if (Ids.IsEmpty()) return;
      if (!Pending.IsEmpty()) Pending += TEXT(" ");
      Pending += Lead;
      for (int32 Index = 0; Index < Ids.Num(); ++Index) {
        const FCyberlaneSettingEntry* Entry = CyberlaneSettingRegistry().Find(Ids[Index]);
        if (Index > 0) Pending += TEXT(", ");
        Pending += Entry ? Entry->Label.ToString() : Ids[Index].ToString();
      }
      Pending += TEXT(".");
    };
    Waits(TEXT("After a restart: "), ForRestart);
    Waits(TEXT("With the next match: "), ForMatch);
    if (Pending.IsEmpty()) Pending = TEXT("Everything chosen is drawn now.");
    ShowLine(*PendingLine, PendingShown, MoveTemp(Pending));
    if (Restart) Restart->SetVisibility(ForRestart.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
  }

  /** The adapter lines from the module's status. */
  void ShowStatus(const UCyberlaneSettingsSubsystem& Model, const FCyberlaneUiStyle& Style) {
    const FCyberlaneRendererStatus Status = Model.Status();
    if (!bStatusShown || Status.bSoftware != bSoftwareShown) {
      bStatusShown = true;
      bSoftwareShown = Status.bSoftware;
      // A picture drawn on the CPU is said in the warning colour and bold.
      DrawnBy->SetText(Status.bSoftware ? INVTEXT("Software renderer: drawn on the CPU") : INVTEXT("GPU"));
      DrawnBy->SetFont(Style.Text(Style.TSmall, Status.bSoftware ? SoftwareWeight : 400));
      DrawnBy->SetColorAndOpacity(Status.bSoftware ? Style.CWarn : Style.CInk);
    }
    ShowLine(*Adapter, AdapterShown, Status.Adapter.IsEmpty() ? FString(TEXT("none")) : FString(Status.Adapter));
    // No figure before the module has one, and none from an average that is no time.
    ShowLine(*FrameTime, FrameTimeShown,
             Status.bMeasured && Status.AverageMs > 0.f
                 ? FString::Printf(TEXT("%.1f ms (%d FPS), 95 %% under %.1f ms"), Status.AverageMs, FMath::RoundToInt(1000.f / Status.AverageMs), Status.P95Ms)
                 : FString(TEXT("not measured yet")));
  }

  bool bInMatch = false;
  TWeakObjectPtr<UCyberlaneSettingsSubsystem> Settings;
  TSharedPtr<SBox> Content;
  TSharedPtr<CyberlaneMenu::SCyberlaneRowStack> Stack, Options;
  TSharedPtr<SCyberlaneSelect> PresetSelect;
  TArray<FOptionRow> Rows;
  TSharedPtr<STextBlock> ChosenLine, PendingLine, DrawnBy, Adapter, FrameTime;
  TSharedPtr<SCyberlaneButton> Restart;
  FString ChosenShown, PendingShown, AdapterShown, FrameTimeShown;
  bool bPresetsListed = false, bCustomListed = false, bStatusShown = false, bSoftwareShown = false;
  /** Something of the model may differ from what is shown: read it at the next update. */
  bool bStale = true;
  uint64 SeenAtFrame = 0;
  double StatusAt = 0.0;
};

}  // namespace GraphicsPanel

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeGraphicsPanel(FCyberlaneUiContext& Context, bool bInMatch) {
  return SNew(GraphicsPanel::SGraphicsPanel, Context, bInMatch);
}
