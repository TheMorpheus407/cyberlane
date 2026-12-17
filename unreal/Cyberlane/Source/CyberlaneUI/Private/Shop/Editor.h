// The advanced Program editor: what its files share. EditorParts.cpp holds the small pieces (button looks, the
// editor's field, the bulleted error list, the flash ring); EditorParam.cpp one setting and the number control;
// EditorCard.cpp one block of the tree; EditorAddMenu.cpp a slot's add menu; EditorForm.cpp and EditorList.cpp the
// two views the window shows.
// Design: docs/unreal/modules/ui/shop.md, "The advanced Program editor" to EditorAddMenu.cpp.
// Browser reference: packages/client/src/shop/editor.ts, advancedEditor.ts, editorNumbers.ts, shop/editor.css.
#pragma once

#include "CoreMinimal.h"
#include "RowControls.h"
#include "client/view/editor.h"

class SBox;
class SCyberlaneCheck;
class SCyberlaneScroll;
class SCyberlaneSelect;
class SCyberlaneSlider;
class SEditableText;
class SEditorAddMenu;
class SEditorCard;
class SHorizontalBox;
class SVerticalBox;
class SWrapBox;

namespace EditorParts {
/** The default button of the shared sheet in the form's compact sizes (12 px, weight 600, raised fill, line border). */
FShopButtonLook ButtonLook(const FCyberlaneUiContext& Ui, float MinHeight, float PaddingX, float FontPx = 12.f);
/** A card's icon button (`↑`, `↓`, `✕`): transparent, second ink; bDanger: border and glyph turn bad under the pointer. */
FShopButtonLook IconButtonLook(const FCyberlaneUiContext& Ui, bool bDanger);
/** A slot's `+ Add` (also `Clear`): transparent, strong line, second ink; hover: ink, accent border. */
FShopButtonLook AddButtonLook(const FCyberlaneUiContext& Ui);
/** A chip of a set: transparent with a line border; selected: accent wash, accent border, ink. */
FShopButtonLook SetChipLook(const FCyberlaneUiContext& Ui);
/** The amount's `Scaling ▸` and the folds' heads: transparent, second ink, FontPx. */
FShopButtonLook QuietLook(const FCyberlaneUiContext& Ui, float MinHeight, float PaddingX, float FontPx);
/** The banner's `Show`: accent, underlined, no box. */
FShopButtonLook LinkLook(const FCyberlaneUiContext& Ui);
/** The small upper-case label over a header field and of a slot's head: 10 px, weight 700, tracking 0.14 em. */
FSlateFontInfo SmallLabelFont(const FCyberlaneUiStyle& Style);
/** The flash of a card or control: a ring of 2 px in Colour around Rect that shrinks to nothing as Progress goes
    from 0 to 1 (ease-out is the caller's). Nothing is painted outside 0..1. */
void PaintFlash(const ShopPaint::FPaint& Paint, const FSlateRect& Rect, const FLinearColor& Colour, float Progress);
/** Ease-out of the browser's animations (cubic-bezier(0, 0, 0.58, 1)), near enough as a cubic. */
float EaseOut(float T);
/** The application's seconds, for the widgets' own short animations. */
double AppSeconds();
/** A number as the form shows it: at most 6 decimals, no trailing zeros. */
FString NumberText(double Value);
/** The edge colour of a block's category (the root: accent). */
FLinearColor EdgeColour(const FCyberlaneUiStyle& Style, cl::view::Text Category, bool bRoot);
/** The badge `partial` of a block that is not finished: warn text and border, upper case. */
TSharedRef<SWidget> PartialBadge(const FCyberlaneUiStyle& Style);
}  // namespace EditorParts

/** What the form, its cards and their settings share while a Program is edited. Owned by the form. */
struct FEditorHost {
  FShopEnv* Env = nullptr;
  bool bReadOnly = false;
  /** The frame's display clock (the draft's flashes and notice are timed on it). */
  double Now = 0.;
  /** The card of a path, made at the first call for it; the form keeps the cards by path. */
  TFunction<TSharedRef<SEditorCard>(cl::view::Text Path)> CardAt;
  /** Scrolls a widget of the form into view by the smallest amount, once its layout exists. */
  TFunction<void(const TSharedRef<SWidget>& Widget)> Reveal;
  /** The one open add menu: the card's path and the slot, both empty for none; and the control (button and menu)
      a press outside of which closes it. */
  std::string MenuPath, MenuSlot;
  TWeakPtr<SWidget> MenuControl;
  TWeakPtr<SWidget> MenuButton;
  /** The menu is to take the focus on its first item once it has been made. */
  bool bMenuWantsFocus = false;

