// What the rows of the sheet share: the state of one open shop, the row's base (hover, cursor, keys, inspector,
// flash, badge, error box), pips, the price column, the − and + with hold to repeat, the single button.
// Design: docs/unreal/modules/ui/shop.md, sections "What all rows share", "The keyboard cursor", RowControls.cpp.
// Browser reference: packages/client/src/shop/sheetControls.ts, sheetHold.ts, sheetNav.ts, ui/shop-controls.css.
#pragma once

#include "CoreMinimal.h"
#include "ShopParts.h"

class SShopStepButton;

/**
 * A − or + held down (ui/shop.md, "Hold to repeat"): the first step went out on the press; 380 ms later the first
 * repeat, then one every 140 ms. One hold at most; the window steps it once per frame.
 */
class FShopHold {
public:
  /** A repeating button was pressed and has sent its first step. A new press ends the old hold. */
  void Begin(const std::string& InRow, bool bInUp);
  /** Released, cancelled, the window lost the focus, the shop closed or changed its view. */
  void End() { bHeld = false; }
  bool IsHeld() const { return bHeld; }
  /** Once per frame: stops when the sheet says so, sends the repeats that are due. */
  void Step(const cl::view::Frame& Frame, const FCyberlaneUiContext& Ui);

private:
  std::string Row;
  bool bUp = false;
  bool bHeld = false;
  /** Real seconds since the press, and when the next repeat is due on that clock. */
  double Elapsed = 0.;
  double NextAt = 0.;
  /** A repeat came due while a purchase was pending: it goes out the moment the purchase settles. */
  bool bOwed = false;
  bool bWasPending = false;
};

/** What floats over the panels for one button: the refund pop, or the sell lock's box. Painted by the window. */
struct FShopFloat {
  TWeakPtr<const SWidget> Anchor;
  FText Text;
  /** Above the button with the caret below it (the last row of a panel); else under it. */
  bool bAbove = false;
  /** The sell lock's box (panel fill, plain text) in place of the pop. */
  bool bLockBox = false;
  /** When it appeared (application seconds): the pop fades in over 90 ms. */
  double Since = 0.;
};

/** One open shop: what its window, panels, rows and their buttons share. Owned by the window, which outlives them. */
struct FShopEnv {
  const FCyberlaneUiContext* Ui = nullptr;
  FShopHold Hold;
  FShopFloat Float;
  /** The frame's display clock and whether a purchase is on its way; set by the window before the panels update. */
  double Now = 0.;
  bool bPending = false;
  /** The row the pointer is over or the focus is in (its key and its panel: 0 body, 1 Programs, 2 passives), for
      the inspector; and when the last one was left (application seconds). */
  std::string Inspected;
  int32 InspectedPanel = INDEX_NONE;
  double InspectLeftAt = 0.;
  /** The player moved the cursor (a key, a press on a row, Arrow Down in the filter): the row that becomes active
      takes the keyboard focus even out of a text field; by the pointer it takes it without the focus ring. */
  bool bCursorWanted = false;
  bool bCursorByPointer = false;
  /** A list is to scroll after the next update: the one under this row to its top (its filter changed), or the one
      this row is in to its top or end (Home, End). */
  std::string ListTopUnder;
  std::string ListEndOf;
  bool bListToEnd = false;
  /** The cursor is to go to the first row that can have it after this row (Arrow Down in a list's search box). */
  std::string CursorFirstUnder;
  /** The window is the build-order editor's: closing it is OrderClose, not ShopToggle. */
  bool bOrderEditor = false;

  /** Escape, wherever it is typed: the shop closes (in the build-order editor: that editor, without saving). */
  void SendClose() const;

  /** Sends a cursor move and remembers that the player asked for it. */
  void MoveCursor(const cl::view::Intent& Intent, bool bByPointer);

