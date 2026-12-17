// The body of the Keys tile and the "Keys" fold of the in-match menu: the actions with their keys, rebinding, the
// attack-move click option, the reset and the note.
// Design: docs/unreal/modules/ui/menus.md, section KeyPanel.cpp; docs/unreal/modules/ui/tokens.md, section KeyMap;
// docs/unreal/modules/settings/sheet.md, section 8. Browser reference: menu/keyPanel.ts, menu/keyPanelModel.ts:46-49,
// keybindings.ts:77-100, ui/keys.css.
#include "MenuParts.h"
#include "SettingRows.h"

#include "Common/KeyMap.h"
#include "Common/SButton.h"
#include "Common/SKeyCap.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SBoxPanel.h"

#include <cstdlib>
#include <string>

namespace KeyPanel {

constexpr float ListMaxWidth = 460.f;
// The panel is updated once per frame while it is seen; after this many frames without an update it is not seen.
constexpr uint64 UnseenAfterFrames = 2;
// A Program slot takes the plain key: Shift is its second layer. A script's key is no Program slot, whatever its id.
constexpr cl::view::Text ProgramPrefix = "program", ScriptCategory = "scriptKeys";
// The first layer's slots; the second layer (13 to 24) is the same key with Shift and has no row (menu/keyPanelModel.ts).
constexpr int32 FirstLayerSlots = 12;

// A key setting that is a row of the list: every one but the second layer of the Program slots, which the client
// lists only so that the game reads their keys.
bool IsRow(const cl::view::Setting& Setting) {
  if (Setting.kind != cl::view::SettingKind::Key) return false;
  if (Setting.category == ScriptCategory || !Setting.id.starts_with(ProgramPrefix)) return true;
  const std::string Number(Setting.id.substr(ProgramPrefix.size()));
  return Number.empty() || std::atoi(Number.c_str()) <= FirstLayerSlots;
}

class SKeyPanel;

/**
 * Takes the keyboard ahead of every widget and of the game while a key button waits. The engine asks its input
 * pre-processors before it routes a key (FSlateApplication::ProcessKeyDownEvent), so a key taken here reaches
 * neither the focused widget nor the viewport, whose player controller turns keys into the match's intents.
 * It is registered only for that time (the panel registers and removes it).
 */
class FKeyWait final : public IInputProcessor {
public:
  explicit FKeyWait(SKeyPanel& InPanel) : Panel(&InPanel) {}
  /** The panel died; the processor may be held by the application for the rest of an event. */
  void Forget() { Panel = nullptr; }

  virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override;
  virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override;
  virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override;
  virtual const TCHAR* GetDebugName() const override { return TEXT("CyberlaneKeyWait"); }

private:
  SKeyPanel* Panel = nullptr;
};

class SKeyPanel final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SKeyPanel) {}
  SLATE_END_ARGS()

  virtual ~SKeyPanel() override {
    if (!Wait) return;
    Wait->Forget();
    if (bRegistered && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Wait);
  }

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    List = SNew(CyberlaneMenu::SCyberlaneRowStack).Gap(Style.S1);
    Note.Block = CyberlaneMenu::Note(InContext);
    Stack = SNew(CyberlaneMenu::SCyberlaneRowStack).Gap(Style.S3);
    Stack->Add(CyberlaneMenu::UpToWidth(ListMaxWidth, List.ToSharedRef()));
    Stack->Add(AttackMoveClick.Make(InContext, "attackMoveClick", INVTEXT("Shift + right click attack-moves")), 0.f, HAlign_Left);
    Stack->Add(SNew(SCyberlaneButton).Context(&InContext).Text(INVTEXT("Reset keys")).OnClicked_Lambda([this] {
                 // "Reset keys" ends a wait.
                 EndWait();
                 Context->Send(cl::view::KeysReset{});
               }),
               0.f, HAlign_Left);
    const TSharedRef<SWidget> NoteBox = CyberlaneMenu::UpToWidth(ListMaxWidth, Note.Block.ToSharedRef());
    NotePlace = NoteBox;
    Stack->Add(NoteBox);
    ChildSlot[Stack.ToSharedRef()];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::Settings& Model = Now.Frame->settings;
    SeenAtFrame = GFrameCounter;

    int32 Count = 0;
    for (const cl::view::Setting& Setting : Model.settings) Count += IsRow(Setting) ? 1 : 0;
    if (Count != Rows.Num()) Rebuild(Count);

    // The rows are the view's key settings in the view's order; a row is told apart by its action.
    int32 Index = 0;
    bool bWaitingListed = false;
    for (const cl::view::Setting& Setting : Model.settings) {
      if (!IsRow(Setting)) continue;
      FRow& Row = Rows[Index++];
      if (Row.Action != Setting.id) Row.Action.assign(Setting.id);
      Row.bPlainKeyOnly = Setting.category != ScriptCategory && Setting.id.starts_with(ProgramPrefix);
      Row.Title.Show(Setting.label);
      if (!Row.bLabelled || Row.Key != Setting.key || Row.bShift != Setting.shift) {
        Row.Key.assign(Setting.key);
        Row.bShift = Setting.shift;
        Row.bLabelled = true;
        Row.Cap->SetLabel(CyberlaneKeyMap::Label(Setting.key, Setting.shift));
      }
      const bool bWaits = bWaiting && Row.Action == WaitingAction;
      Row.Cap->SetIsWaitingForKey(bWaits);
      bWaitingListed |= bWaits;
    }
    // The action that waited is no row any more (a script's keys went with its package).
    if (bWaiting && !bWaitingListed) EndWait();

    AttackMoveClick.Show(*Now.Frame);
    Note.Show(Model.keysNote);
    NotePlace->SetVisibility(Note.IsEmpty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    Stack->Settle();
  }

  // ---- What the processor asks while it is registered.

  /** A key went down. True: the key is taken and nobody else sees it. */
  bool TakeKeyDown(const FKeyEvent& Event) {
    const FKey Key = Event.GetKey();
    // The key that ended the wait repeats while it is held: those belong to the wait too.
    if (!bWaiting) return Key == TakenKey;
    // Escape ends the wait and leaves the key as it was.
    if (Key == EKeys::Escape) {
      TakenKey = Key;
      EndWait();
      return true;
    }
    // Refused, the wait goes on: a press with Ctrl, Alt or the system key, a modifier alone, CapsLock, F11, a key
    // without a position code.
    if (Event.IsControlDown() || Event.IsAltDown() || Event.IsCommandDown() || CyberlaneKeyMap::IsRefused(Key)) return true;
    Context->Send(cl::view::KeyBind{WaitingAction, TCHAR_TO_UTF8(*CyberlaneKeyMap::CodeOf(Key)), Event.IsShiftDown() && !bWaitingPlainKeyOnly});
    TakenKey = Key;
    EndWait();
    return true;
  }

  /** A key came up. The release of the key that ended the wait is taken with its press; every other release passes. */
  bool TakeKeyUp(const FKeyEvent& Event) {
    if (!TakenKey.IsValid() || Event.GetKey() != TakenKey) return false;
    TakenKey = EKeys::Invalid;
    if (!bWaiting) Unregister();
    return true;
  }

  /** Once per frame of the application: a wait does not outlive the sight of its button (a closed tile or menu). */
  void WatchWait() {
    if (GFrameCounter <= SeenAtFrame + UnseenAfterFrames) return;
    TakenKey = EKeys::Invalid;
    EndWait();
  }