  bool IsMenuOpen() const { return !MenuPath.empty() || !MenuSlot.empty(); }
  bool IsMenuAt(const std::string& Path, const std::string& Slot) const { return IsMenuOpen() && MenuPath == Path && MenuSlot == Slot; }
  void OpenMenu(const std::string& Path, const std::string& Slot);
  /** Closes the menu; bRefocus gives the focus back to its `+ Add` button (Escape). */
  void CloseMenu(bool bRefocus);
  /** Undo and redo by key (Z, Y): not while read-only or while a menu is open. */
  void Undo() const;
  void Redo() const;
  /** Escape from inside a field: the add menu first, else the shop. */
  void Escape();
  const FCyberlaneUiStyle& Style() const { return Env->Style(); }
  void Send(const cl::view::Intent& Intent) const { Env->Send(Intent); }
};

DECLARE_DELEGATE_OneParam(FOnEditorFieldText, const FString&);
DECLARE_DELEGATE_OneParam(FOnEditorFieldStep, int32);

/**
 * A text field of the form: the shared field's look in the form's sizes, with what the form's fields need beyond it
 * (a face and size, right alignment, a limit, numbers only, a bad border, the gold flash). While it has the focus
 * every key typed is its text; no key reaches the game. Z and Y stay text in a text field and undo from a number field.
 */
class SEditorField : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SEditorField) : _Host(nullptr), _MinHeight(24.f), _Padding(FMargin(6.f, 0.f)), _IsNumber(false), _IsRightAligned(false) {}
  SLATE_ARGUMENT(FEditorHost*, Host)
  SLATE_ARGUMENT(FSlateFontInfo, Font)
  SLATE_ARGUMENT(FText, HintText)
  SLATE_ARGUMENT(float, MinHeight)
  SLATE_ARGUMENT(FMargin, Padding)
  /** Takes digits, sign and decimal point only; Z and Y undo and redo; Arrow Up and Down step. */
  SLATE_ARGUMENT(bool, IsNumber)
  SLATE_ARGUMENT(bool, IsRightAligned)
  /** What a typed text becomes before it is told (control characters out, a limit, lower case); unset: as typed. */
  SLATE_ARGUMENT(TFunction<FString(const FString&)>, Sanitise)
  /** Every change the player typed, after Sanitise. */
  SLATE_EVENT(FOnEditorFieldText, OnChanged)
  /** Enter, or the field lost the focus. */
  SLATE_EVENT(FOnEditorFieldText, OnCommitted)
  /** Arrow Up (+1) or Down (−1) in a number field. */
  SLATE_EVENT(FOnEditorFieldStep, OnStep)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /** The value from the frame: shown unless the player is typing here (bEvenWhileTyping writes it regardless). */
  void SetText(const FString& InText, bool bEvenWhileTyping = false);
  FString GetText() const;
  void SetIsBad(bool bInBad) { bBad = bInBad; }
  /** The error mark of a header field: a 1 px bad outline. */
  void SetHasErrorMark(bool bInMark) { bErrorMark = bInMark; }
  /** The gold ring that shrinks over 650 ms. */
  void Flash();
  void TakeFocus();
  bool HasFocus() const;

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
  void HandleChanged(const FText& NewText);
  void HandleCommitted(const FText& NewText, ETextCommit::Type How);
  bool AllowsChar(TCHAR Char) const;

  FEditorHost* Host = nullptr;
  bool bNumber = false;
  bool bBad = false;
  bool bErrorMark = false;
  bool bSetting = false;
  double FlashedAt = -1.;
  TFunction<FString(const FString&)> Sanitise;
  FOnEditorFieldText OnChanged, OnCommitted;
  FOnEditorFieldStep OnStep;
  TSharedPtr<SEditableText> Line;
};

/** A bulleted list of the view's messages in the header errors' look; collapsed while empty. */
class SEditorBullets : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SEditorBullets) : _Host(nullptr), _IsBoxed(true) {}
  SLATE_ARGUMENT(FEditorHost*, Host)
  /** Boxed: margin 6 px 0 2 px, padding, the error fill (a card's or the header's errors); else the banner's loose list. */
  SLATE_ARGUMENT(bool, IsBoxed)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void Set(cl::view::List<cl::view::Text> Lines);

private:
  FEditorHost* Host = nullptr;
  bool bBoxed = true;
  TSharedPtr<SVerticalBox> Rows;
  uint32 Shown = 0;
  bool bSet = false;
};