  const FCyberlaneUiStyle& Style() const { return *Ui->Style; }
  float Vw(float Min, float Share, float Max) const { return ShopParts::Vw(*Ui, Min, Share, Max); }
  float Vh(float Min, float Share, float Max) const { return ShopParts::Vh(*Ui, Min, Share, Max); }
  /** The sheet's breakpoint: a viewport of at most 860 px height tightens the stat rows. */
  bool IsLow() const { return Ui->Viewport.Y <= 860.; }
  void Send(const cl::view::Intent& Intent) const { Ui->Send(Intent); }
  /** A row took or lost the pointer or the focus: tells the client (ShopInspect) and the inspector. */
  void Inspect(const std::string& Row, int32 Panel);
  void InspectNone(const std::string& Row);
};

/** The dots of a level (ui/shop.md, "Pips"). */
class SShopPips : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SShopPips) : _Env(nullptr) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  void Set(const cl::view::Pips& InPips);

private:
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  cl::view::Pips Pips;
  float Dot = 5.83f;
};

/** The price column: the coin and the price; `Max` plain; a switch that pays back in the ok colour without a coin. */
class SShopPrice : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SShopPrice) : _Env(nullptr) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /** The row's price fields. An empty price leaves the column's width empty. */
  void Set(const cl::view::ShopRow& Row);

private:
  FShopEnv* Env = nullptr;
  TSharedPtr<SShopCoin> Coin;
  TSharedPtr<SShopLabel> Amount;
  int32 ShownLook = INDEX_NONE;
};

/** What a step button shows. */
enum class EShopStepGlyph : uint8 {
  Minus,
  Plus,
  /** The single button of a selector option. */
  Check,
  /** The single button of an option that pays back: `↩` on the minus look. */
  Back,
  /** A recharge source's remove button: `×` on the minus look. */
  Remove
};

/**
 * One − or + (or a row's single button). It shows a `view::Step` (or a `RowChoice` for the remove button) in the
 * sheet's states and tells its row when it is to act: at the press for a repeating button, at the release else.
 */
class SShopStepButton : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SShopStepButton) : _Env(nullptr), _Glyph(EShopStepGlyph::Plus), _IsSub(false), _Width(0.f) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_ARGUMENT(EShopStepGlyph, Glyph)
  /** The lower button of a sub row. */
  SLATE_ARGUMENT(bool, IsSub)
  /** Another width than the pair's (the remove button); 0 for the pair's. */
  SLATE_ARGUMENT(float, Width)
  /** The button acts: `bRepeat` false. (Repeats are sent by the hold.) */
  SLATE_EVENT(FSimpleDelegate, OnStep)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /**
   * The step this button stands for. bRepeats: it repeats while held (and then acts at the press). bOpensWhileLocked:
   * the empty slot's +, which stays enabled under a lock and is gold only without one. RowKey names the row for the hold.
   */
  void Set(const cl::view::Step& Step, const std::string& RowKey, bool bRepeats, bool bOpensWhileLocked = false);
  /** The remove button of a recharge source: enabled, tooltip, pop and countdown label from the choice. */
  void SetChoice(const cl::view::RowChoice& Choice);
  void SetGlyph(EShopStepGlyph InGlyph);
  /** The pop goes above the button (the last row of a panel). */
  void SetPopAbove(bool bAbove) { bPopAbove = bAbove; }
  bool IsUp() const { return Glyph == EShopStepGlyph::Plus || Glyph == EShopStepGlyph::Check; }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;
  virtual FCyberlaneFocusRing FocusRing() const override { return {2.f, -4.f}; }
  virtual bool ShiftsWhenPressed() const override { return false; }
  virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;
  virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual void OnMouseLeave(const FPointerEvent& Event) override;
  virtual FReply OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override;
  virtual void OnFocusLost(const FFocusEvent& Event) override;
  /** Minus look (also Back and Remove) or plus look. */
  bool IsMinusLook() const { return Glyph == EShopStepGlyph::Minus || Glyph == EShopStepGlyph::Back || Glyph == EShopStepGlyph::Remove; }
  /** Shows or takes back this button's pop or lock box, by pointer and focus. */
  void Float(bool bShow);

  FShopEnv* Env = nullptr;
  EShopStepGlyph Glyph = EShopStepGlyph::Plus;
  bool bSub = false;
  float Width = 0.f;
  FSimpleDelegate OnStep;
  std::string RowKey;
  // From the step.
  bool bLit = false;          // can be taken: the enabled look
  bool bRepeats = false;
  bool bPopAbove = false;
  int32 Missing = 0;          // whole Credits short; drawn under the glyph
  int32 LockedSeconds = 0;    // a sell lock: the seconds left in place of the glyph
  CyberlaneUiText::FKept KeptTip, KeptPop, KeptLock;
  /** What stands in place of the glyph or under it (the countdown, the missing Credits), measured when it changes. */
  FString Figure;
  FVector2D FigureSize = FVector2D::ZeroVector;
  FString GlyphText;
  FVector2D GlyphSize = FVector2D::ZeroVector;
  FSlateFontInfo GlyphFont, FigureFont;
  /** The press already acted (a repeating button): the release must not act again. */
  bool bActedOnPress = false;
  bool bPointerOver = false;
};

