// The game's own cursor. The shapes are built once as small meshes in Slate units around the hot spot, each outline
// with a soft edge; painting copies one mesh (and its two shadows) to the pointer's place.
// Design: docs/unreal/modules/ui/tokens.md, section SCursor. Browser reference: ui/menu.css:157-191.
#include "SCursor.h"

#include "Rendering/DrawElements.h"

namespace CyberlaneCursor {
using EMode = cl::view::Hud::Cursor;

/** `.match-cursor`: the box the pointer and the attack mark are given in, in px. */
const FVector2f Box(19.f, 24.f);
/** `clip-path` of the pointer, in percent of the box; clockwise on the screen. The hot spot is the first point. */
const FVector2f PointerPercent[] = {{0, 0}, {90, 63}, {55, 66}, {69, 94}, {53, 100}, {38, 72}, {18, 96}};
/** `clip-path` of `.attack`, in percent of the box; clockwise. */
const FVector2f AttackPercent[] = {{42, 0}, {58, 0}, {58, 36}, {100, 36}, {100, 49}, {58, 49}, {58, 84}, {42, 84}, {42, 49}, {0, 49}, {0, 36}, {42, 36}};
/** `.attack`: `translate: -9px -10px`. */
const FVector2f AttackShift(-9.f, -10.f);
/** `.attack-move`: a 22 px box with a 2 px border and radius 50 %, translated by (-11, -11): the ring's centre is the hot spot. */
constexpr float SightDiameter = 22.f;
constexpr float SightLine = 2.f;
/** Its cross: a 2 x 8 px and an 8 x 2 px bar, centred. */
constexpr float CrossLength = 8.f;
/** Without the mouse held, the browser's attack-move cursor image: a circle of radius 9 at the hot spot, a black 4 px
    line under the 2 px line in the attack-move colour, and the same cross. */
constexpr float FreeSightRadius = 9.f;
constexpr float FreeSightUnderLine = 4.f;
/** `filter: drop-shadow(1px 1px 1px) drop-shadow(-1px 0 1px)`, both in the void colour. */
const FVector2f ShadowOffsets[] = {{1.f, 1.f}, {-1.f, 0.f}};

/** How far an outline's solid edge lies inside the shape and its clear edge outside it, in Slate units. */
struct FEdge {
  float Inset;
  float Outset;
};
/** The ink: one unit of antialiasing centred on the outline. */
constexpr FEdge InkEdge{0.5f, 0.5f};
/** A shadow with a blur of 1 px: the falloff reaches a pixel out and starts half a pixel in. */
constexpr FEdge ShadowEdge{0.5f, 1.5f};
/** Segments of a ring: at radius 11 a chord bulges by less than 0.03 units. */
constexpr int32 RingSteps = 48;

/** A shape around the hot spot: positions in Slate units, the coverage of each vertex, triangles. */
struct FMesh {
  TArray<FVector2f> Points;
  TArray<float> Coverage;
  TArray<SlateIndex> Indices;

  void Triangle(SlateIndex A, SlateIndex B, SlateIndex C) { Indices.Append({A, B, C}); }
  void Quad(SlateIndex A, SlateIndex B, SlateIndex C, SlateIndex D) {
    Triangle(A, B, C);
    Triangle(A, C, D);
  }

  /**
   * The soft rim of a loop that runs clockwise around ink (counter-clockwise around a hole): for each point a solid
   * vertex moved in and a clear one moved out along the corner's mitre. Returns the first solid vertex; the solid
   * vertices follow each other in the loop's order, and the caller fills between them.
   */
  SlateIndex Rim(TConstArrayView<FVector2f> Loop, FEdge Edge) {
    constexpr float MostMitre = 3.f;
    const int32 Count = Loop.Num();
    const SlateIndex First = static_cast<SlateIndex>(Points.Num());
    for (int32 I = 0; I < Count; ++I) {
      const FVector2f In = (Loop[I] - Loop[(I + Count - 1) % Count]).GetSafeNormal();
      const FVector2f Out = (Loop[(I + 1) % Count] - Loop[I]).GetSafeNormal();
      // With y down, the outward normal of a clockwise edge of direction d is (d.y, -d.x).
      const FVector2f Outward = FVector2f(In.Y + Out.Y, -In.X - Out.X) / FMath::Max(1.f + FVector2f::DotProduct(In, Out), 2.f / MostMitre);
      Points.Add(Loop[I] - Outward * Edge.Inset);
      Coverage.Add(1.f);
    }
    for (int32 I = 0; I < Count; ++I) {
      const FVector2f Solid = Points[First + I];
      const FVector2f Outward = (Loop[I] - Solid) / Edge.Inset;
      Points.Add(Loop[I] + Outward * Edge.Outset);
      Coverage.Add(0.f);
    }
    for (int32 I = 0; I < Count; ++I) {
      const SlateIndex Next = static_cast<SlateIndex>((I + 1) % Count);
      Quad(First + I, First + Count + I, First + Count + Next, First + Next);
    }
    return First;
  }