/** The values a number control works on (a Number setting, an amount's flat part, a scaling part, the proc). */
struct FEditorNumberModel {
  float Value = 0.f;
  float Min = 0.f, Max = 1.f, Step = 0.1f;
  cl::view::EditorParam::Scale Scale = cl::view::EditorParam::Scale::Linear;
  bool bWhole = false;
  bool bPercent = false;
  /** With bPercent: what follows the percentage; else the unit. */
  cl::view::Text Unit;
  bool bOptional = false;
  bool bSet = true;
};

DECLARE_DELEGATE_TwoParams(FOnEditorNumber, bool /*bSet*/, float /*Value*/);

/** [on/off box] [slider] [number field] [unit] (ui/shop.md, EditorParam.cpp, "Number"). */
class SEditorNumber : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SEditorNumber) : _Host(nullptr), _HasBox(false), _HasUnit(true) {}
  SLATE_ARGUMENT(FEditorHost*, Host)
  /** The on/off box of an optional number; its tooltip is `Use "<label>"`. */
  SLATE_ARGUMENT(bool, HasBox)
  SLATE_ARGUMENT(FText, BoxTip)
  SLATE_ARGUMENT(bool, HasUnit)
  /** The player changed the value or the box. Sent at most once per frame while a slider is dragged. */
  SLATE_EVENT(FOnEditorNumber, OnChanged)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void Set(const FEditorNumberModel& InModel, bool bEnabled);
  /** Once per frame: sends what a drag left to send. */
  void Flush();
  /** The control a focus request goes to: the number field. */
  void TakeFocus();

private:
  int32 Positions() const;
  int32 PositionOf(double Value) const;
  double ValueAt(int32 Position) const;
  double Clamped(double Value) const;
  void ShowValue(double Value, bool bWriteField);
  void Tell(double Value);
  void HandleSlider(float Position);
  void HandleTyped(const FString& Text);
  void HandleCommitted(const FString& Text);
  void HandleStep(int32 Direction);

  FEditorHost* Host = nullptr;
  FEditorNumberModel Model;
  bool bModelSet = false;
  FOnEditorNumber OnChanged;
  TSharedPtr<SCyberlaneCheck> Box;
  TSharedPtr<SCyberlaneSlider> Slider;
  TSharedPtr<SEditorField> Field;
  TSharedPtr<SShopLabel> Unit;
  TSharedPtr<SHorizontalBox> Dimmed;
  CyberlaneUiText::FKept KeptUnit;
  /** The value shown: the frame's, or the one the player is setting until the frame follows. */
  double Shown = 0.;
  bool bPending = false;
  double Pending = 0.;
  bool bEnabledNow = true;
};

DECLARE_DELEGATE_OneParam(FOnEditorHint, const FText&);

/** One setting of a block (ui/shop.md, EditorParam.cpp). Its kind is fixed when it is made. */
class SEditorParam : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SEditorParam) : _Host(nullptr) {}
  SLATE_ARGUMENT(FEditorHost*, Host)
  /** The pointer came over the row or the focus into it: the card shows the setting's hint. */
  SLATE_EVENT(FOnEditorHint, OnHint)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs, const cl::view::EditorParam& First, const std::string& InPath);
  void Update(const cl::view::EditorParam& Param);
  cl::view::ParamKind Kind() const { return SettingKind; }
  /** The focus goes to the setting's first control (after a block was added). */
  void TakeFocus();

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual void OnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;
  TSharedRef<SWidget> MakeControl(const cl::view::EditorParam& First);
  void UpdateSet(const cl::view::EditorParam& Param);
  void UpdateAmount(const cl::view::EditorParam& Param);
  void RebuildParts(const cl::view::EditorParam& Param);

  FEditorHost* Host = nullptr;
  std::string Path, Name;
  cl::view::ParamKind SettingKind = cl::view::ParamKind::Number;
  FOnEditorHint OnHint;
  bool bError = false;
  bool bInert = false;
  CyberlaneUiText::FKept Hint;
  TSharedPtr<SShopLabel> Label, InertWhy;
  TSharedPtr<SBox> ControlBox;
  // By kind.
  TSharedPtr<SEditorNumber> Number;
  TSharedPtr<SCyberlaneSelect> Select;
  TSharedPtr<SCyberlaneCheck> Check;
  TSharedPtr<SEditorField> KeyField;
  TSharedPtr<SWrapBox> Chips;
  TArray<TSharedPtr<SShopButton>> ChipButtons;
  TArray<std::string> OptionValues;
  TArray<double> ChipFlashedAt;
  uint32 OptionsShape = 0;
  bool bOptionsBuilt = false;
  bool bShownOn = false;
  bool bOnSet = false;
  // Amount.
  TSharedPtr<SShopButton> ScalingToggle;
  TSharedPtr<SShopLabel> AmountSummary;
  TSharedPtr<SBox> PartsBox;
  TSharedPtr<SVerticalBox> PartRows;
  TSharedPtr<SShopButton> InertPartsToggle;
  TSharedPtr<SVerticalBox> InertPartRows;
  TArray<TSharedPtr<SEditorNumber>> PartNumbers;
  TArray<std::string> PartNames;
  uint32 PartsShape = 0;
  bool bPartsBuilt = false;
  /** The scaling box is the widget's own: open at first when a part is not 0, then as the player left it. */
  bool bScalingOpen = false;
  bool bScalingDecided = false;
  bool bInertPartsOpen = false;
};

