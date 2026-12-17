// What the four settings panels build alike: a column of rows in which a collapsed row leaves no gap, and the three
// controls bound to a setting of the view by its id (a checkbox, a slider with its readout, a select).
// Design: docs/unreal/modules/ui/menus.md, sections SettingsPanel.cpp, SoundPanel.cpp, KeyPanel.cpp ("Sends": every
// control sends SettingSet at once on every change). Browser reference: menu/settingsPanel.ts, audio/panel.ts.
#pragma once

#include "CoreMinimal.h"
#include "Common/SCheck.h"
#include "Common/SSelect.h"
#include "Common/SSlider.h"
#include "MenuPieces.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"

#include <string>

namespace CyberlaneMenu {

/**
 * A column of rows a gap apart (a CSS grid or flex column with `gap`). A row that is collapsed takes no gap with it:
 * Settle gives every shown row but the first its gap, and is called by the panel after it showed or collapsed rows.
 */
class SCyberlaneRowStack : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneRowStack) : _Gap(0.f) {}
  SLATE_ARGUMENT(float, Gap)
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs);

  /** Adds a row under the others. ExtraAbove: room above it beyond the gap (a section's margin). */
  void Add(const TSharedRef<SWidget>& Row, float ExtraAbove = 0.f, EHorizontalAlignment Align = HAlign_Fill);
  /** Takes every row out (a list whose number of rows changed is filled again). */
  void Clear();
  /** Sets the rows' gaps by which of them are shown now; changes nothing when the same rows are shown as before. */
  void Settle();

private:
  struct FRow {
    SVerticalBox::FSlot* Slot = nullptr;
    float ExtraAbove = 0.f;
  };
  float Gap = 0.f;
  TSharedPtr<SVerticalBox> Box;
  TArray<FRow> Rows;
};

/** Content that fills its row up to MaxWidth and stands at the row's left (a CSS block with `max-width`). */
TSharedRef<SWidget> UpToWidth(float MaxWidth, const TSharedRef<SWidget>& Content);

/** A checkbox with its caption for one toggle of the view's settings. A toggle sends SettingSet{id, on}. */
struct FSettingToggle {
  /** Builds the checkbox; the caption is the sheet's, a click on it toggles too. */
  TSharedRef<SWidget> Make(FCyberlaneUiContext& Context, cl::view::Text InId, const FText& Caption);
  /** Shows the frame's state of the setting; a setting the view does not list collapses the checkbox. */
  void Show(const cl::view::Frame& Frame);

private:
  std::string Id;
  TSharedPtr<SCyberlaneCheck> Check;
};

/** A slider for one number of the view's settings. Every movement sends SettingSet{id, value} in the setting's units. */
struct FSettingSlider {
  /** Builds the slider alone; the row around it (name, width, readout) is the panel's. */
  TSharedRef<SWidget> Make(FCyberlaneUiContext& Context, cl::view::Text InId);
  /** Shows range (Setting::min, max, step), value and readout; a setting the view does not list collapses Row. */
  void Show(const cl::view::Frame& Frame);

  /** The readout (Setting::valueText); the panel makes its block. */
  FViewText Readout;
  /** The row the panel put the slider into. */
  TSharedPtr<SWidget> Row;

private:
  std::string Id;
  TSharedPtr<SCyberlaneSlider> Slider;
};

/** A select for one choice of the view's settings. A choice sends SettingSet{id, choice}. */
struct FSettingSelect {
  /** Builds the select alone; the row around it is the panel's. */
  TSharedRef<SWidget> Make(FCyberlaneUiContext& Context, cl::view::Text InId);
  /** Shows the choices, the chosen one and its tooltip (Choice::tip); a setting the view does not list collapses Row. */
  void Show(const cl::view::Frame& Frame);

  /** The row the panel put the select into. */
  TSharedPtr<SWidget> Row;

private:
  std::string Id;
  /** Shared with the select's event, which needs the id of the index chosen. */
  TSharedPtr<FViewSelect> Choices;
  CyberlaneUiText::FKept Tip;
};

}  // namespace CyberlaneMenu