/** The pair of a buyable row: − left of +, gap 4. */
class SShopStepPair : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SShopStepPair) : _Env(nullptr), _IsSub(false) {}
  SLATE_ARGUMENT(FShopEnv*, Env)
  SLATE_ARGUMENT(bool, IsSub)
  /** What the + does in place of sending the step up (the empty slot's + opens its drawer). */
  SLATE_EVENT(FSimpleDelegate, OnPlus)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs);
  /** Both sides from the row. bRepeat: the kind repeats while held (never while `down.sells`). */
  void Set(const cl::view::ShopRow& Row, bool bRepeat, bool bOpensWhileLocked = false);
  void SetPopAbove(bool bAbove);
  SShopStepButton& Minus() { return *MinusButton; }
  SShopStepButton& Plus() { return *PlusButton; }

private:
  FShopEnv* Env = nullptr;
  std::string RowKey;
  FSimpleDelegate OnPlus;
  TSharedPtr<SShopStepButton> MinusButton, PlusButton;
};

/** How a row's line is laid out and what a press on it does. */
struct FShopRowOptions {
  /** A sub row: padding 1.5 px 4 px, the quieter bottom line. */
  bool bSub = false;
  /** Padding in place of the sheet row's; unset: by bSub. */
  TOptional<FMargin> Padding;
  /** The bottom line; unset: by bSub. Transparent for none. */
  TOptional<FLinearColor> BottomLine;
  /** The bottom line under the pointer, where it differs (a group header's). */
  TOptional<FLinearColor> HoveredBottomLine;
  /** Fill under the pointer. */
  bool bHover = true;
  /** A press on the row sends ShopRowToggle when the row is expandable. */
  bool bClickToggles = false;
  float Opacity = 1.f;
};

/**
 * The base of every row widget. A row is kept by its key and shown again each frame through `Update`; the base takes
 * what all rows share (cursor, keys, inspector, notices) and `Show` what the kind draws.
 */
class SShopRow : public SCompoundWidget {
public:
  /** The frame's row. Cheap when nothing changed. */
  void Update(const cl::view::ShopRow& Row);
  const std::string& Key() const { return RowKey; }
  cl::view::RowKind Kind() const { return RowKind; }
  bool IsActive() const { return bActive; }
  bool IsExpanded() const { return bExpanded; }
  /** The panel the row is in: 0 body, 1 Programs, 2 passives. */
  void SetPanel(int32 InPanel) { Panel = InPanel; }
  /** The row is the last of its panel: its refund pop opens upwards. */
  virtual void SetPopAbove(bool /*bAbove*/) {}
  /** The row heads an open block: its bottom line takes the block's colour (transparent: its own again). */
  void SetHeadLine(const FLinearColor& Colour) { HeadLine = Colour; }
  /** The pills of a strip, handed to the strip's row by the panel. */
  virtual void SetStripPills(const TArray<TSharedRef<SShopRow>>& /*Pills*/) {}