/** The menu of a slot's `+ Add` when the slot accepts several blocks (ui/shop.md, EditorAddMenu.cpp). */
class SEditorAddMenu : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SEditorAddMenu) : _Host(nullptr) {}
  SLATE_ARGUMENT(FEditorHost*, Host)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs, const std::string& InPath, const std::string& InSlot);
  /** The slot's choices of this frame; the items are made again only when the choices are others. */
  void Set(cl::view::List<cl::view::BlockChoice> Accepts);
  /** The first item takes the focus (the menu was just opened). */
  void FocusFirst();

private:
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override;
  void MoveFocus(int32 Delta);

  FEditorHost* Host = nullptr;
  std::string Path, Slot;
  TSharedPtr<SVerticalBox> List;
  TArray<TSharedPtr<SCyberlaneControl>> Items;
  TArray<std::string> Blocks;
  uint32 Shape = 0;
  bool bBuilt = false;
};

/** One block of the tree as a card (ui/shop.md, EditorCard.cpp). */
class SEditorCard : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SEditorCard) : _Host(nullptr) {}
  SLATE_ARGUMENT(FEditorHost*, Host)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /** The frame's card. The card's parts are made again only when its structure changed; else they are set. */
  void Update(const cl::view::EditorCard& Card, const cl::view::EditorDraft& Draft);
  /** A gold flash of the widget's own (the banner's `Show`, a type change the player just made). */
  void FlashNow();
  /** Gives the focus to the control the draft names: "p:<setting>", "type", "up", "down". True when it exists. */
  bool Focus(cl::view::Text Field);
  bool HasErrors() const { return bErrors; }

private:
  struct FSlotParts;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  void Rebuild(const cl::view::EditorCard& Card);
  TSharedRef<SWidget> MakeHead(const cl::view::EditorCard& Card);
  TSharedRef<SWidget> MakeSlot(const cl::view::EditorSlot& Slot, int32 Index);
  void UpdateSlot(const cl::view::EditorSlot& Slot, int32 Index);

  FEditorHost* Host = nullptr;
  std::string Path;
  uint32 Structure = 0;
  bool bBuilt = false;
  bool bRoot = false;
  bool bErrors = false;
  bool bUnknown = false;
  int32 Depth = 0;
  FLinearColor Edge = FLinearColor::White;
  // The draft's flash for this card, on the display clock; and the widget's own, on the application's.
  double FlashAt = -1.;
  bool bFlashNew = false;
  double OwnFlashAt = -1.;
  TSharedPtr<SVerticalBox> Body;
  TSharedPtr<SShopLabel> Title, Category, Cost, Summary, Unknown, HintLine;
  TSharedPtr<SWidget> PartialBadgeWidget;
  TSharedPtr<SShopBox> CostBox;
  TSharedPtr<SCyberlaneSelect> TypeSelect;
  TSharedPtr<SShopButton> UpButton, DownButton, RemoveButton;
  TSharedPtr<SEditorBullets> Errors;
  TMap<FString, TSharedPtr<SEditorParam>> Params;
  TArray<TSharedPtr<SEditorParam>> ParamOrder;
  /** For each of ParamOrder the index of its setting in the card's list (the folded ones stand last). */
  TArray<int32> ParamModel;
  TSharedPtr<SShopButton> InertToggle;
  TSharedPtr<SBox> InertBox;
  bool bInertOpen = false;
  int32 InertCount = 0;
  TArray<TSharedPtr<FSlotParts>> Slots;
  TArray<std::string> ChangeTo;
  CyberlaneUiText::FKept KeptPartialTip, KeptRemoveTip;
};

namespace EditorViews {
/** The box around either view of the editor: padding 8 px 12 px, the panel's fill, a 1 px line, radius 4. */
FShopBoxLook AreaLook();
}
