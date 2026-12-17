// The choice of the Operative: heading, description (in the room), the featured figure and beside it the grid of the
// figures, five to a row. In the room it shows Frame::room.picker, in the Account tile Frame::home.picker.
// Design: docs/unreal/modules/ui/menus.md, section FigurePicker.cpp. Browser reference: menu/operative.ts,
// menu/operativeModel.ts, ui/menu-room.css:10-49.
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/STooltip.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

#include <string>

namespace FigurePicker {

constexpr float HeadingMin = 22.f, HeadingVw = 3.f, HeadingMax = 42.f, HeadingTracking = -0.05f;
constexpr float StageShare = 0.94f, GridShare = 1.85f, StageMinWidth = 185.f;
constexpr int32 Columns = 5;
constexpr float Border = 1.f, ChosenRing = 1.f;
constexpr float GlowAtY = 0.33f, GlowEndsAt = 0.83f;
constexpr float CaptionTop = 18.f, CaptionSideVw = 0.5f, CaptionBottom = 6.f, CaptionFullAt = 0.77f;
constexpr float NameMin = 12.f, NameVw = 0.94f, NameMax = 18.f, NameTracking = 0.045f;
constexpr float MarkSide = 7.f, MarkBorder = 1.f, MarkGap = 3.f, MarksWidthShare = 0.6f;
constexpr char JoinedBy[] = " \xC2\xB7 ";  // " · "


/** A seat mark on a tile: somebody else in the room plays the figure. */
struct FMark {
  FLinearColor Team;
  bool bHuman;
  bool operator==(const FMark& Other) const { return Team == Other.Team && bHuman == Other.bHuman; }
};

/**
 * One figure of the grid: a control that fills its cell. Hover, press, focus ring and the 90 ms move of the border
 * are the base's; a press does not shift it. The picker shows a card of the view on it with Show.
 */
class SFigureTile final : public SCyberlaneControl {
public:
  SLATE_BEGIN_ARGS(SFigureTile) : _Context(nullptr) {}
  SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)
  SLATE_EVENT(FSimpleDelegate, OnClicked)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs) {
    ConstructControl(InArgs._Context, true);
    OnClicked = InArgs._OnClicked;
    const FCyberlaneUiStyle& Look = Style();
    Name.Block = CyberlaneMenu::Display(Ui(), NameMax, NameTracking, Look.CInk);
    Name.bCollapseWhenEmpty = false;
    const FLinearColor Plate = CyberlaneMenu::FInks::Get().FigureCaption;
    const FCyberlaneUiGradient CaptionPlate = CyberlaneMenu::Ramp(180.f, {{0.f, Plate.CopyWithNewOpacity(0.f)}, {CaptionFullAt, Plate}});
    ChildSlot.Padding(Border)[
      SNew(SOverlay)
      + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
          // radial-gradient(ellipse at 50% 33%, raised, bg 83%): the ellipse through the farthest corner.
          const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
          const FVector2D Box = Paint.Geometry.GetLocalSize();
          const FVector2D Centre(Box.X * 0.5, Box.Y * GlowAtY);
          const FVector2D ToFarthestSide(FMath::Max(Centre.X, Box.X - Centre.X), FMath::Max(Centre.Y, Box.Y - Centre.Y));
          return CyberlaneMenu::Radial(Paint, Centre, ToFarthestSide * UE_SQRT_2, Style.CRaised, Style.CBg, GlowEndsAt);
        })]
      + SOverlay::Slot()[SAssignNew(Portrait, CyberlaneMenu::SCyberlaneMenuPicture).Anchor(FVector2D(0.5, 0.))]
      + SOverlay::Slot().VAlign(VAlign_Bottom)[
        SAssignNew(Caption, CyberlaneMenu::SCyberlaneMenuBox)
          .Paint([CaptionPlate](const CyberlaneUiBrushes::FPaint& Paint) { return CyberlaneUiBrushes::Gradient(Paint, CaptionPlate); })
          .Padding(FMargin(0.f, CaptionTop, 0.f, CaptionBottom))[Name.Block.ToSharedRef()]
      ]
      + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([this](const CyberlaneUiBrushes::FPaint& Paint) { return PaintMarks(Paint); })]
    ];
  }

  /** Shows a card. bResized: the viewport changed since the last call, or this is the first. */
  void Show(const FCyberlaneUiContext& Now, const cl::view::FigureCard& Card, bool bInEnabled, bool bResized) {
    const FCyberlaneUiStyle& Look = *Now.Style;
    if (bResized) {
      const float Side = Now.Scale.Vw(CaptionSideVw);
      Name.Block->SetFont(Look.Display(FCyberlaneUiScale::Clamp(NameMin, Now.Scale.Vw(NameVw), NameMax), NameTracking));
      Caption->SetPadding(FMargin(Side, CaptionTop, Side, CaptionBottom));
    }
    if (!bShown || Id != Card.id) {
      Id.assign(Card.id);
      Portrait->SetPath(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::Portrait, Card.id));
    }
    Name.Show(Card.label);
    SetEnabled(bInEnabled);
    if (!bShown || Card.selected != bChosen || bInEnabled != bInkEnabled) {
      const bool bRestyle = Card.selected != bChosen;
      bChosen = Card.selected;
      bInkEnabled = bInEnabled;
      Name.Block->SetColorAndOpacity(bChosen ? Look.CAccent : bInEnabled ? Look.CInk : Look.CInk3);
      if (bRestyle) Restyle();
    }
    // The marks of the others who play the figure.
    bool bSameMarks = Marks.Num() == static_cast<int32>(Card.others.size());
    for (int32 I = 0; bSameMarks && I < Marks.Num(); ++I) bSameMarks = Marks[I] == FMark{Look.TeamColour(Card.others[I].team), Card.others[I].human};
    if (!bSameMarks) {
      Marks.Reset();
      for (const cl::view::FigureMark& Other : Card.others) Marks.Add(FMark{Look.TeamColour(Other.team), Other.human});
      Invalidate(EInvalidateWidgetReason::Paint);
    }
    // The tooltip: the figure's line, then the others' names.
    TipBytes.assign(Card.line);
    for (const cl::view::FigureMark& Other : Card.others) {
      TipBytes.append(JoinedBy);
      TipBytes.append(Other.name);
    }
    if (Tip.Set(TipBytes)) CyberlaneTooltip::SetText(*this, Tip.Get());
    bShown = true;
  }

  /** The id of the figure shown. */
  const std::string& Figure() const { return Id; }

