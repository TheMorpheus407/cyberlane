// What the files of Private/Menu draw alike: a text of the view in a text block, the text styles of
// ui/menus.md section 0.2 that Common/ does not have, the boxes of the menu, pictures drawn "cover" or "contain",
// text with the sheet's soft shadows, the colours of the sheet that are no token of the style yet, and the hub's
// pieces (the drawer, the entry card, the name and code fields, the wordmark block).
// Design: docs/unreal/modules/ui/menus.md, section 0. Browser reference: ui/menu.css, ui/menu-room.css,
// ui/loading.css (the later loading screen).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Common/UiBrushes.h"
#include "Common/SControl.h"
#include "Common/UiText.h"

#include <string>

class SBox;
class SCyberlaneButton;
class SCyberlaneField;
class SCyberlaneMenuPart;
class SCyberlaneSelect;

namespace CyberlaneMenu {

// ---- Texts of the view.

/**
 * A text block that shows a text of the view (converted through CyberlaneUiText). Show rewrites the block only when
 * the view's text differs from the one shown, so a screen may call it every frame.
 */
struct FViewText {
  TSharedPtr<STextBlock> Block;
  /** "Shown upper case" of the sheet: a transform of the widget, the string stays as the view has it. */
  bool bUpper = false;
  /** An empty text collapses the block (it then takes no room in a row or column). */
  bool bCollapseWhenEmpty = true;

  /** True when the block's text changed. */
  bool Show(cl::view::Text Value);
  bool IsEmpty() const { return Kept.Get().IsEmpty(); }

private:
  CyberlaneUiText::FKept Kept;
};

/**
 * A select that shows a list of choices of the view. Show refills the options only when their labels changed and
 * sets the choice; IdAt gives the id to send for the index the player chose.
 */
struct FViewSelect {
  TSharedPtr<SCyberlaneSelect> Select;
  void Show(cl::view::List<cl::view::Choice> Choices);
  /** The id of the option at Index as of the last Show; empty outside the list. */
  std::string IdAt(int32 Index) const;
  /** The id of the option now chosen; empty for none. */
  std::string ChosenId() const;

private:
  TArray<std::string> Ids;
  TArray<std::string> Labels;
};

// ---- Layout.

/**
 * A column's content as the browser's block flow lays it out: between two neighbours stands the larger of their
 * margins, and an item that is not shown takes no room. Settle sets the gaps again when an item came or went.
 */
struct FFlow {
  TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
  /** The margin of what stands above the first item (the heading's), and the card's padding under the last. */
  float Lead = 0.f, End = 0.f;

  void Add(const TSharedRef<SWidget>& Widget, float Above, float Below, float Side) {
    SVerticalBox::FSlot* Slot = nullptr;
    Box->AddSlot().AutoHeight().Expose(Slot)[Widget];
    Items.Add({Slot, Widget, Above, Below, Side, false});
  }

