// The pieces the menu's files draw alike (MenuPieces.h). Design: docs/unreal/modules/ui/menus.md, section 0.
// Browser reference: ui/menu.css, ui/menu-room.css, ui/components.css, menu/art.ts, ui/loading.css (the later loading screen).
#include "MenuPieces.h"

#include "Common/SButton.h"
#include "Common/SField.h"
#include "Common/SScroll.h"
#include "Common/SSelect.h"
#include "CyberlaneUILog.h"
#include "InputCoreTypes.h"
#include "MenuParts.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

#include "Engine/Texture2D.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Rendering/SlateRenderer.h"
#include "Textures/SlateShaderResource.h"
#include "UObject/GCObject.h"
#include "UObject/StrongObjectPtr.h"

#include <cmath>

namespace CyberlaneMenu {

namespace MenuPieces {

// The widget's opacity and a colour's own alpha, as the common brushes take them.
CyberlaneUiBrushes::FPaint PaintOf(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FWidgetStyle& WidgetStyle) {
  return {Out, Layer, Geometry, WidgetStyle.GetColorAndOpacityTint().A};
}

/** Triangles for one draw element. The arrays are kept between paints (the game thread paints). */
struct FMesh {
  TArray<FSlateVertex> Vertices;
  TArray<SlateIndex> Indices;

  SlateIndex Add(const CyberlaneUiBrushes::FPaint& Paint, FVector2D Point, FLinearColor Colour, FVector2f UV = FVector2f::ZeroVector) {
    Colour.A *= Paint.Opacity;
    // The third form also gives the material its own coordinates (a picture drawn through the dimming material).
    return static_cast<SlateIndex>(Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
        Paint.Geometry.GetAccumulatedRenderTransform(), FVector2f(Point), FVector4f(UV.X, UV.Y, 1.f, 1.f), UV, Colour.ToFColorSRGB())));
  }
  /** The convex outline whose first vertex is First, as a fan. */
  void Fan(SlateIndex First, int32 Count) {
    for (int32 I = 2; I < Count; ++I) Indices.Append({First, static_cast<SlateIndex>(First + I - 1), static_cast<SlateIndex>(First + I)});
  }
  void Draw(const CyberlaneUiBrushes::FPaint& Paint, const FSlateResourceHandle& Resource = FSlateResourceHandle()) {
    if (!Indices.IsEmpty()) FSlateDrawElement::MakeCustomVerts(Paint.Out, Paint.Layer, Resource, Vertices, Indices, nullptr, 0, 0);
    Vertices.Reset();
    Indices.Reset();
  }
};

FMesh& Mesh() {
  static FMesh Scratch;
  return Scratch;
}

using FOutline = TArray<FVector2D, TInlineAllocator<12>>;

/** `--cut-panel`: the box with its top-right corner cut. */
FOutline CutOutline(FVector2D Size, double Cut) {
  return {{0, 0}, {Size.X - Cut, 0}, {Size.X, Cut}, {Size.X, Size.Y}, {0, Size.Y}};
}

/** The part of a convex outline on the near side of a line: dot(P, Normal) <= Limit. */
FOutline ClipTo(TConstArrayView<FVector2D> Points, FVector2D Normal, double Limit) {
  FOutline Result;
  if (Points.IsEmpty()) return Result;
  FVector2D Previous = Points.Last();
  double PreviousDistance = FVector2D::DotProduct(Previous, Normal) - Limit;
  for (const FVector2D& Point : Points) {
    const double Distance = FVector2D::DotProduct(Point, Normal) - Limit;
    if ((Distance < 0 && PreviousDistance > 0) || (Distance > 0 && PreviousDistance < 0)) {
      Result.Add(Previous + (Point - Previous) * (PreviousDistance / (PreviousDistance - Distance)));
    }
    if (Distance <= 0) Result.Add(Point);
    Previous = Point;
    PreviousDistance = Distance;
  }
  return Result;
}

/**
 * A gradient of the style inside a convex outline. The common brushes paint a gradient over the whole box only
 * (this one goes when they have this form). The gradient line is the box's,
 * as CSS lays it: through the centre, of length |W sin a| + |H cos a|.
 */
void GradientIn(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneUiGradient& Gradient, TConstArrayView<FVector2D> Outline) {
  if (Gradient.Stops.IsEmpty()) return;
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  const double Angle = FMath::DegreesToRadians(Gradient.AngleDegrees);
  const FVector2D Direction(FMath::Sin(Angle), -FMath::Cos(Angle));
  const double Length = FMath::Abs(Size.X * Direction.X) + FMath::Abs(Size.Y * Direction.Y);
  if (Length <= 0) return;
  const double Start = (FVector2D::DotProduct(Size, Direction) - Length) * 0.5;
  FMesh& Batch = Mesh();
  const auto Band = [&](double From, double To, const FLinearColor& A, const FLinearColor& B) {
    if (To <= From) return;
    const double Near = Start + Length * From, Far = Start + Length * To;
    const FOutline Slice = ClipTo(ClipTo(Outline, -Direction, -Near), Direction, Far);
    if (Slice.Num() < 3) return;
    const SlateIndex First = static_cast<SlateIndex>(Batch.Vertices.Num());
    for (const FVector2D& Point : Slice) {
      const float T = FMath::Clamp((FVector2D::DotProduct(Point, Direction) - Near) / (Far - Near), 0., 1.);
      Batch.Add(Paint, Point, FCyberlaneUiStyle::Mix(B, T, A));
    }
    Batch.Fan(First, Slice.Num());
  };
  // Before the first stop and after the last the end colours go on (the outline may reach beyond the line's ends).
  constexpr double Beyond = 4.0;
  Band(-Beyond, Gradient.Stops[0].At, Gradient.Stops[0].Colour, Gradient.Stops[0].Colour);
  for (int32 I = 1; I < Gradient.Stops.Num(); ++I) Band(Gradient.Stops[I - 1].At, Gradient.Stops[I].At, Gradient.Stops[I - 1].Colour, Gradient.Stops[I].Colour);
  Band(Gradient.Stops.Last().At, Beyond, Gradient.Stops.Last().Colour, Gradient.Stops.Last().Colour);
  Batch.Draw(Paint);
}

