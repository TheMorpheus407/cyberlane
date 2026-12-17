// The picture's vignette under the HUD: the corners fall off towards the blue-hour dark. Design:
// docs/unreal/modules/ui/hud.md, section Vignette.cpp. Browser reference: game/world.css:5-10 (the radial gradient),
// game/game.ts:578-587 (its place in the layers).
//
// A still layer: the mesh of 48 x 27 cells is made once with the alpha at each corner; a paint only stands the
// corners on the viewport.
#include "Common/UiBrushes.h"
#include "CyberlaneScreenRegistry.h"
#include "CyberlaneUiContext.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/SLeafWidget.h"

namespace Vignette {
constexpr int32 Layer = -10;
constexpr int32 Columns = 48;
constexpr int32 Rows = 27;
constexpr int32 Stride = Columns + 1;
// world.css: radial-gradient(ellipse 78% 74% at 50% 46%, transparent 58%, 0.3 at 100%).
const FVector2f Centre(0.5f, 0.46f);
const FVector2f Radii(0.78f, 0.74f);
constexpr float ClearRadius = 0.58f;
constexpr float FalloffWidth = 0.42f;
constexpr float EdgeAlpha = 0.3f;

float AlphaAt(FVector2f UV) {
  const float Distance = ((UV - Centre) / Radii).Size();
  return EdgeAlpha * FMath::Clamp((Distance - ClearRadius) / FalloffWidth, 0.f, 1.f);
}

class SElement final : public SLeafWidget {
public:
  SLATE_BEGIN_ARGS(SElement) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, const FLinearColor& Ink) {
    SetVisibility(EVisibility::HitTestInvisible);
    Vertices.Reserve(Stride * (Rows + 1));
    Indices.Reserve(Columns * Rows * 6);
    for (int32 Row = 0; Row <= Rows; ++Row) {
      for (int32 Column = 0; Column <= Columns; ++Column) {
        // The texture coordinates carry the corner's place as a share of the viewport.
        const FVector2f UV(static_cast<float>(Column) / Columns, static_cast<float>(Row) / Rows);
        Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), UV, UV, Ink.CopyWithNewOpacity(AlphaAt(UV)).ToFColorSRGB()));
        if (Row < Rows && Column < Columns) {
          const SlateIndex TopLeft = static_cast<SlateIndex>(Row * Stride + Column);
          const SlateIndex TopRight = TopLeft + 1, BottomLeft = TopLeft + Stride, BottomRight = BottomLeft + 1;
          Indices.Append({TopLeft, TopRight, BottomRight, TopLeft, BottomRight, BottomLeft});
        }
      }
    }
  }

private:
  virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

  virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&,
                        bool) const override {
    const FVector2f Size(Geometry.GetLocalSize());
    const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
    for (FSlateVertex& Vertex : Vertices) Vertex.Position = TransformPoint(Transform, FVector2f(Vertex.TexCoords[0], Vertex.TexCoords[1]) * Size);
    const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(CyberlaneUiBrushes::White());
    FSlateDrawElement::MakeCustomVerts(Out, LayerId, Handle, Vertices, Indices, nullptr, 0, 0);
    return LayerId;
  }

  mutable TArray<FSlateVertex> Vertices;
  TArray<SlateIndex> Indices;
};

bool Shown(const cl::view::Frame& Frame) {
  using cl::view::Screen;
  return Frame.screen == Screen::Loading || Frame.screen == Screen::Match || Frame.screen == Screen::Result;
}
}  // namespace Vignette

CYBERLANE_REGISTER(Screen, Vignette) {
  Registry.Add(TEXT("Vignette"), FCyberlaneScreenEntry{Vignette::Layer,
                                                       [](FCyberlaneUiContext& Context) -> TSharedRef<SWidget> {
                                                         return SNew(Vignette::SElement, Context.Style->VignetteInk);
                                                       },
                                                       &Vignette::Shown});
}