  void Settle() {
    bool bSame = bSettled;
    for (FItem& Item : Items) {
      const bool bShown = Item.Widget->GetVisibility() != EVisibility::Collapsed;
      bSame &= bShown == Item.bShown;
      Item.bShown = bShown;
    }
    if (bSame) return;
    bSettled = true;
    float Previous = Lead;
    FItem* Last = nullptr;
    for (FItem& Item : Items) {
      if (!Item.bShown) continue;
      Item.Slot->SetPadding(FMargin(Item.Side, FMath::Max(Previous, Item.Above), Item.Side, 0.f));
      Previous = Item.Below;
      Last = &Item;
    }
    if (Last) {
      FMargin Padding = Last->Slot->GetPadding();
      Padding.Bottom = Last->Below + End;
      Last->Slot->SetPadding(Padding);
    }
  }

private:
  struct FItem {
    SVerticalBox::FSlot* Slot;
    TSharedRef<SWidget> Widget;
    float Above, Below, Side;
    bool bShown;
  };
  TArray<FItem> Items;
  bool bSettled = false;
};

/** The setting with this id among Frame::settings, or null. */
const cl::view::Setting* FindSetting(const cl::view::Frame& Frame, cl::view::Text Id);
/** The index of the selected choice, or INDEX_NONE. */
int32 SelectedIndex(cl::view::List<cl::view::Choice> Choices);

// ---- Text styles (ui/menus.md 0.2). Each returns a block in the style; the caller sets or shows its text.

TSharedRef<STextBlock> Text(const FCyberlaneUiContext& Context, float Px, int32 Weight, const FLinearColor& Colour, float TrackingEm = 0.f);
/** Kicker: mono 10 px, weight 600, tracking 0.14 em, accent. The text is given upper case by the caller. */
TSharedRef<STextBlock> Kicker(const FCyberlaneUiContext& Context);
/** Note (`room-note`): 12 px, second ink, wraps. */
TSharedRef<STextBlock> Note(const FCyberlaneUiContext& Context);
/** Label (`ui-label`): 10 px, weight 700, tracking 0.14 em, third ink. The text is given upper case by the caller. */
TSharedRef<STextBlock> Label(const FCyberlaneUiContext& Context);
/** A line in the display face. */
TSharedRef<STextBlock> Display(const FCyberlaneUiContext& Context, float Px, float TrackingEm, const FLinearColor& Colour);

// ---- Colours of the sheet that the style has no token for.

struct FInks {
  static const FInks& Get();
  /** `--loading-glow`: the loading background's glow and the countdown's. */
  FLinearColor LoadingGlow;
  /** The hero's shade over the key image: from the left (three stops) and from the bottom. */
  FLinearColor HeroShadeLeft, HeroShadeMid, HeroShadeBottom;
  /** The Play and Start match buttons' fill: light end and dark end around the accent. */
  FLinearColor PlayLight, PlayDark;
  /** The room's shade over the deck picture, left to right. */
  FLinearColor DeckShadeFrom, DeckShadeMid, DeckShadeTo;
  /** The figure tile's caption plate, the stage's copy plate (two stops). */
  FLinearColor FigureCaption, StageCopyDeep, StageCopyMid;
  /** The hairline above a section of the sound panel. */
  FLinearColor SectionLine;
};

// ---- Painting.

/** A gradient of two or more stops over the box at a CSS angle; stops as (position 0..1, colour). */
FCyberlaneUiGradient Ramp(float AngleDegrees, std::initializer_list<FCyberlaneUiGradientStop> Stops);
/**
 * An elliptical gradient: Inner at the centre, Outer from OuterAt (a share of the radii) outward, the rest of the box
 * filled with Outer. Centre and Radii in local Slate units.
 */
int32 Radial(const CyberlaneUiBrushes::FPaint& Paint, FVector2D Centre, FVector2D Radii, const FLinearColor& Inner, const FLinearColor& Outer, float OuterAt = 1.f);
/** The rail's and the room boxes' look: terminal metal, the inset edge, a 1 px border in the style's line. */
int32 PaintTerminal(const CyberlaneUiBrushes::FPaint& Paint);
/** A tile's and a card's look: the terminal cell with the cut corner and its line, bordered in Border. */
int32 PaintCell(const CyberlaneUiBrushes::FPaint& Paint, const FLinearColor& BorderColour);

/** What a box or canvas of the menu is painted with; called from OnPaint with the widget's geometry. */
using FPaintFunction = TFunction<int32(const CyberlaneUiBrushes::FPaint& Paint)>;

/** A box that paints its ground with a function and lays one child over it. */
class SCyberlaneMenuBox : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneMenuBox) : _Padding(FMargin(0.f)), _ClipContent(false) {}
  SLATE_ARGUMENT(FPaintFunction, Paint)
  SLATE_ARGUMENT(FMargin, Padding)
  /** Whether the content is clipped to the box (a tile's portrait). */
  SLATE_ARGUMENT(bool, ClipContent)
  SLATE_DEFAULT_SLOT(FArguments, Content)
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs);
  void SetPadding(const FMargin& InPadding);
  void SetContent(const TSharedRef<SWidget>& InContent);

private:
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer,
                        const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;
  FPaintFunction Paint;
};

/** A leaf that only paints (a shade, a glow, a bar); it takes no pointer input and asks for no room. */
class SCyberlaneMenuCanvas : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneMenuCanvas) {}
  SLATE_ARGUMENT(FPaintFunction, Paint)
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs);

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer,
                        const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;
  FPaintFunction Paint;
};

/**
 * The button of the way in ("Play", "Start match"): the primary button with the sheet's override. Text in the HUD's
 * inset ink, upper case; fill a light-to-accent gradient with the cut corner, bordered in the alloy glint; hover a
 * plain fill in the style's ink; disabled as a primary button (raised fill, third ink).
 */
