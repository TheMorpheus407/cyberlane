// The rule of the shared controls, held by a test: a setter never fires the control's event, the player's act fires
// it once, state can be read back. Design: docs/unreal/modules/ui/tokens.md, "The rule of the shared controls".
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "KeyMap.h"
#include "Misc/AutomationTest.h"
#include "SButton.h"
#include "SCheck.h"
#include "SFold.h"
#include "SIcon.h"
#include "SKeyCap.h"
#include "SProgramIcon.h"
#include "SSelect.h"
#include "SSlider.h"
#include "STab.h"
#include "STooltip.h"
#include "UiText.h"
#include "client/view/frame.h"

namespace ControlRuleTest {
/** A key pressed and released on a widget, as Slate routes it to the focused one. */
void Tap(SWidget& Widget, const FKey& Key) {
  const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
  Widget.OnKeyDown(FGeometry(), Event);
  Widget.OnKeyUp(FGeometry(), Event);
}
}  // namespace ControlRuleTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneControlRuleTest, "Cyberlane.UI.ControlRule",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCyberlaneControlRuleTest::RunTest(const FString&) {
  using ControlRuleTest::Tap;
  static const cl::view::Frame Empty;
  const FCyberlaneUiContext Context = FCyberlaneUiContext::ForPicture(Empty, FVector2D(1920., 1080.));

  // Button and tab: Enter or Space on the focused control is a click; a disabled one takes none.
  int32 Clicks = 0;
  const TSharedRef<SCyberlaneButton> Button = SNew(SCyberlaneButton).Context(&Context).Text(INVTEXT("Join room")).OnClicked_Lambda([&Clicks] { ++Clicks; });
  Tap(*Button, EKeys::Enter);
  Tap(*Button, EKeys::SpaceBar);
  TestEqual(TEXT("a button is clicked by Enter and by Space"), Clicks, 2);
  Button->SetEnabled(false);
  Tap(*Button, EKeys::Enter);
  TestEqual(TEXT("a disabled button is not clicked"), Clicks, 2);

  const TSharedRef<SCyberlaneTab> Tab = SNew(SCyberlaneTab).Context(&Context).Text(INVTEXT("Settings")).OnClicked_Lambda([&Clicks] { ++Clicks; });
  Tab->SetIsCurrent(true);
  TestTrue(TEXT("a tab's current state is read back"), Tab->IsCurrent());
  TestEqual(TEXT("making a tab current is no click"), Clicks, 2);

  // Check: the setter is silent, the player's toggle tells the new state.
  TArray<bool> Checks;
  const TSharedRef<SCyberlaneCheck> Check = SNew(SCyberlaneCheck).Context(&Context).Label(INVTEXT("Lock camera")).OnCheckChanged_Lambda([&Checks](bool bNow) { Checks.Add(bNow); });
  Check->SetIsChecked(true);
  TestTrue(TEXT("a check's state is read back"), Check->IsChecked());
  TestEqual(TEXT("SetIsChecked tells nobody"), Checks.Num(), 0);
  Tap(*Check, EKeys::SpaceBar);
  TestTrue(TEXT("a toggle tells the new state once"), Checks.Num() == 1 && !Checks[0] && !Check->IsChecked());
  TestTrue(TEXT("a check is focusable unless told"), Check->SupportsKeyboardFocus());
  const TSharedRef<SCyberlaneCheck> Switch = SNew(SCyberlaneCheck).Context(&Context).IsFocusable(false);
  TestFalse(TEXT("a switch over the match never takes the focus"), Switch->SupportsKeyboardFocus());

  // Slider: SetValue is silent and clamps; an arrow key moves by the step and tells; the ends hold.
  TArray<float> Values;
  const TSharedRef<SCyberlaneSlider> Slider =
      SNew(SCyberlaneSlider).Context(&Context).MinValue(0.f).MaxValue(10.f).StepSize(2.f).Value(4.f).OnValueChanged_Lambda([&Values](float Now) { Values.Add(Now); });
  Slider->SetValue(40.f);
  TestEqual(TEXT("SetValue clamps to the range"), Slider->GetValue(), 10.f);
  TestEqual(TEXT("SetValue tells nobody"), Values.Num(), 0);
  Tap(*Slider, EKeys::Left);
  TestTrue(TEXT("an arrow key steps and tells"), Values.Num() == 1 && Values[0] == 8.f);
  Tap(*Slider, EKeys::End);
  Tap(*Slider, EKeys::Right);
  TestTrue(TEXT("at the end a step tells nothing more"), Values.Num() == 2 && Values[1] == 10.f);

  // Select: options and choice are set silently; on the closed box Down chooses the next option at once.
  TArray<int32> Choices;
  const TSharedRef<SCyberlaneSelect> Select = SNew(SCyberlaneSelect)
                                                  .Context(&Context)
                                                  .Options({INVTEXT("Low"), INVTEXT("Medium"), INVTEXT("High")})
                                                  .SelectedIndex(1)
                                                  .OnSelectionChanged_Lambda([&Choices](int32 Index) { Choices.Add(Index); });
  Select->SetSelectedIndex(0);
  TestEqual(TEXT("SetSelectedIndex is read back"), Select->GetSelectedIndex(), 0);
  Select->SetSelectedIndex(7);
  TestEqual(TEXT("an index outside the options is no choice"), Select->GetSelectedIndex(), int32(INDEX_NONE));
  TestEqual(TEXT("SetSelectedIndex tells nobody"), Choices.Num(), 0);
  Select->SetSelectedIndex(1);
  Tap(*Select, EKeys::Down);
  Tap(*Select, EKeys::Down);
  TestTrue(TEXT("Down on the closed box chooses the next option and stops at the last"), Choices.Num() == 1 && Choices[0] == 2 && Select->GetSelectedIndex() == 2);
  Select->SetOptions({INVTEXT("Low"), INVTEXT("Medium")});
  TestEqual(TEXT("a choice that no longer exists is dropped"), Select->GetSelectedIndex(), int32(INDEX_NONE));

  // Fold: the open state is set, read and told, also when the screen sets it; setting the same state tells nothing.
  TArray<bool> Opens;
  const TSharedRef<SCyberlaneFold> Fold = SNew(SCyberlaneFold).Context(&Context).IsOpen(true).OnOpenChanged_Lambda([&Opens](bool bNow) { Opens.Add(bNow); });
  TestTrue(TEXT("a fold starts as told, and is not told of its start"), Fold->IsOpen() && Opens.Num() == 0);
  Fold->SetIsOpen(true);
  TestEqual(TEXT("the state it already has tells nothing"), Opens.Num(), 0);
  Fold->SetIsOpen(false);
  TestTrue(TEXT("SetIsOpen tells the change"), Opens.Num() == 1 && !Opens[0] && !Fold->IsOpen());

  // Key cap: only the button variant is a control.
  const TSharedRef<SCyberlaneKeyCap> Cap = SNew(SCyberlaneKeyCap).Context(&Context).Label(INVTEXT("Q"));
  TestFalse(TEXT("an inline cap takes no focus"), Cap->SupportsKeyboardFocus());
  const TSharedRef<SCyberlaneKeyCap> Bind =
      SNew(SCyberlaneKeyCap).Context(&Context).Variant(ECyberlaneKeyCapVariant::Button).Label(INVTEXT("Q")).WaitingText(INVTEXT("Press a key")).OnClicked_Lambda([&Clicks] { ++Clicks; });
  Tap(*Bind, EKeys::Enter);
  Bind->SetIsWaitingForKey(true);
  TestTrue(TEXT("the key list's button is clicked and waits when told"), Clicks == 3 && Bind->IsWaitingForKey() && Bind->SupportsKeyboardFocus());

  // The tooltip's text lives on the widget.
  CyberlaneTooltip::SetText(*Button, INVTEXT("Opens the room"));
  TestEqual(TEXT("a widget's tooltip text is read back"), CyberlaneTooltip::TextOf(*Button).ToString(), FString(TEXT("Opens the room")));
  CyberlaneTooltip::SetText(*Button, FText::GetEmpty());
  TestTrue(TEXT("an empty text takes the tooltip away"), CyberlaneTooltip::TextOf(*Button).IsEmpty());

  // Names resolved once: icons, tiles, key labels, kept texts.
  TestTrue(TEXT("a line icon is found by its name"), CyberlaneIcon::Find(ECyberlaneIconFamily::Line, cl::view::Text("shop")).Index != INDEX_NONE);
  const CyberlaneIcon::FGlyph Unknown = CyberlaneIcon::Find(ECyberlaneIconFamily::Buff, cl::view::Text("vault"));
  TestTrue(TEXT("an unknown buff shows its upper-case initial"), Unknown.Index == INDEX_NONE && Unknown.Initial == TEXT('V'));
  TestTrue(TEXT("the stun's glyph turns, the slow's does not"),
           CyberlaneIcon::Spins(CyberlaneIcon::FindStatus(cl::view::StatusKind::Stun)) && !CyberlaneIcon::Spins(CyberlaneIcon::FindStatus(cl::view::StatusKind::Slow)));
  const CyberlaneProgramIcon::FTile Tile = CyberlaneProgramIcon::Find("tile:control/03", "tech");
  TestTrue(TEXT("a shop row's tile id and the view's tint are understood"), Tile == CyberlaneProgramIcon::Find("control/03", "tech") && Tile.Tint == 2 && Tile.Index == 16 + 2);
  TestEqual(TEXT("an empty icon id is no tile"), CyberlaneProgramIcon::Find("", "").Index, int32(INDEX_NONE));
  TestEqual(TEXT("an unknown tile is the fallback utility/15"), CyberlaneProgramIcon::Find("nowhere/99", "").Index, 2 * 16 + 14);
  TestEqual(TEXT("key label of a letter with Shift"), CyberlaneKeyMap::Label("KeyQ", true).ToString(), FString(TEXT("Shift+Q")));
  TestEqual(TEXT("key label of Escape"), CyberlaneKeyMap::Label("Escape").ToString(), FString(TEXT("Esc")));
  TestEqual(TEXT("code of a pressed arrow"), CyberlaneKeyMap::CodeOf(EKeys::Up), FString(TEXT("ArrowUp")));
  TestTrue(TEXT("a modifier alone and F11 are refused"), CyberlaneKeyMap::IsRefused(EKeys::LeftShift) && CyberlaneKeyMap::IsRefused(EKeys::F11) && !CyberlaneKeyMap::IsRefused(EKeys::Q));
  CyberlaneUiText::FKept Kept;
  TestTrue(TEXT("a kept text reports its first value and a change, and nothing in between"), Kept.Set("LUX") && !Kept.Set("LUX") && Kept.Set("HUSH") && Kept.Get().ToString() == TEXT("HUSH"));
  return true;
}
#endif