private:
  struct FRow {
    CyberlaneMenu::FViewText Title;
    TSharedPtr<SCyberlaneKeyCap> Cap;
    /** The action (Setting::id) and the binding the cap shows. */
    std::string Action, Key;
    bool bShift = false, bLabelled = false;
    /** A Program slot of the first layer: Shift is not part of its binding. */
    bool bPlainKeyOnly = false;
  };

  /** The list with Count rows; what they show comes with the update that follows. */
  void Rebuild(int32 Count) {
    const FCyberlaneUiStyle& Style = *Context->Style;
    List->Clear();
    Rows.Reset(Count);
    for (int32 Index = 0; Index < Count; ++Index) {
      FRow& Row = Rows.Emplace_GetRef();
      Row.Title.Block = CyberlaneMenu::Text(*Context, Style.TSmall, 400, Style.CInk2);
      Row.Title.bCollapseWhenEmpty = false;
      List->Add(SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Row.Title.Block.ToSharedRef()]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S3, 0.f, 0.f, 0.f)[
          SAssignNew(Row.Cap, SCyberlaneKeyCap).Context(Context).Variant(ECyberlaneKeyCapVariant::Button).WaitingText(INVTEXT("Press a key"))
            .OnClicked_Lambda([this, Index] { StartWait(Index); })
        ]);
    }
  }

  /** A click on a key button: it waits for the next key; a button that waited before stops. */
  void StartWait(int32 Index) {
    if (!Rows.IsValidIndex(Index) || Rows[Index].Action.empty()) return;
    WaitingAction = Rows[Index].Action;
    bWaitingPlainKeyOnly = Rows[Index].bPlainKeyOnly;
    bWaiting = true;
    TakenKey = EKeys::Invalid;
    SeenAtFrame = GFrameCounter;
    for (int32 Other = 0; Other < Rows.Num(); ++Other) Rows[Other].Cap->SetIsWaitingForKey(Other == Index);
    if (bRegistered || !FSlateApplication::IsInitialized()) return;
    if (!Wait) Wait = MakeShared<FKeyWait>(*this);
    // First of the game's processors: nothing of the game sees the key before the wait.
    bRegistered = FSlateApplication::Get().RegisterInputPreProcessor(Wait, 0);
  }

  /** The wait is over; the processor stays only until the key that ended it is released. */
  void EndWait() {
    if (bWaiting) {
      bWaiting = false;
      for (FRow& Row : Rows) Row.Cap->SetIsWaitingForKey(false);
    }
    if (!TakenKey.IsValid()) Unregister();
  }

  void Unregister() {
    if (!bRegistered) return;
    bRegistered = false;
    if (FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Wait);
  }

  FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<CyberlaneMenu::SCyberlaneRowStack> Stack, List;
  TArray<FRow> Rows;
  CyberlaneMenu::FSettingToggle AttackMoveClick;
  CyberlaneMenu::FViewText Note;
  TSharedPtr<SWidget> NotePlace;

  // The wait.
  TSharedPtr<FKeyWait> Wait;
  bool bRegistered = false, bWaiting = false, bWaitingPlainKeyOnly = false;
  std::string WaitingAction;
  /** The key whose press ended the wait, until it is released. */
  FKey TakenKey = EKeys::Invalid;
  uint64 SeenAtFrame = 0;
};

void FKeyWait::Tick(const float, FSlateApplication&, TSharedRef<ICursor>) {
  if (Panel) Panel->WatchWait();
}

bool FKeyWait::HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) {
  return Panel && Panel->TakeKeyDown(Event);
}

bool FKeyWait::HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& Event) {
  return Panel && Panel->TakeKeyUp(Event);
}

}  // namespace KeyPanel

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeKeyPanel(FCyberlaneUiContext& Context) {
  return SNew(KeyPanel::SKeyPanel, Context);
}