// Where Build/make_menu_art.py puts the menus' pictures, and the proportions of the splash a portrait was made of.
const TCHAR* const PictureRoot = TEXT("/Game/UI/Menu/");
const TCHAR* const PortraitFolder = TEXT("/Portraits/");
constexpr float PortraitWidthPerHeight = 3.f / 4.f;

/** The textures of the menu's pictures, loaded when first asked for and kept while the game runs. */
class FPictureStore : public FGCObject {
public:
  static FPictureStore& Get() {
    static FPictureStore Store;
    return Store;
  }
  /** The picture's brush, or null when the project has no such texture (asked for once, then remembered). */
  const FSlateBrush* Find(const FString& Path) {
    if (Path.IsEmpty()) return nullptr;
    if (const TUniquePtr<FEntry>* Known = Entries.Find(Path)) return (*Known)->Texture ? &(*Known)->Brush : nullptr;
    FEntry& Entry = *Entries.Add(Path, MakeUnique<FEntry>());
    Entry.Texture = LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Entry.Texture) {
      UE_LOG(LogCyberlaneUI, Warning, TEXT("CYBERLANE menu: no picture %s (Build/remote.sh ui imports them)"), *Path);
      return nullptr;
    }
    Entry.Brush.SetResourceObject(Entry.Texture);
    Entry.Brush.DrawAs = ESlateBrushDrawType::Image;
    Entry.bPortrait = Path.Contains(PortraitFolder);
    return &Entry.Brush;
  }
  /**
   * The picture's size as it is drawn, asked when it is painted: zero while the texture is not ready (the editor's
   * binary prepares an imported texture in the background and stands a small square in for it meanwhile). A
   * portrait's texture is the splash stretched to a square (it has mips so); it is drawn in the splash's own 3 : 4.
   */
  FVector2D SizeOf(const FString& Path) const {
    const TUniquePtr<FEntry>* Known = Entries.Find(Path);
    if (!Known || !(*Known)->Texture) return FVector2D::ZeroVector;
    const UTexture2D& Texture = *(*Known)->Texture;
#if WITH_EDITOR
    if (Texture.IsCompiling()) return FVector2D::ZeroVector;
#endif
    const double Height = Texture.GetSizeY();
    return FVector2D((*Known)->bPortrait ? Height * PortraitWidthPerHeight : Texture.GetSizeX(), Height);
  }
  UTexture2D* TextureOf(const FString& Path) {
    Find(Path);
    const TUniquePtr<FEntry>* Known = Entries.Find(Path);
    return Known ? (*Known)->Texture.Get() : nullptr;
  }
  /**
   * The material every picture is drawn through (saturation, brightness, and the opacity Slate does not take from a
   * custom mesh's vertices); null while the project has none (Build/make_menu_art.py builds it).
   */
  UMaterialInterface* PictureMaterial() {
    if (!bAskedForMaterial) {
      bAskedForMaterial = true;
      Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Materials/M_Picture.M_Picture"), nullptr, LOAD_NoWarn | LOAD_Quiet);
      if (!Material) UE_LOG(LogCyberlaneUI, Warning, TEXT("CYBERLANE menu: /Game/UI/Materials/M_Picture is missing: pictures are drawn without fade and dimming"));
    }
    return Material;
  }

private:
  struct FEntry {
    TObjectPtr<UTexture2D> Texture;
    FSlateBrush Brush;
    bool bPortrait = false;
  };
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override {
    for (TPair<FString, TUniquePtr<FEntry>>& Pair : Entries) Collector.AddReferencedObject(Pair.Value->Texture);
    Collector.AddReferencedObject(Material);
  }
  virtual FString GetReferencerName() const override { return TEXT("CyberlaneMenuPictures"); }
  TMap<FString, TUniquePtr<FEntry>> Entries;
  TObjectPtr<UMaterialInterface> Material;
  bool bAskedForMaterial = false;
};

constexpr float DefaultCut = 10.f;        // `--cut`
constexpr float PxPerPoint = 96.f / 72.f;  // a font's Slate size is in points of 1/72 inch at 96 px per inch

}  // namespace MenuPieces

/** A picture's own instance of the picture material and the brush that draws it. */
struct FPictureMaterial {
  TStrongObjectPtr<UMaterialInstanceDynamic> Material;
  FSlateBrush Brush;
};

// ---- Texts of the view.