private:
  virtual FCyberlaneControlTone ToneOf(const FCyberlaneControlState& State) const override {
    // Fill: the disabled tile's ground (an enabled one has the terminal cell, see PaintFace). Line: the border.
    // `.figure-tile.chosen` (two classes) stands above `button:disabled` and below `button:hover:not(:disabled)`:
    // a hovered chosen tile has the hover's border and keeps its ring.
    const FCyberlaneUiStyle& Look = Style();
    if (!State.bEnabled) return {Look.CBg, bChosen ? Look.TerminalBlue : Look.CLine, Look.CInk3};
    return {FLinearColor::Transparent, State.bHovered ? Look.CLineStrong : bChosen ? Look.TerminalBlue : Look.CLine, Look.CInk};
  }
  virtual void OnActivated() override { OnClicked.ExecuteIfBound(); }
  virtual bool ShiftsWhenPressed() const override { return false; }
  virtual int32 PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const override {
    const FCyberlaneUiStyle& Look = Style();
    if (State.bEnabled) {
      CyberlaneUiBrushes::Gradient(Paint, Look.TerminalCell);
    } else {
      CyberlaneUiBrushes::Fill(Paint, Tone.Fill);
    }
    const CyberlaneUiBrushes::FPaint Over{Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity};
    CyberlaneUiBrushes::Outline(Over, Border, Tone.Line);
    // The chosen tile's ring lies outside the border (`box-shadow: 0 0 0 1px`).
    if (bChosen) CyberlaneUiBrushes::FocusOutline(Over, ChosenRing, 0.f, Look.TerminalBlue);
    return Over.Layer;
  }

  int32 PaintMarks(const CyberlaneUiBrushes::FPaint& Paint) const {
    if (Marks.IsEmpty()) return Paint.Layer;
    const FCyberlaneUiStyle& Look = Style();
    const float Step = MarkSide + MarkGap, Edge = Look.S1;
    // As many to a row as fit into the share of the tile's width; at least one.
    const int32 PerRow = FMath::Max(1, FMath::FloorToInt32((Paint.Geometry.GetLocalSize().X * MarksWidthShare + MarkGap) / Step));
    for (int32 I = 0; I < Marks.Num(); ++I) {
      FGeometry Square;
      const CyberlaneUiBrushes::FPaint At =
          CyberlaneUiBrushes::Inset(Paint, FVector2D(Edge + (I % PerRow) * Step, Edge + (I / PerRow) * Step), FVector2D(MarkSide, MarkSide), Square);
      CyberlaneUiBrushes::Fill(At, Marks[I].bHuman ? Marks[I].Team : Look.CVoid);
      CyberlaneUiBrushes::Outline({At.Out, At.Layer + 1, At.Geometry, At.Opacity}, MarkBorder, Marks[I].Team);
    }
    return Paint.Layer + 1;
  }

  FSimpleDelegate OnClicked;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuPicture> Portrait;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuBox> Caption;
  CyberlaneMenu::FViewText Name;
  CyberlaneUiText::FKept Tip;
  /** The tooltip's bytes of this frame; kept so that composing them allocates nothing once it has its size. */
  std::string TipBytes;
  std::string Id;
  TArray<FMark, TInlineAllocator<8>> Marks;
  bool bShown = false, bChosen = false, bInkEnabled = true;
};