  /** A loop that every one of its points sees from Hub (a plus sign from its crossing). */
  void Star(TConstArrayView<FVector2f> Loop, FVector2f Hub, FEdge Edge) {
    const SlateIndex First = Rim(Loop, Edge);
    const SlateIndex Middle = static_cast<SlateIndex>(Points.Add(Hub));
    Coverage.Add(1.f);
    for (int32 I = 0; I < Loop.Num(); ++I) Triangle(Middle, First + I, First + (I + 1) % Loop.Num());
  }

  void Pointer(FEdge Edge) {
    FVector2f Loop[UE_ARRAY_COUNT(PointerPercent)];
    for (int32 I = 0; I < UE_ARRAY_COUNT(Loop); ++I) Loop[I] = PointerPercent[I] * 0.01f * Box;
    const SlateIndex P = Rim(Loop, Edge);
    // The seven points in order: tip with the right wing, the body, the tail's two halves, the left wing.
    Triangle(P, P + 1, P + 2);
    Triangle(P, P + 2, P + 5);
    Triangle(P + 2, P + 3, P + 4);
    Triangle(P + 2, P + 4, P + 5);
    Triangle(P, P + 5, P + 6);
  }

  void Attack(FEdge Edge) {
    FVector2f Loop[UE_ARRAY_COUNT(AttackPercent)];
    for (int32 I = 0; I < UE_ARRAY_COUNT(Loop); ++I) Loop[I] = AttackShift + AttackPercent[I] * 0.01f * Box;
    // The crossing's centre: columns 42 to 58 %, rows 36 to 49 %.
    Star(Loop, AttackShift + FVector2f(0.5f, 0.425f) * Box, Edge);
  }

  /** A ring around the hot spot: Radius to the middle of its line. */
  void Ring(float Radius, float Line, FEdge Edge) {
    FVector2f Outer[RingSteps], Inner[RingSteps];
    for (int32 I = 0; I < RingSteps; ++I) {
      const float Angle = UE_TWO_PI * I / RingSteps;
      const FVector2f Unit(FMath::Cos(Angle), FMath::Sin(Angle));
      Outer[I] = Unit * (Radius + Line * 0.5f);
      // The hole's loop runs the other way, so that its rim softens into the hole.
      Inner[RingSteps - 1 - I] = Unit * (Radius - Line * 0.5f);
    }
    const SlateIndex O = Rim(Outer, Edge);
    const SlateIndex N = Rim(Inner, Edge);
    for (int32 I = 0; I < RingSteps; ++I) {
      const int32 Next = (I + 1) % RingSteps;
      Quad(O + I, O + Next, N + (RingSteps - 1 - Next), N + (RingSteps - 1 - I));
    }
  }

  /** A plus of two centred bars, Length long and Line wide. */
  void Cross(float Length, float Line, FEdge Edge) {
    const float L = Length * 0.5f, W = Line * 0.5f;
    const FVector2f Loop[] = {{-W, -L}, {W, -L}, {W, -W}, {L, -W}, {L, W}, {W, W}, {W, L}, {-W, L}, {-W, W}, {-L, W}, {-L, -W}, {-W, -W}};
    Star(Loop, FVector2f::ZeroVector, Edge);
  }
};

/** One cursor: its ink and the shape its shadows are cast with. */
struct FShape {
  FMesh Ink, Shadow;
};

struct FShapes {
  FShape Pointer, Attack, AttackMove;
  /** The sight shown without the mouse held: the black line under it, and the sight. */
  FMesh FreeSightUnder, FreeSight;