bool FViewText::Show(cl::view::Text Value) {
  if (!Kept.Set(Value)) return false;
  if (Block) {
    Block->SetText(bUpper ? CyberlaneUiText::Upper(Kept.Get()) : Kept.Get());
    if (bCollapseWhenEmpty) Block->SetVisibility(Value.empty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
  }
  return true;
}

void FViewSelect::Show(cl::view::List<cl::view::Choice> Choices) {
  bool bSame = Ids.Num() == static_cast<int32>(Choices.size());
  for (int32 I = 0; bSame && I < Ids.Num(); ++I) bSame = Ids[I] == Choices[I].id && Labels[I] == Choices[I].label;
  if (!bSame) {
    Ids.Reset();
    Labels.Reset();
    TArray<FText> Options;
    for (const cl::view::Choice& Choice : Choices) {
      Ids.Emplace(Choice.id);
      Labels.Emplace(Choice.label);
      Options.Add(CyberlaneUiText::Text(Choice.label));
    }
    Select->SetOptions(Options);
  }
  Select->SetSelectedIndex(SelectedIndex(Choices));
}

std::string FViewSelect::IdAt(int32 Index) const {
  return Ids.IsValidIndex(Index) ? Ids[Index] : std::string();
}

std::string FViewSelect::ChosenId() const {
  return IdAt(Select->GetSelectedIndex());
}

const cl::view::Setting* FindSetting(const cl::view::Frame& Frame, cl::view::Text Id) {
  for (const cl::view::Setting& Setting : Frame.settings.settings) {
    if (Setting.id == Id) return &Setting;
  }
  return nullptr;
}

int32 SelectedIndex(cl::view::List<cl::view::Choice> Choices) {
  for (int32 I = 0; I < static_cast<int32>(Choices.size()); ++I) {
    if (Choices[I].selected) return I;
  }
  return INDEX_NONE;
}

// ---- Text styles.

TSharedRef<STextBlock> Text(const FCyberlaneUiContext& Context, float Px, int32 Weight, const FLinearColor& Colour, float TrackingEm) {
  return SNew(STextBlock).Font(Context.Style->Text(Px, Weight, TrackingEm)).ColorAndOpacity(Colour).Visibility(EVisibility::SelfHitTestInvisible);
}

TSharedRef<STextBlock> Kicker(const FCyberlaneUiContext& Context) {
  constexpr int32 KickerWeight = 600;
  return SNew(STextBlock)
      .Font(Context.Style->Mono(Context.Style->TMicro, KickerWeight, Context.Style->TrackLabel))
      .ColorAndOpacity(Context.Style->CAccent)
      .Visibility(EVisibility::SelfHitTestInvisible);
}

TSharedRef<STextBlock> Note(const FCyberlaneUiContext& Context) {
  const TSharedRef<STextBlock> Block = Text(Context, Context.Style->TSmall, 400, Context.Style->CInk2);
  Block->SetAutoWrapText(true);
  return Block;
}

TSharedRef<STextBlock> Label(const FCyberlaneUiContext& Context) {
  return SNew(STextBlock).Font(Context.Style->Label()).ColorAndOpacity(Context.Style->CInk3).Visibility(EVisibility::SelfHitTestInvisible);
}

TSharedRef<STextBlock> Display(const FCyberlaneUiContext& Context, float Px, float TrackingEm, const FLinearColor& Colour) {
  return SNew(STextBlock).Font(Context.Style->Display(Px, TrackingEm)).ColorAndOpacity(Colour).Visibility(EVisibility::SelfHitTestInvisible);
}

// ---- Colours without a token.

const FInks& FInks::Get() {
  static const FInks Inks = [] {
    FInks I;
    I.LoadingGlow = FLinearColor(FColor(115, 218, 241)).CopyWithNewOpacity(0.16f);
    I.HeroShadeLeft = FCyberlaneUiStyle::Hex(TEXT("#071426d9"));
    I.HeroShadeMid = FCyberlaneUiStyle::Hex(TEXT("#0a1a2c70"));
    I.HeroShadeBottom = FCyberlaneUiStyle::Hex(TEXT("#081624a6"));
    I.PlayLight = FCyberlaneUiStyle::Hex(TEXT("#ecfbff"));
    I.PlayDark = FCyberlaneUiStyle::Hex(TEXT("#64b6d1"));
    I.DeckShadeFrom = FCyberlaneUiStyle::Hex(TEXT("#071321d9"));
    I.DeckShadeMid = FCyberlaneUiStyle::Hex(TEXT("#071321e8"));
    I.DeckShadeTo = FCyberlaneUiStyle::Hex(TEXT("#071321f5"));
    I.FigureCaption = FCyberlaneUiStyle::Hex(TEXT("#07111cec"));
    I.StageCopyDeep = FCyberlaneUiStyle::Hex(TEXT("#06111efa"));
    I.StageCopyMid = FCyberlaneUiStyle::Hex(TEXT("#06111ef2"));
    I.SectionLine = FLinearColor(FColor(140, 170, 220)).CopyWithNewOpacity(0.16f);
    return I;
  }();
  return Inks;
}

// ---- Painting.

FCyberlaneUiGradient Ramp(float AngleDegrees, std::initializer_list<FCyberlaneUiGradientStop> Stops) {
  FCyberlaneUiGradient Gradient;
  Gradient.AngleDegrees = AngleDegrees;
  Gradient.Stops = Stops;
  return Gradient;
}

int32 Radial(const CyberlaneUiBrushes::FPaint& Paint, FVector2D Centre, FVector2D Radii, const FLinearColor& Inner, const FLinearColor& Outer, float OuterAt) {
  constexpr int32 Segments = 64;
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  if (Radii.X <= 0 || Radii.Y <= 0) return Paint.Layer;
  // The ring beyond the gradient's end reaches past every corner of the box; the clip cuts it to the box.
  const double Far = 2.0 * (FMath::Max(Size.X / Radii.X, Size.Y / Radii.Y) + 1.0);
  MenuPieces::FMesh& Batch = MenuPieces::Mesh();
  const SlateIndex Middle = Batch.Add(Paint, Centre, Inner);
  for (int32 I = 0; I < Segments; ++I) {
    const double Turn = UE_TWO_PI * I / Segments;
    const FVector2D Spoke(FMath::Cos(Turn) * Radii.X, FMath::Sin(Turn) * Radii.Y);
    Batch.Add(Paint, Centre + Spoke * OuterAt, Outer);
    Batch.Add(Paint, Centre + Spoke * Far, Outer);
  }
  for (int32 I = 0; I < Segments; ++I) {
    const SlateIndex Near = static_cast<SlateIndex>(Middle + 1 + 2 * I), NextNear = static_cast<SlateIndex>(Middle + 1 + 2 * ((I + 1) % Segments));
    Batch.Indices.Append({Middle, Near, NextNear});
    Batch.Indices.Append({Near, static_cast<SlateIndex>(Near + 1), static_cast<SlateIndex>(NextNear + 1)});
    Batch.Indices.Append({Near, static_cast<SlateIndex>(NextNear + 1), NextNear});
  }
  Paint.Out.PushClip(FSlateClippingZone(Paint.Geometry));
  Batch.Draw(Paint);
  Paint.Out.PopClip();
  return Paint.Layer;
}

int32 PaintTerminal(const CyberlaneUiBrushes::FPaint& Paint) {
  const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
  CyberlaneUiBrushes::Gradient(Paint, Style.TerminalMetal);
  const CyberlaneUiBrushes::FPaint Over{Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity};
  // The border is the box's outermost pixel; the inset edge lies inside it.
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  const FGeometry Inside = Paint.Geometry.MakeChild(FVector2f(Size) - FVector2f(2.f, 2.f), FSlateLayoutTransform(FVector2f(1.f, 1.f)));
  CyberlaneUiBrushes::TerminalEdge({Paint.Out, Over.Layer, Inside, Paint.Opacity});
  CyberlaneUiBrushes::Outline(Over, 1.f, Style.CLine);
  return Over.Layer;
}

int32 PaintCell(const CyberlaneUiBrushes::FPaint& Paint, const FLinearColor& BorderColour) {
  const FCyberlaneUiStyle& Style = FCyberlaneUiStyle::Get();
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  const double Cut = MenuPieces::DefaultCut;
  MenuPieces::GradientIn(Paint, Style.TerminalCell, MenuPieces::CutOutline(Size, Cut));
  const CyberlaneUiBrushes::FPaint Over{Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity};
  // The border along the straight sides; the cut's own edge is the style's cut line.
  CyberlaneUiBrushes::FillRect(Over, FVector2D(0, 0), FVector2D(Size.X - Cut, 1), BorderColour);
  CyberlaneUiBrushes::FillRect(Over, FVector2D(Size.X - 1, Cut), FVector2D(1, Size.Y - Cut), BorderColour);
  CyberlaneUiBrushes::FillRect(Over, FVector2D(0, Size.Y - 1), FVector2D(Size.X - 1, 1), BorderColour);
  CyberlaneUiBrushes::FillRect(Over, FVector2D(0, 1), FVector2D(1, Size.Y - 2), BorderColour);
  CyberlaneUiBrushes::CutLine(Over, static_cast<float>(Cut), BorderColour);
  return Over.Layer;
}

void SCyberlaneMenuGoButton::Construct(const FArguments& InArgs) {
  ConstructControl(InArgs._Context, true);
  OnClicked = InArgs._OnClicked;
  constexpr int32 PrimaryWeight = 800;
  constexpr float PrimaryTracking = 0.06f, ArrowPx = 22.f;
  const FCyberlaneUiStyle& Look = Style();
  const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
    + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(InArgs._HasArrow ? HAlign_Left : HAlign_Center)[
      SNew(STextBlock).Text(CyberlaneUiText::Upper(InArgs._Text)).Font(Look.Text(InArgs._TextPx, PrimaryWeight, PrimaryTracking)).ColorAndOpacity(FSlateColor::UseForeground())
    ];
  if (InArgs._HasArrow) {
    Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[
      SNew(STextBlock).Text(FText::FromString(FString(1, TEXT("\u2192")))).Font(Look.Text(ArrowPx, PrimaryWeight)).ColorAndOpacity(FSlateColor::UseForeground())
    ];
  }
  ChildSlot[SNew(SBox).MinDesiredHeight(InArgs._MinHeight).Padding(FMargin(Look.S4, 0.f))[Row]];
}

FCyberlaneControlTone SCyberlaneMenuGoButton::ToneOf(const FCyberlaneControlState& State) const {
  // Fill: what lies over the gradient (nothing; on hover the plain ink, `:hover` standing after the base rule).
  // Line: the border. A disabled button is the primary button's: raised fill, third ink, no border.
  const FCyberlaneUiStyle& Look = Style();
  if (!State.bEnabled) return {Look.CRaised, FLinearColor::Transparent, Look.CInk3};
  return {State.bHovered ? Look.CInk : Look.CInk.CopyWithNewOpacity(0.f), Look.AlloyGlint, Look.HudInset};
}

void SCyberlaneMenuGoButton::OnActivated() {
  OnClicked.ExecuteIfBound();
}

int32 SCyberlaneMenuGoButton::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const {
  constexpr float GradientAngle = 160.f, AccentAt = 0.55f;
  const FCyberlaneUiStyle& Look = Style();
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  const MenuPieces::FOutline Shape = MenuPieces::CutOutline(Size, Look.Cut);
  if (State.bEnabled) {
    const FInks& Inks = FInks::Get();
    MenuPieces::GradientIn(Paint, Ramp(GradientAngle, {{0.f, Inks.PlayLight}, {AccentAt, Look.CAccent}, {1.f, Inks.PlayDark}}), Shape);
  }
  CyberlaneUiBrushes::FPaint Over{Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity};
  CyberlaneUiBrushes::Polygon(Over, Shape, Tone.Fill);
  ++Over.Layer;
  const float Cut = Look.Cut;
  CyberlaneUiBrushes::FillRect(Over, FVector2D(0, 0), FVector2D(Size.X - Cut, 1), Tone.Line);
  CyberlaneUiBrushes::FillRect(Over, FVector2D(Size.X - 1, Cut), FVector2D(1, Size.Y - Cut), Tone.Line);
  CyberlaneUiBrushes::FillRect(Over, FVector2D(0, Size.Y - 1), FVector2D(Size.X - 1, 1), Tone.Line);
  CyberlaneUiBrushes::FillRect(Over, FVector2D(0, 1), FVector2D(1, Size.Y - 2), Tone.Line);
  CyberlaneUiBrushes::CutLine(Over, Cut, Tone.Line);
  return Over.Layer;
}

void SCyberlaneMenuVoiceButton::Construct(const FArguments& InArgs) {
  ConstructControl(InArgs._Context, true);
  OnClicked = InArgs._OnClicked;
  constexpr float SmallSide = 23.f, SmallPx = 9.f, ButtonTracking = 0.02f;
  constexpr int32 ButtonWeight = 600;
  const FCyberlaneUiStyle& Look = Style();
  const TSharedRef<STextBlock> Caption = SNew(STextBlock)
    .Text(InArgs._IsSmall ? FText::FromString(TEXT("\u25B6")) : FText::FromString(TEXT("\u25B6  Preview voice")))
    .Font(Look.Text(InArgs._IsSmall ? SmallPx : Look.TSmall, ButtonWeight, ButtonTracking))
    .ColorAndOpacity(Look.CAccent)
    .Visibility(EVisibility::HitTestInvisible);
  if (InArgs._IsSmall) {
    ChildSlot[SNew(SBox).WidthOverride(SmallSide).HeightOverride(SmallSide).HAlign(HAlign_Center).VAlign(VAlign_Center)[Caption]];
  } else {
    ChildSlot[SNew(SBox).MinDesiredHeight(Look.HControl).Padding(FMargin(Look.S3, 0.f)).VAlign(VAlign_Center)[Caption]];
  }
}

FCyberlaneControlTone SCyberlaneMenuVoiceButton::ToneOf(const FCyberlaneControlState& State) const {
  // `.figure-voice` sets ink and fill; `button:hover` and `button:active` stand above it in the cascade (an element
  // and two pseudo-classes against one class), so a hovered or pressed voice button has the button's fill and line.
  const FCyberlaneUiStyle& Look = Style();
  if (!State.bEnabled) return {FLinearColor::Transparent, Look.CLine, Look.CInk3};
  const FLinearColor Line = State.bHovered ? Look.CLineStrong : Look.CLine;
  if (State.bPressed) return {Look.CPanel, Line, Look.CAccent};
  return {State.bHovered ? Look.CHover : Look.CPanelGlass, Line, Look.CAccent};
}

void SCyberlaneMenuVoiceButton::OnActivated() {
  OnClicked.ExecuteIfBound();
}

void SCyberlaneMenuBox::Construct(const FArguments& InArgs) {
  Paint = InArgs._Paint;
  SetClipping(InArgs._ClipContent ? EWidgetClipping::ClipToBounds : EWidgetClipping::Inherit);
  ChildSlot.Padding(InArgs._Padding)[InArgs._Content.Widget];
}

void SCyberlaneMenuBox::SetPadding(const FMargin& InPadding) {
  ChildSlot.Padding(InPadding);
}

void SCyberlaneMenuBox::SetContent(const TSharedRef<SWidget>& InContent) {
  ChildSlot.AttachWidget(InContent);
}

int32 SCyberlaneMenuBox::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer,
                                 const FWidgetStyle& WidgetStyle, bool bParentEnabled) const {
  if (Paint) Layer = Paint(MenuPieces::PaintOf(Out, Layer, Geometry, WidgetStyle));
  return SCompoundWidget::OnPaint(Args, Geometry, Cull, Out, Layer + 1, WidgetStyle, bParentEnabled);
}