  /** Only the row with the cursor takes the focus: Tab enters a panel at that row (the sheet's one tab stop per panel). */
  virtual bool SupportsKeyboardFocus() const override { return bNavigable && bActive; }

protected:
  /** Called first by a row's Construct: from here on the row knows its shop and its fonts. */
  void BeginRow(FShopEnv& InEnv, const FShopRowOptions& InOptions);
  /** Called last by a row's Construct with its line: the parts left to right. */
  void ConstructRow(const TSharedRef<SWidget>& Line);
  /** What the kind draws of the row. */
  virtual void Show(const cl::view::ShopRow& Row) = 0;
  /** `+`, `=` or numpad + on the row: by default the step up, else opening it. */
  virtual void OnPlusKey();
  virtual void OnMinusKey();

  FShopEnv& Env() const { return *ShopEnv; }
  /** The fonts and colours of the identity column. */
  FSlateFontInfo NameFont(bool bDim = false) const;
  FSlateFontInfo SecondLineFont() const;
  bool IsSub() const { return bSub; }
  /** The name of the identity column (the dim variant: second ink, lighter) and the line under it. */
  TSharedRef<SShopLabel> MakeName(bool bDim = false) const;
  TSharedRef<SShopLabel> MakeSecondLine() const;
  /** The identity column: the name over the second line, gap 1; it takes the row's free width. */
  TSharedRef<SWidget> MakeIdent(const TSharedRef<SWidget>& Name, const TSharedRef<SWidget>& Second) const;
  /** The gap between a row's parts. */
  float Gap() const;
  /** A slot's key cap around its label; quiet: the empty slot's (line border, second ink). */
  TSharedRef<SWidget> MakeKeyCap(TSharedPtr<SShopLabel>& OutLabel, bool bQuiet = false) const;
  void SendStep(bool bUp) const;
  void SendToggle() const;
  void SendChoice(const std::string& Id) const;

  // SWidget
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
  virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual void OnMouseLeave(const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override;
  virtual void OnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent) override;
  virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }

private:
  FShopEnv* ShopEnv = nullptr;
  FMargin LinePadding;
  float LineOpacity = 1.f;
  std::string RowKey;
  cl::view::RowKind RowKind = cl::view::RowKind::Note;
  int32 Panel = INDEX_NONE;
  bool bSub = false;
  bool bHover = true;
  bool bClickToggles = false;
  FLinearColor BottomLine = FLinearColor::Transparent;
  FLinearColor HoveredBottomLine = FLinearColor::Transparent;
  FLinearColor HeadLine = FLinearColor::Transparent;
  // From the frame.
  bool bNavigable = false;
  bool bActive = false;
  bool bExpandable = false;
  bool bExpanded = false;
  bool bUpTakeable = false;
  bool bDownTakeable = false;
  bool bInspectable = false;
  /** The focus is on the row or in it; the ring shows when it did not come by the pointer. */
  bool bFocusInside = false;
  bool bFocusRing = false;
  /** When the pointer came or went (application seconds): the hover fill moves over 100 ms. */
  double HoverChangedAt = 0.;
  bool bPointerOver = false;
  // The notice: a flash and a badge from `at`, or the error box.
  cl::view::RowNotice::Kind NoticeKind = cl::view::RowNotice::Kind::None;
  double NoticeAt = 0.;
  CyberlaneUiText::FKept NoticeText;
  TSharedPtr<class SBox> LineBox;
  TSharedPtr<SShopBox> ErrorBox;
  TSharedPtr<SShopLabel> ErrorText;
};