  FShapes() {
    Pointer.Ink.Pointer(InkEdge);
    Pointer.Shadow.Pointer(ShadowEdge);
    Attack.Ink.Attack(InkEdge);
    Attack.Shadow.Attack(ShadowEdge);
    for (const auto& [Mesh, Edge] : {TPair<FMesh*, FEdge>(&AttackMove.Ink, InkEdge), TPair<FMesh*, FEdge>(&AttackMove.Shadow, ShadowEdge)}) {
      Mesh->Ring((SightDiameter - SightLine) * 0.5f, SightLine, Edge);
      Mesh->Cross(CrossLength, SightLine, Edge);
    }
    FreeSightUnder.Ring(FreeSightRadius, FreeSightUnderLine, InkEdge);
    FreeSight.Ring(FreeSightRadius, SightLine, InkEdge);
    FreeSight.Cross(CrossLength, SightLine, InkEdge);
  }
};

const FShapes& Shapes() {
  static const FShapes Built;
  return Built;
}

/** Adds one element: the mesh at a place of the widget, in one colour. The vertex scratch is the thread's. */
void Draw(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FMesh& Mesh, FVector2f At, FLinearColor Colour) {
  static thread_local TArray<FSlateVertex> Vertices;
  Vertices.Reset(Mesh.Points.Num());
  const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
  const FColor Solid = Colour.ToFColorSRGB();
  for (int32 I = 0; I < Mesh.Points.Num(); ++I) {
    FColor Tint = Solid;
    Tint.A = static_cast<uint8>(FMath::RoundToInt32(Solid.A * Mesh.Coverage[I]));
    Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, At + Mesh.Points[I], FVector2f::ZeroVector, Tint));
  }
  // MakeCustomVerts copies both arrays into the element list.
  FSlateDrawElement::MakeCustomVerts(Out, Layer, FSlateResourceHandle(), Vertices, Mesh.Indices, nullptr, 0, 0);
}
}  // namespace CyberlaneCursor

void SCyberlaneCursor::Construct(const FArguments& InArgs) {
  Context = InArgs._Context;
  check(Context && Context->Style);
  // It takes no pointer event, whatever visibility its holder asked for.
  SetVisibility(EVisibility::HitTestInvisible);
  SetCanTick(false);
  // Build the shapes now, not in the first paint.
  CyberlaneCursor::Shapes();
}

void SCyberlaneCursor::SetPointer(FVector2D InPointer) {
  if (Pointer != InPointer) {
    Pointer = InPointer;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

void SCyberlaneCursor::SetMode(cl::view::Hud::Cursor InMode) {
  if (Mode != InMode) {
    Mode = InMode;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

void SCyberlaneCursor::SetIsMouseHeld(bool bInHeld) {
  if (bMouseHeld != bInHeld) {
    bMouseHeld = bInHeld;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

void SCyberlaneCursor::SetIsOverOpenField(bool bInOverField) {
  if (bOverOpenField != bInOverField) {
    bOverOpenField = bInOverField;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

void SCyberlaneCursor::SetIsOverControl(bool bInOverControl) {
  if (bOverControl != bInOverControl) {
    bOverControl = bInOverControl;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

FVector2D SCyberlaneCursor::ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const {
  // It is given the viewport by its holder and asks for nothing.
  return FVector2D::ZeroVector;
}

int32 SCyberlaneCursor::OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
                                FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const {
  using namespace CyberlaneCursor;
  // The marks show over the open field only; aim has no shape of its own (the sheet's table of modes).
  const bool bAttack = bOverOpenField && Mode == EMode::Attack;
  const bool bAttackMove = bOverOpenField && Mode == EMode::AttackMove;
  const FCyberlaneUiStyle& Style = *Context->Style;
  const FShapes& All = Shapes();
  const FVector2f At(Pointer);
  const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
  const auto Faded = [Opacity](FLinearColor Colour) {
    Colour.A *= Opacity;
    return Colour;
  };

  if (!bMouseHeld) {
    if (!bAttackMove) {
      return LayerId;
    }
    Draw(OutDrawElements, LayerId, AllottedGeometry, All.FreeSightUnder, At, Faded(FLinearColor::Black));
    Draw(OutDrawElements, LayerId + 1, AllottedGeometry, All.FreeSight, At, Faded(Style.CAttackMove));
    return LayerId + 1;
  }

  const FShape& Shape = bAttackMove ? All.AttackMove : bAttack ? All.Attack : All.Pointer;
  const FLinearColor Ink = bAttackMove ? Style.CAttackMove : bAttack ? Style.CBad : bOverControl ? Style.CAccent : Style.CInk;
  for (const FVector2f& Offset : ShadowOffsets) {
    Draw(OutDrawElements, LayerId, AllottedGeometry, Shape.Shadow, At + Offset, Faded(Style.CVoid));
  }
  Draw(OutDrawElements, LayerId + 1, AllottedGeometry, Shape.Ink, At, Faded(Ink));
  return LayerId + 1;
}