class SFigurePicker final : public SCyberlaneMenuPart {
public:
  SLATE_BEGIN_ARGS(SFigurePicker) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext, CyberlaneMenu::EPicker InWhich) {
    Context = &InContext;
    Which = InWhich;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const bool bRoom = Which == CyberlaneMenu::EPicker::Room;
    Stage = CyberlaneMenu::MakeFigureStage(InContext, Which);
    Heading.Block = CyberlaneMenu::Display(InContext, HeadingMax, HeadingTracking, Style.CInk);
    Heading.Block->SetAutoWrapText(true);

    const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, bRoom ? Style.S2 : Style.S3)[Heading.Block.ToSharedRef()];
    if (bRoom) {
      Description.Block = CyberlaneMenu::Text(InContext, Style.TBody, 400, Style.CInk);
      Description.Block->SetAutoWrapText(true);
      Column->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Style.S3)[Description.Block.ToSharedRef()];
    }
    // The line-up: the two columns share what the gap leaves, 0.94 to 1.85; the grid is as tall as the stage.
    Column->AddSlot().AutoHeight()[
      SNew(SHorizontalBox)
      + SHorizontalBox::Slot().FillWidth(StageShare).MinWidth(StageMinWidth)[Stage.ToSharedRef()]
      + SHorizontalBox::Slot().AutoWidth()[SNew(SSpacer).Size(FVector2D(Style.S3, 0.))]
      + SHorizontalBox::Slot().FillWidth(GridShare)[SAssignNew(Grid, SVerticalBox)]
    ];
    ChildSlot[Column];
  }

  virtual void Update(const FCyberlaneUiContext& Now) override {
    const cl::view::FigurePicker& Model = Which == CyberlaneMenu::EPicker::Room ? Now.Frame->room.picker : Now.Frame->home.picker;
    bool bResized = false;
    if (Now.Viewport != SizedFor) {
      SizedFor = Now.Viewport;
      bResized = true;
      Heading.Block->SetFont(Now.Style->Display(FCyberlaneUiScale::Clamp(HeadingMin, Now.Scale.Vw(HeadingVw), HeadingMax), HeadingTracking));
    }
    Heading.Show(Model.heading);
    if (Description.Block) Description.Show(Model.note);
    const int32 Count = static_cast<int32>(Model.figures.size());
    if (Count != Cells.Num()) {
      Build(Count);
      bResized = true;
    }
    for (int32 I = 0; I < Count; ++I) {
      const cl::view::FigureCard& Card = Model.figures[I];
      FCell& Cell = Cells[I];
      Cell.Tile->Show(Now, Card, Model.enabled, bResized);
      if (Cell.Label.Set(Card.label)) CyberlaneTooltip::SetText(*Cell.Voice, FText::Format(INVTEXT("Preview {0}’s voice"), Cell.Label.Get()));
    }
    Stage->Update(Now);
  }