void SCyberlaneMenuCanvas::Construct(const FArguments& InArgs) {
  Paint = InArgs._Paint;
  SetVisibility(EVisibility::HitTestInvisible);
}

int32 SCyberlaneMenuCanvas::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
                                    const FWidgetStyle& WidgetStyle, bool) const {
  return Paint ? Paint(MenuPieces::PaintOf(Out, Layer, Geometry, WidgetStyle)) : Layer;
}

// ---- Pictures.

FString PicturePath(EPicture Kind, cl::view::Text Name) {
  // One asset per picture, named as its file: /Game/UI/Menu/<Folder>/<name>.<name>.
  const TCHAR* Folder = TEXT("/");
  FString File = CyberlaneUiText::String(Name);
  switch (Kind) {
    case EPicture::KeyArt: File = TEXT("keyart"); break;
    case EPicture::Deck: File = TEXT("deck"); break;
    case EPicture::Portrait: Folder = MenuPieces::PortraitFolder; break;
    case EPicture::Stage: Folder = TEXT("/Stages/"); break;
    case EPicture::LoadingArt: Folder = TEXT("/Loading/"); break;
  }
  if (File.IsEmpty()) return FString();
  return FString(MenuPieces::PictureRoot).LeftChop(1) + Folder + File + TEXT(".") + File;
}