class SCyberlaneMenuGoButton : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneMenuGoButton) : _Context(nullptr), _HasArrow(false), _MinHeight(40.f), _TextPx(12.f) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FText, Text)
  /** The arrow at the right end (Play). */
  SLATE_ARGUMENT(bool, HasArrow)
  SLATE_ARGUMENT(float, MinHeight)
  SLATE_ARGUMENT(float, TextPx)
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs);

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;
  FSimpleDelegate OnClicked;
};

/**
 * The voice button of a figure (`figure-voice`): accent ink on the glass fill. Small: the 23 px square with the
 * triangle on a figure's tile; else a button of the usual height with the caption "Preview voice" after the triangle.
 */
class SCyberlaneMenuVoiceButton : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneMenuVoiceButton) : _Context(nullptr), _IsSmall(false) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(bool, IsSmall)
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs);

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  FSimpleDelegate OnClicked;
};

// ---- Pictures.

/** The pictures of ui/menus.md 0.3; each kind has one folder below /Game/UI/Menu (Build/make_menu_art.py). */
enum class EPicture : uint8 { KeyArt, Deck, Portrait, Stage, LoadingArt };
/** The content path of a picture. Name: the figure's or the map's id; unused for KeyArt and Deck. */
FString PicturePath(EPicture Kind, cl::view::Text Name = {});

/** How a picture fills its box (the CSS object-fit of the sheet). */
enum class EPictureFit : uint8 { Cover, Contain };

/**
 * One picture in a box: "cover" or "contain", anchored at a share of the free room (0.5, 0 = centre top), clipped
 * to the box and, with a cut, to the cut corner at the top right. The texture is loaded when the widget is told its
 * path and kept by the menu's picture store for as long as the game runs; a missing picture paints nothing.
 */
class SCyberlaneMenuPicture : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneMenuPicture) : _Fit(EPictureFit::Cover), _Anchor(FVector2D(0.5, 0.5)), _Cut(0.f), _Mirror(false) {}
  SLATE_ARGUMENT(FString, Path)
  /** Shown while Path is missing (the bust for a splash); may be empty. */
  SLATE_ARGUMENT(FString, FallbackPath)
  SLATE_ARGUMENT(EPictureFit, Fit)
  SLATE_ARGUMENT(FVector2D, Anchor)
  SLATE_ARGUMENT(float, Cut)
  SLATE_ARGUMENT(bool, Mirror)
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs);
  void SetPath(const FString& InPath);
  void SetFallbackPath(const FString& InFallbackPath);
  /** 0..1; multiplies the picture's alpha (a fade). */
  void SetOpacity(float InOpacity);
  /** Saturation and brightness as a CSS filter gives them (1, 1 = unchanged). */
  void SetDim(float InSaturation, float InBrightness);
  /** Whether the picture's texture is there and ready to be drawn. */
  bool IsLoaded() const;

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer,
                        const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;
  /** Finds the picture of the path (or of the fallback) and gives it its instance of the picture material. */
  void Resolve();
  FString Path, FallbackPath;
  /** The store's brush of the picture drawn; null for a missing one. DrawnPath: which of the two paths it is. */
  const FSlateBrush* Picture = nullptr;
  const FString* DrawnPath = &Path;
  EPictureFit Fit = EPictureFit::Cover;
  FVector2D Anchor = FVector2D(0.5, 0.5);
  float Cut = 0.f, Opacity = 1.f, Saturation = 1.f, Brightness = 1.f;
  bool bMirror = false;
  /** This picture's instance of the picture material; null while the project has no such material. */
  TSharedPtr<struct FPictureMaterial> Through;
};

// ---- Text with soft shadows.

/**
 * One line of text with the sheet's blurred text shadows (the wordmark, the loading titles, the countdown). Slate
 * draws hard shadows only: a blurred one is the text drawn again around the offset on two rings of the blur's
 * radius, each copy with its share of the shadow's alpha.
 */
class SCyberlaneGlowText : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneGlowText) : _Colour(FLinearColor::White), _LineHeight(1.f) {}
  SLATE_ARGUMENT(FText, Text)
  SLATE_ARGUMENT(FSlateFontInfo, Font)
  SLATE_ARGUMENT(FLinearColor, Colour)
  /** The line's height as a share of the font's size in px (CSS line-height). */
  SLATE_ARGUMENT(float, LineHeight)
  SLATE_ARGUMENT(TArray<FCyberlaneUiShadow>, Shadows)
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs);
  void SetText(const FText& InText);
  void SetFont(const FSlateFontInfo& InFont);
  void SetColour(const FLinearColor& InColour);