private:
  /** A cell of the grid: the tile, and over its top right corner the voice button (after the tile in tab order). */
  struct FCell {
    TSharedPtr<SFigureTile> Tile;
    TSharedPtr<CyberlaneMenu::SCyberlaneMenuVoiceButton> Voice;
    CyberlaneUiText::FKept Label;
  };

  /** Lays the grid out for Count figures: rows of five equal cells, the rows equally tall. */
  void Build(int32 Count) {
    const FCyberlaneUiStyle& Style = *Context->Style;
    Cells.Reset();
    Cells.SetNum(Count);
    Grid->ClearChildren();
    for (int32 First = 0; First < Count; First += Columns) {
      const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
      for (int32 I = First; I < First + Columns; ++I) {
        if (I > First) Row->AddSlot().AutoWidth()[SNew(SSpacer).Size(FVector2D(Style.S2, 0.))];
        if (I >= Count) {
          // The last row's free cells keep the columns equal.
          Row->AddSlot().FillWidth(1.f);
          continue;
        }
        Row->AddSlot().FillWidth(1.f)[
          SNew(SOverlay)
          + SOverlay::Slot()[
            SAssignNew(Cells[I].Tile, SFigureTile).Context(Context).OnClicked_Lambda([this, I] {
              if (Cells.IsValidIndex(I)) Context->Send(cl::view::RoomFigure{Cells[I].Tile->Figure()});
            })
          ]
          + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, Style.S1, Style.S1, 0.f)[
            SAssignNew(Cells[I].Voice, CyberlaneMenu::SCyberlaneMenuVoiceButton).Context(Context).IsSmall(true).OnClicked_Lambda([this, I] {
              if (Cells.IsValidIndex(I)) Context->Send(cl::view::VoicePreview{Cells[I].Tile->Figure()});
            })
          ]
        ];
      }
      if (First > 0) Grid->AddSlot().AutoHeight()[SNew(SSpacer).Size(FVector2D(0., Style.S2))];
      Grid->AddSlot().FillHeight(1.f)[Row];
    }
  }

  FCyberlaneUiContext* Context = nullptr;
  CyberlaneMenu::EPicker Which = CyberlaneMenu::EPicker::Room;
  TSharedPtr<SCyberlaneMenuPart> Stage;
  TSharedPtr<SVerticalBox> Grid;
  CyberlaneMenu::FViewText Heading, Description;
  TArray<FCell> Cells;
  FVector2D SizedFor = FVector2D::ZeroVector;
};

}  // namespace FigurePicker

TSharedRef<SCyberlaneMenuPart> CyberlaneMenu::MakeFigurePicker(FCyberlaneUiContext& Context, EPicker Which) {
  return SNew(FigurePicker::SFigurePicker, Context, Which);
}