void SCyberlaneMenuPicture::Construct(const FArguments& InArgs) {
  Path = InArgs._Path;
  FallbackPath = InArgs._FallbackPath;
  Fit = InArgs._Fit;
  Anchor = InArgs._Anchor;
  Cut = InArgs._Cut;
  bMirror = InArgs._Mirror;
  SetVisibility(EVisibility::HitTestInvisible);
  Resolve();
}

void SCyberlaneMenuPicture::SetPath(const FString& InPath) {
  if (Path == InPath) return;
  Path = InPath;
  Resolve();
}

void SCyberlaneMenuPicture::SetFallbackPath(const FString& InFallbackPath) {
  if (FallbackPath == InFallbackPath) return;
  FallbackPath = InFallbackPath;
  Resolve();
}

void SCyberlaneMenuPicture::Resolve() {
  MenuPieces::FPictureStore& Store = MenuPieces::FPictureStore::Get();
  DrawnPath = &Path;
  Picture = Store.Find(Path);
  if (!Picture && !FallbackPath.IsEmpty()) {
    DrawnPath = &FallbackPath;
    Picture = Store.Find(FallbackPath);
  }
  // The picture's own instance of the picture material, so that its saturation, brightness and opacity are its own.
#if WITH_EDITOR
  // The editor's binary lost the graphics device in the main menu while it drew the pictures through this material
  // (on the build machine: 6 of 9 starts lost with it, 0 of 5 without; breadcrumb "Slate Material:
  // MID_M_Picture_8"; the packaged game, same machine and load: 0 lost). The cause inside the editor's binary is not
  // found: there the pictures are drawn as they are, without dimming and fade. -CyberlaneMenuPictureMaterial draws
  // them through it (to look for the cause).
  static const bool bPlain = !FParse::Param(FCommandLine::Get(), TEXT("CyberlaneMenuPictureMaterial"));
#else
  // -CyberlaneMenuPlainPictures draws the textures as they are, without the material.
  static const bool bPlain = FParse::Param(FCommandLine::Get(), TEXT("CyberlaneMenuPlainPictures"));
#endif
  UMaterialInterface* Base = Picture && !bPlain ? Store.PictureMaterial() : nullptr;
  if (!Base) {
    Through.Reset();
  } else {
    if (!Through) {
      Through = MakeShared<FPictureMaterial>();
      Through->Material.Reset(UMaterialInstanceDynamic::Create(Base, nullptr));
      Through->Brush.SetResourceObject(Through->Material.Get());
      Through->Material->SetScalarParameterValue(TEXT("Saturation"), Saturation);
      Through->Material->SetScalarParameterValue(TEXT("Brightness"), Brightness);
    }
    Through->Material->SetTextureParameterValue(TEXT("Picture"), Store.TextureOf(*DrawnPath));
  }
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SCyberlaneMenuPicture::SetOpacity(float InOpacity) {
  if (Opacity == InOpacity) return;
  Opacity = InOpacity;
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SCyberlaneMenuPicture::SetDim(float InSaturation, float InBrightness) {
  if (Saturation == InSaturation && Brightness == InBrightness) return;
  Saturation = InSaturation;
  Brightness = InBrightness;
  if (Through) {
    Through->Material->SetScalarParameterValue(TEXT("Saturation"), Saturation);
    Through->Material->SetScalarParameterValue(TEXT("Brightness"), Brightness);
  }
  Invalidate(EInvalidateWidgetReason::Paint);
}

bool SCyberlaneMenuPicture::IsLoaded() const {
  return Picture && !MenuPieces::FPictureStore::Get().SizeOf(*DrawnPath).IsZero();
}

int32 SCyberlaneMenuPicture::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
                                     const FWidgetStyle& WidgetStyle, bool) const {
  const FVector2D Size = Geometry.GetLocalSize();
  const FVector2D Whole = Picture ? MenuPieces::FPictureStore::Get().SizeOf(*DrawnPath) : FVector2D::ZeroVector;
  if (Opacity <= 0.f || Size.X <= 0 || Size.Y <= 0 || Whole.X <= 0 || Whole.Y <= 0) return Layer;

  // Through the material: its parameters dim, the vertices' alpha fades. Without it (a project that has not built
  // it) the texture is drawn as it is; Slate takes neither a tint nor an opacity from a custom mesh's vertices.
  const FSlateBrush& Source = Through ? Through->Brush : *Picture;
  const FSlateResourceHandle& Resource = Source.GetRenderingResource();
  const FSlateShaderResourceProxy* Proxy = Resource.GetResourceProxy();
  // A texture of its own fills its coordinates; one the renderer put into an atlas has a place in it.
  const FVector2f UvStart = Proxy && !Through ? FVector2f(Proxy->StartUV) : FVector2f::ZeroVector;
  const FVector2f UvSize = Proxy && !Through ? FVector2f(Proxy->SizeUV) : FVector2f::UnitVector;

  const double Scale = Fit == EPictureFit::Cover ? FMath::Max(Size.X / Whole.X, Size.Y / Whole.Y) : FMath::Min(Size.X / Whole.X, Size.Y / Whole.Y);
  const FVector2D Drawn = Whole * Scale;
  const FVector2D Origin = (Size - Drawn) * Anchor;
  // The picture's rectangle inside the box, with the cut corner where the rectangle reaches it.
  const double Left = FMath::Max(0., Origin.X), Top = FMath::Max(0., Origin.Y);
  const double Right = FMath::Min(Size.X, Origin.X + Drawn.X), Bottom = FMath::Min(Size.Y, Origin.Y + Drawn.Y);
  if (Right <= Left || Bottom <= Top) return Layer;
  MenuPieces::FOutline Outline = {{Left, Top}, {Right, Top}, {Right, Bottom}, {Left, Bottom}};
  if (Cut > 0.f) Outline = MenuPieces::ClipTo(Outline, FVector2D(1, -1).GetSafeNormal(), (Size.X - Cut) / UE_SQRT_2);

  const CyberlaneUiBrushes::FPaint Paint{Out, Layer, Geometry, WidgetStyle.GetColorAndOpacityTint().A * Opacity};
  MenuPieces::FMesh& Batch = MenuPieces::Mesh();
  const SlateIndex First = static_cast<SlateIndex>(Batch.Vertices.Num());
  for (const FVector2D& Point : Outline) {
    FVector2f UV(static_cast<float>((Point.X - Origin.X) / Drawn.X), static_cast<float>((Point.Y - Origin.Y) / Drawn.Y));
    if (bMirror) UV.X = 1.f - UV.X;
    Batch.Add(Paint, Point, FLinearColor::White, UvStart + UV * UvSize);
  }
  Batch.Fan(First, Outline.Num());
  Batch.Draw(Paint, Resource);
  return Layer;
}

// ---- Text with soft shadows.

void SCyberlaneGlowText::Construct(const FArguments& InArgs) {
  Shown = InArgs._Text;
  Font = InArgs._Font;
  Colour = InArgs._Colour;
  LineHeight = InArgs._LineHeight;
  Shadows = InArgs._Shadows;
  SetVisibility(EVisibility::HitTestInvisible);
  Measure();
}

void SCyberlaneGlowText::SetText(const FText& InText) {
  if (Shown.EqualTo(InText)) return;
  Shown = InText;
  Measure();
  Invalidate(EInvalidateWidgetReason::Layout);
}

void SCyberlaneGlowText::SetFont(const FSlateFontInfo& InFont) {
  if (Font == InFont) return;
  Font = InFont;
  Measure();
  Invalidate(EInvalidateWidgetReason::Layout);
}

void SCyberlaneGlowText::SetColour(const FLinearColor& InColour) {
  if (Colour == InColour) return;
  Colour = InColour;
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SCyberlaneGlowText::Measure() {
  Shape(1.f);
}

void SCyberlaneGlowText::Shape(float Scale) const {
  // Shaped text carries the font's letter spacing (a text drawn from its string does not), so the line is shaped
  // once per text, font and scale, and every copy of it is drawn from the same glyphs.
  Shaped = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeUnidirectionalText(Shown.ToString(), Font, Scale, TextBiDi::ETextDirection::LeftToRight,
                                                                                           ETextShapingMethod::Auto);
  ShapedScale = Scale;
  TextSize = FVector2D(Shaped->GetMeasuredWidth(), Shaped->GetMaxTextHeight()) / Scale;
}

FVector2D SCyberlaneGlowText::ComputeDesiredSize(float) const {
  return FVector2D(TextSize.X, Font.Size * MenuPieces::PxPerPoint * LineHeight);
}

int32 SCyberlaneGlowText::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
                                  const FWidgetStyle& WidgetStyle, bool) const {
  if (Shown.IsEmpty()) return Layer;
  // The glyphs go stale when the font cache is flushed (it is, once, as a game starts).
  if (const float Scale = Geometry.Scale; !Shaped || Scale != ShapedScale || Shaped->IsDirty()) Shape(Scale);
  const float Opacity = WidgetStyle.GetColorAndOpacityTint().A;
  // The glyphs stand in the middle of the line box, as a CSS line lays them.
  const FVector2D Origin(0., (Geometry.GetLocalSize().Y - TextSize.Y) * 0.5);
  const FShapedGlyphSequenceRef Glyphs = Shaped.ToSharedRef();
  const auto Draw = [&](FVector2D Offset, const FLinearColor& Ink) {
    FSlateDrawElement::MakeShapedText(Out, Layer, Geometry.ToPaintGeometry(FVector2f(TextSize), FSlateLayoutTransform(FVector2f(Origin + Offset))), Glyphs,
                                      ESlateDrawEffect::None, Ink.CopyWithNewOpacity(Ink.A * Opacity), FLinearColor::Transparent);
  };
  // A blurred shadow: copies of the text on rings out to the blur's radius, each weighted as a Gaussian of sigma =
  // half the blur weights that distance, so that the copies fall off as the blur does. Where all copies overlap they
  // add up to the shadow's strength: what the blur leaves of a stroke at its middle. A wide blur under thin letters
  // is a faint haze, a narrow one under heavy letters nearly the full colour.
  struct FRing {
    float Radius;  // in blurs
    int32 Copies;
  };
  static constexpr FRing Rings[] = {{0.12f, 6}, {0.3f, 8}, {0.5f, 10}, {0.72f, 12}, {0.95f, 14}};
  constexpr float NarrowBlur = 3.f;       // below this one ring is the whole blur
  constexpr float StrokePerSize = 0.24f;  // a heavy face's stem as a share of the font's size
  const float Stroke = StrokePerSize * Font.Size * MenuPieces::PxPerPoint;
  const auto Weight = [](float RadiusInBlurs) { return FMath::Exp(-2.f * RadiusInBlurs * RadiusInBlurs); };
  for (const FCyberlaneUiShadow& Shadow : Shadows) {
    if (Shadow.Blur <= 0.f) {
      Draw(Shadow.Offset, Shadow.Colour);
      continue;
    }
    const int32 RingCount = Shadow.Blur < NarrowBlur ? 2 : UE_ARRAY_COUNT(Rings);
    float Total = 1.f;
    for (int32 R = 0; R < RingCount; ++R) Total += Rings[R].Copies * Weight(Rings[R].Radius);
    const float Strength = FMath::Min(0.999f, Shadow.Colour.A * static_cast<float>(std::erf(Stroke / (UE_SQRT_2 * Shadow.Blur))));
    // Copies laid over each other: a copy of weight w takes the share w / Total of the whole, as alphas multiply.
    const auto Ink = [&](float RadiusInBlurs) { return Shadow.Colour.CopyWithNewOpacity(1.f - FMath::Pow(1.f - Strength, Weight(RadiusInBlurs) / Total)); };
    Draw(Shadow.Offset, Ink(0.f));
    for (int32 R = 0; R < RingCount; ++R) {
      const FLinearColor RingInk = Ink(Rings[R].Radius);
      for (int32 I = 0; I < Rings[R].Copies; ++I) {
        const double Turn = UE_TWO_PI * (I + 0.5 * (R % 2)) / Rings[R].Copies;
        Draw(Shadow.Offset + FVector2D(FMath::Cos(Turn), FMath::Sin(Turn)) * Shadow.Blur * Rings[R].Radius, RingInk);
      }
    }
  }
  ++Layer;
  Draw(FVector2D::ZeroVector, Colour);
  return Layer;
}

// ---- The hub's pieces.

namespace MenuPieces {
/** The drawer's share of the viewport's width, the backdrop's alpha over the page, the slide's length in seconds. */
constexpr float DrawerShare = 0.46f, Backdrop = 0.62f, SlideSeconds = 0.22f;
constexpr float EntryBar = 3.f;
constexpr int32 NameLength = 16, CodeLength = 4;
constexpr float WordmarkTracking = -0.075f, WordmarkShift = 0.055f, WordmarkLineHeight = 0.92f;
constexpr float WordmarkShadowDown = 4.f, WordmarkShadowBlur = 22.f, LineShare = 0.17f, LineLeast = 14.f;
}  // namespace MenuPieces

void SCyberlaneMenuDrawer::Construct(const FArguments&, const FCyberlaneUiContext& InContext) {
  Context = &InContext;
  const FCyberlaneUiStyle& S = *InContext.Style;
  SetVisibility(EVisibility::Collapsed);
  Title = Display(InContext, S.TTitle, 0.f, S.CInk);
  ChildSlot[
    SNew(SOverlay)
    + SOverlay::Slot()[SNew(SCyberlaneMenuCanvas).Paint([this](const CyberlaneUiBrushes::FPaint& Paint) {
        return CyberlaneUiBrushes::Fill(Paint, FCyberlaneUiStyle::Get().CVoid.CopyWithNewOpacity(MenuPieces::Backdrop * In));
      })]
    + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Fill)[
      SAssignNew(Frame, SBox)[
        SNew(SCyberlaneMenuBox).Paint(&PaintTerminal).Padding(FMargin(S.S5, S.S4))[
          SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, S.S3)[
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Title.ToSharedRef()]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
              SNew(SCyberlaneButton).Context(&InContext).Text(INVTEXT("Close")).OnClicked_Lambda([this] { Close(); })
            ]
          ]
          + SVerticalBox::Slot().FillHeight(1.f)[SNew(SCyberlaneScroll).Context(&InContext)[SAssignNew(Body, SBox)]]
        ]
      ]
    ]
  ];
}