private:
  virtual FVector2D ComputeDesiredSize(float) const override;
  virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer,
                        const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;
  void Measure();
  /** Shapes the line for a layout scale and measures it. */
  void Shape(float Scale) const;
  FText Shown;
  FSlateFontInfo Font;
  FLinearColor Colour = FLinearColor::White;
  float LineHeight = 1.f;
  TArray<FCyberlaneUiShadow> Shadows;
  /** The line's glyphs at ShapedScale and their size in Slate units; shaped again when the paint's scale differs. */
  mutable TSharedPtr<const class FShapedGlyphSequence> Shaped;
  mutable float ShapedScale = 0.f;
  mutable FVector2D TextSize = FVector2D::ZeroVector;
};

// ---- The hub's pieces.

/**
 * The layer of the one open panel: a drawer over the right share of the page that slides in from the right edge,
 * with the panel's title, Close, and its body in a scroll box. The page under it never moves; a click beside the
 * drawer stays on the layer; Escape closes it. The holder lays the layer over the page and calls Update every frame.
 */
class SCyberlaneMenuDrawer : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SCyberlaneMenuDrawer) {}
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext);
  /** Shows Body under Title in place of the panel open before; the keyboard goes to the body. */
  void Open(const FText& InTitle, const TSharedRef<SCyberlaneMenuPart>& InBody);
  /** Closes the drawer; the keyboard goes back to where it was before it opened. */
  void Close();
  /** A drawer just opened stands at its place at once (a menu that was built anew with its panel open). */
  void SkipSlide();
  bool IsOpen() const { return Shown.IsValid(); }
  /** Sizes the drawer for the viewport, moves it on its way in and updates the open body. */
  void Update(const FCyberlaneUiContext& Now);

private:
  virtual bool SupportsKeyboardFocus() const override { return true; }
  virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
  virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
  /** Sets the drawer's width for the viewport and moves it by the share of the way it has still to come. */
  void Place(FVector2D Viewport);
  const FCyberlaneUiContext* Context = nullptr;
  TSharedPtr<SBox> Frame, Body;
  TSharedPtr<STextBlock> Title;
  TSharedPtr<SCyberlaneMenuPart> Shown;
  TWeakPtr<SWidget> FocusBefore;
  FVector2D SizedFor = FVector2D::ZeroVector;
  /** Seconds since the drawer opened, up to the slide's length; In: the eased share of the way in. */
  float Slid = 0.f, In = 0.f;
};

/** An entry card (the hub's Account, Scripts, Build orders): its title; the current one on the accent wash with a bar at the left. */
class SCyberlaneMenuEntry : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SCyberlaneMenuEntry) : _Context(nullptr), _TitlePx(15.f) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_ARGUMENT(FText, Title)
  SLATE_ARGUMENT(float, TitlePx)
  /** Stands after the title on its line (the entry's note); may be null. */
  SLATE_ARGUMENT(TSharedPtr<SWidget>, After)
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  SLATE_END_ARGS()
  void Construct(const FArguments& InArgs);
  void SetIsCurrent(bool bInCurrent);

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override;
  virtual void OnActivated() override;
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override;
  FSimpleDelegate OnClicked;
  bool bCurrent = false;
};

/**
 * The player's name and the room code with Join, each sending its intent; Enter in the code field joins. The holder
 * places the three widgets after Make and calls Update with the home model every frame they can be seen.
 */
struct FNameAndCode {
  TSharedPtr<SCyberlaneField> Name, Code;
  TSharedPtr<SCyberlaneButton> Join;

  void Make(FCyberlaneUiContext& Context);
  /** A field shows the view's text, except while the player types in it: the view answers a frame later. */
  void Update(const cl::view::Home& Model);

private:
  CyberlaneUiText::FKept NameKept, CodeKept;
  bool bNameWasFree = false, bCodeWasFree = false;
};

/** The wordmark block of the home page: kicker, the wordmark with its glow, the line under it. */
struct FWordmark {
  TSharedRef<SWidget> Make(const FCyberlaneUiContext& Context);
  /** Sets the wordmark's size in px; the line's size follows it. */
  void Size(const FCyberlaneUiContext& Now, float Px);

private:
  TSharedPtr<SBox> Place;
  TSharedPtr<SCyberlaneGlowText> Wordmark;
  TSharedPtr<STextBlock> Line;
};

}  // namespace CyberlaneMenu