void SCyberlaneMenuDrawer::Open(const FText& InTitle, const TSharedRef<SCyberlaneMenuPart>& InBody) {
  Title->SetText(InTitle);
  Body->SetContent(InBody);
  if (!Shown) {
    // On its way in from the right edge; the keyboard comes to the layer, so that Escape reaches it from a body
    // that takes no focus itself.
    Slid = In = 0.f;
    Place(Context->Viewport);
    SetVisibility(EVisibility::Visible);
    if (FSlateApplication::IsInitialized()) {
      FocusBefore = FSlateApplication::Get().GetKeyboardFocusedWidget();
      FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
    }
  }
  Shown = InBody;
  InBody->TakeFocus();
}

void SCyberlaneMenuDrawer::Close() {
  Shown.Reset();
  Body->SetContent(SNullWidget::NullWidget);
  SetVisibility(EVisibility::Collapsed);
  if (const TSharedPtr<SWidget> Before = FocusBefore.Pin(); Before && FSlateApplication::IsInitialized()) {
    FSlateApplication::Get().SetKeyboardFocus(Before, EFocusCause::SetDirectly);
  }
  FocusBefore.Reset();
}

void SCyberlaneMenuDrawer::SkipSlide() {
  Slid = MenuPieces::SlideSeconds;
  In = 1.f;
  Place(Context->Viewport);
}

void SCyberlaneMenuDrawer::Update(const FCyberlaneUiContext& Now) {
  if (!Shown) return;
  if (Slid < MenuPieces::SlideSeconds) {
    Slid = FMath::Min(MenuPieces::SlideSeconds, Slid + static_cast<float>(Now.Frame->delta));
    In = Now.Style->Ease(Slid / MenuPieces::SlideSeconds);
    Place(Now.Viewport);
  } else if (Now.Viewport != SizedFor) {
    Place(Now.Viewport);
  }
  Shown->Update(Now);
}

void SCyberlaneMenuDrawer::Place(FVector2D Viewport) {
  SizedFor = Viewport;
  const float Width = Viewport.X * MenuPieces::DrawerShare;
  Frame->SetWidthOverride(Width);
  Frame->SetRenderTransform(FSlateRenderTransform(FVector2f((1.f - In) * Width, 0.f)));
}

FReply SCyberlaneMenuDrawer::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) {
  if (Event.GetKey() != EKeys::Escape || !Shown) return SCompoundWidget::OnKeyDown(Geometry, Event);
  Close();
  return FReply::Handled();
}

FReply SCyberlaneMenuDrawer::OnMouseButtonDown(const FGeometry&, const FPointerEvent&) {
  // A click beside the drawer stays on the layer: the page below does not take it.
  return FReply::Handled();
}

void SCyberlaneMenuEntry::Construct(const FArguments& InArgs) {
  OnClicked = InArgs._OnClicked;
  ConstructControl(InArgs._Context, true);
  const FCyberlaneUiStyle& Look = Style();
  constexpr int32 TitleWeight = 750;
  const TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
      SNew(STextBlock).Text(InArgs._Title).Font(Look.Text(InArgs._TitlePx, TitleWeight)).ColorAndOpacity(Look.CInk)
    ];
  if (InArgs._After) Line->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(Look.S2, 0.f, 0.f, 0.f)[InArgs._After.ToSharedRef()];
  ChildSlot.Padding(FMargin(Look.S4, Look.S3))[Line];
}

void SCyberlaneMenuEntry::SetIsCurrent(bool bInCurrent) {
  if (bInCurrent == bCurrent) return;
  bCurrent = bInCurrent;
  Restyle();
}

FCyberlaneControlTone SCyberlaneMenuEntry::ToneOf(const FCyberlaneControlState& State) const {
  const FCyberlaneUiStyle& Look = Style();
  return {bCurrent ? Look.CAccentWash : State.bHovered ? Look.CHover : Look.CPanelGlass, bCurrent || State.bHovered ? Look.CAccentDim : Look.CLine, Look.CInk};
}

void SCyberlaneMenuEntry::OnActivated() {
  OnClicked.ExecuteIfBound();
}

int32 SCyberlaneMenuEntry::PaintFace(const CyberlaneUiBrushes::FPaint& Paint, const FCyberlaneControlTone& Tone, const FCyberlaneControlState& State) const {
  const int32 Layer = SCyberlaneControl::PaintFace(Paint, Tone, State);
  if (!bCurrent) return Layer;
  return CyberlaneUiBrushes::FillRect({Paint.Out, Layer + 1, Paint.Geometry, Paint.Opacity}, FVector2D::ZeroVector,
                                      FVector2D(MenuPieces::EntryBar, Paint.Geometry.GetLocalSize().Y), Style().CAccent);
}

void FNameAndCode::Make(FCyberlaneUiContext& InContext) {
  FCyberlaneUiContext* Context = &InContext;
  Name = SNew(SCyberlaneField).Context(Context).HintText(INVTEXT("Player")).MaxLength(MenuPieces::NameLength)
    .OnTextChanged_Lambda([Context](const FText& Text) { Context->Send(cl::view::SetName{TCHAR_TO_UTF8(*Text.ToString())}); });
  Join = SNew(SCyberlaneButton).Context(Context).Text(INVTEXT("Join")).OnClicked_Lambda([Context] { Context->Send(cl::view::JoinRoom{}); });
  Code = SNew(SCyberlaneField).Context(Context).HintText(INVTEXT("ABCD")).MaxLength(MenuPieces::CodeLength).IsUpperCase(true)
    .OnTextChanged_Lambda([Context](const FText& Text) { Context->Send(cl::view::SetCode{TCHAR_TO_UTF8(*Text.ToString())}); })
    .OnTextCommitted_Lambda([this, Context](const FText&, ETextCommit::Type How) {
      // Enter in the code field joins, unless a search runs.
      if (How == ETextCommit::OnEnter && Join->IsEnabled()) Context->Send(cl::view::JoinRoom{});
    });
}

void FNameAndCode::Update(const cl::view::Home& Model) {
  const bool bNameFree = Model.nameLocked || !Name->HasFieldFocus(), bCodeFree = !Code->HasFieldFocus();
  if ((NameKept.Set(Model.name) || bNameFree != bNameWasFree) && bNameFree) Name->SetText(NameKept.Get());
  if ((CodeKept.Set(Model.code) || bCodeFree != bCodeWasFree) && bCodeFree) Code->SetText(CodeKept.Get());
  bNameWasFree = bNameFree;
  bCodeWasFree = bCodeFree;
  Name->SetEnabled(!Model.nameLocked);
  Join->SetEnabled(!Model.searching);
}

TSharedRef<SWidget> FWordmark::Make(const FCyberlaneUiContext& Context) {
  const FCyberlaneUiStyle& S = *Context.Style;
  const TSharedRef<STextBlock> KickerText = Kicker(Context);
  KickerText->SetText(CyberlaneUiText::Upper(INVTEXT("A MOBA without champions")));
  return SNew(SVerticalBox)
    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[KickerText]
    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, S.S3, 0.f, 0.f)[
      SAssignNew(Place, SBox)[
        SAssignNew(Wordmark, SCyberlaneGlowText).Text(INVTEXT("CYBERLANE")).Colour(S.MenuPaper).LineHeight(MenuPieces::WordmarkLineHeight)
          .Shadows({FCyberlaneUiShadow{FVector2D(0., MenuPieces::WordmarkShadowDown), MenuPieces::WordmarkShadowBlur, S.MenuHeroInk}})
      ]
    ]
    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, S.S3, 0.f, 0.f)[
      SAssignNew(Line, STextBlock).Text(INVTEXT("One district. One night. No excuses.")).ColorAndOpacity(S.CInk)
    ];
}

void FWordmark::Size(const FCyberlaneUiContext& Now, float Px) {
  Wordmark->SetFont(Now.Style->Display(Px, MenuPieces::WordmarkTracking));
  Place->SetPadding(FMargin(-MenuPieces::WordmarkShift * Px, 0.f, 0.f, 0.f));
  Line->SetFont(Now.Style->Text(FMath::Max(MenuPieces::LineLeast, MenuPieces::LineShare * Px)));
}

}  // namespace CyberlaneMenu
