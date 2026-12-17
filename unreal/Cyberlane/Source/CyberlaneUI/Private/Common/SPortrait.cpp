// A figure's picture in a box: the face cropped from its splash, or the bust. Design: docs/unreal/modules/ui/tokens.md,
// section SPortrait. Browser reference: menu/art.ts:12-33, game/hud/portrait.ts, ui/hud.css:29-35, 55, 133.
// The textures and the material are made by unreal/Cyberlane/Build/make_ui_art.py.
#include "SPortrait.h"

#include "CyberlaneUILog.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "UiBrushes.h"
#include "UiText.h"

namespace CyberlanePortrait {
namespace {
// The splash the face boxes are measured in (art/characters/splash/faces.json); the imported texture is the same
// picture at another size, addressed in fractions.
constexpr float SplashWidth = 1536.f;
constexpr float SplashHeight = 2048.f;

/** A figure's face box in pixels of the splash: x0, y0, x1, y1 (the sheet's table). */
struct FFace {
  std::string_view Figure;
  float X0, Y0, X1, Y1;
};
constexpr FFace Faces[] = {
    {"lux", 414, 220, 854, 660},  {"hush", 479, 68, 879, 468},     {"magpie", 623, 133, 963, 473}, {"halo", 476, 150, 816, 490},
    {"afk", 650, 200, 990, 540},  {"oma", 463, 260, 823, 620},     {"opal", 524, 215, 912, 603},   {"volty", 478, 322, 1298, 1142},
    {"mvp", 486, 310, 866, 690},  {"sudo", 325, 220, 765, 660},
};

/** One picture: its texture in an instance of the portrait material, as a Slate resource. */
struct FPicture {
  TStrongObjectPtr<UMaterialInstanceDynamic> Material;
  FSlateBrush Brush;
  FSlateResourceHandle Handle;
  /** Width over height of the picture as delivered. */
  float Aspect = 1.f;

  void Load(UMaterialInterface* Parent, const FString& Asset, float InAspect) {
    UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Asset, nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Texture || !Parent) {
      return;
    }
    Aspect = InAspect > 0.f ? InAspect : float(Texture->GetSizeX()) / float(FMath::Max(1, Texture->GetSizeY()));
    Material.Reset(UMaterialInstanceDynamic::Create(Parent, GetTransientPackage()));
    Material->SetTextureParameterValue(TEXT("Picture"), Texture);
    Brush.SetResourceObject(Material.Get());
    Brush.SetImageSize(FVector2f(Texture->GetSizeX(), Texture->GetSizeY()));
    Brush.DrawAs = ESlateBrushDrawType::Image;
  }

  const FSlateResourceHandle* Resource() {
    if (!Material.IsValid() || !FSlateApplication::IsInitialized()) {
      return nullptr;
    }
    if (!Handle.IsValid()) {
      Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(Brush);
    }
    return Handle.IsValid() ? &Handle : nullptr;
  }
};

/** Every figure's two pictures, loaded once and kept for the process, in the order of Faces. */
struct FGallery {
  FPicture Face[UE_ARRAY_COUNT(Faces)];
  FPicture Bust[UE_ARRAY_COUNT(Faces)];

  FGallery() {
    UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Materials/M_Portrait.M_Portrait"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Parent) {
      UE_LOG(LogCyberlaneUI, Warning, TEXT("Portraits are not drawn: /Game/UI/Materials/M_Portrait is missing (Build/make_ui_art.py makes it)."));
      return;
    }
    for (int32 I = 0; I < UE_ARRAY_COUNT(Faces); ++I) {
      const FString Id = CyberlaneUiText::String(Faces[I].Figure);
      Face[I].Load(Parent, FString::Printf(TEXT("/Game/UI/Art/Portraits/%s.%s"), *Id, *Id), SplashWidth / SplashHeight);
      Bust[I].Load(Parent, FString::Printf(TEXT("/Game/UI/Art/Portraits/%s_bust.%s_bust"), *Id, *Id), 0.f);
      if (!Face[I].Material.IsValid() && !Bust[I].Material.IsValid()) {
        UE_LOG(LogCyberlaneUI, Warning, TEXT("No portrait of %s below /Game/UI/Art/Portraits."), *Id);
      }
    }
  }
};

FGallery& Gallery() {
  static FGallery Loaded;
  return Loaded;
}

/** The four vertices and six indices of the one quad, reused: MakeCustomVerts copies them into the element. */
struct FQuad {
  TArray<FSlateVertex> Vertices;
  TArray<SlateIndex> Indices;
  FQuad() {
    Vertices.SetNum(4);
    Indices = {0, 1, 2, 0, 2, 3};
  }
};

/** The part of a picture (in fractions of it) that lies on a part of the box (in Slate units). */
struct FCut {
  FVector2f BoxMin, BoxMax, UvMin, UvMax;
};

/** Where the picture ends inside the box, the box part ends with it: nothing is sampled outside the picture. */
void KeepInsidePicture(FCut& Cut) {
  for (int32 Axis = 0; Axis < 2; ++Axis) {
    const float Span = Cut.UvMax[Axis] - Cut.UvMin[Axis];
    if (Span <= 0.f) {
      continue;
    }
    const float PerUv = (Cut.BoxMax[Axis] - Cut.BoxMin[Axis]) / Span;
    if (Cut.UvMin[Axis] < 0.f) {
      Cut.BoxMin[Axis] -= Cut.UvMin[Axis] * PerUv;
      Cut.UvMin[Axis] = 0.f;
    }
    if (Cut.UvMax[Axis] > 1.f) {
      Cut.BoxMax[Axis] -= (Cut.UvMax[Axis] - 1.f) * PerUv;
      Cut.UvMax[Axis] = 1.f;
    }
  }
}
}  // namespace

FArt Find(cl::view::Text Figure) {
  Gallery();
  for (int32 I = 0; I < UE_ARRAY_COUNT(Faces); ++I) {
    if (Faces[I].Figure == Figure) {
      return {I};
    }
  }
  return {};
}

int32 Paint(const CyberlaneUiBrushes::FPaint& Paint, const FArt& Art, bool bFace, ECyberlanePortraitLook Look) {
  const FVector2f Box = Paint.Geometry.GetLocalSize();
  if (Art.Index == INDEX_NONE || Box.X <= 0.f || Box.Y <= 0.f) {
    return Paint.Layer;
  }
  FGallery& Pictures = Gallery();
  // The face where it is asked for and exists, else the bust; a figure with only one of the two shows that one.
  const bool bUseFace = (bFace && Pictures.Face[Art.Index].Material.IsValid()) || !Pictures.Bust[Art.Index].Material.IsValid();
  FPicture& Picture = bUseFace ? Pictures.Face[Art.Index] : Pictures.Bust[Art.Index];
  const FSlateResourceHandle* Resource = Picture.Resource();
  if (!Resource) {
    return Paint.Layer;
  }

  FCut Cut{FVector2f::ZeroVector, Box, FVector2f::ZeroVector, FVector2f::UnitVector};
  if (bUseFace && bFace) {
    // The sheet's crop: the picture is drawn side x 1536 / (x1 - x0) wide, with the face box's centre on the box's.
    const FFace& Face = Faces[Art.Index];
    const float Width = FMath::Max(Box.X, Box.Y) * SplashWidth / (Face.X1 - Face.X0);
    const FVector2f Drawn(Width, Width * SplashHeight / SplashWidth);
    const FVector2f Centre((Face.X0 + Face.X1) * 0.5f / SplashWidth, (Face.Y0 + Face.Y1) * 0.5f / SplashHeight);
    const FVector2f Half = Box * 0.5f / Drawn;
    Cut.UvMin = Centre - Half;
    Cut.UvMax = Centre + Half;
  } else {
    // `object-fit: cover; object-position: top center`.
    const float Scale = FMath::Max(Box.X, Box.Y * Picture.Aspect);
    const FVector2f Drawn(Scale, Scale / Picture.Aspect);
    const float HalfWidth = Box.X * 0.5f / Drawn.X;
    Cut.UvMin = FVector2f(0.5f - HalfWidth, 0.f);
    Cut.UvMax = FVector2f(0.5f + HalfWidth, Box.Y / Drawn.Y);
  }
  KeepInsidePicture(Cut);
  if (Cut.BoxMax.X <= Cut.BoxMin.X || Cut.BoxMax.Y <= Cut.BoxMin.Y) {
    return Paint.Layer;
  }

  // The material's flags (0 or 1 per channel: offline in the strip, offline in the own panel, unknown) and the
  // opacity; Slate leaves a custom mesh's vertex colour to the material.
  const FColor Flags(Look == ECyberlanePortraitLook::OfflineStrip ? 255 : 0, Look == ECyberlanePortraitLook::OfflinePanel ? 255 : 0,
                     Look == ECyberlanePortraitLook::Unknown ? 255 : 0, uint8(FMath::RoundToInt(FMath::Clamp(Paint.Opacity, 0.f, 1.f) * 255.f)));
  static thread_local FQuad Quad;
  const FSlateRenderTransform& Transform = Paint.Geometry.GetAccumulatedRenderTransform();
  const auto Corner = [&](float X, float Y, float U, float V) {
    return FSlateVertex::Make<ESlateVertexRounding::Enabled>(Transform, FVector2f(X, Y), FVector2f(U, V), Flags);
  };
  Quad.Vertices[0] = Corner(Cut.BoxMin.X, Cut.BoxMin.Y, Cut.UvMin.X, Cut.UvMin.Y);
  Quad.Vertices[1] = Corner(Cut.BoxMax.X, Cut.BoxMin.Y, Cut.UvMax.X, Cut.UvMin.Y);
  Quad.Vertices[2] = Corner(Cut.BoxMax.X, Cut.BoxMax.Y, Cut.UvMax.X, Cut.UvMax.Y);
  Quad.Vertices[3] = Corner(Cut.BoxMin.X, Cut.BoxMax.Y, Cut.UvMin.X, Cut.UvMax.Y);
  FSlateDrawElement::MakeCustomVerts(Paint.Out, Paint.Layer, *Resource, Quad.Vertices, Quad.Indices, nullptr, 0, 0);
  return Paint.Layer;
}
}  // namespace CyberlanePortrait

void SCyberlanePortrait::Construct(const FArguments& InArgs) {
  Context = InArgs._Context;
  bFace = InArgs._IsFace;
  Look = InArgs._Look;
  const FTCHARToUTF8 Figure(*InArgs._Figure);
  Art = CyberlanePortrait::Find(cl::view::Text(Figure.Get(), Figure.Length()));
}

void SCyberlanePortrait::SetFigure(cl::view::Text InFigure) {
  const CyberlanePortrait::FArt Found = CyberlanePortrait::Find(InFigure);
  if (Found == Art) {
    return;
  }
  Art = Found;
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SCyberlanePortrait::SetIsFace(bool bInIsFace) {
  if (bFace == bInIsFace) {
    return;
  }
  bFace = bInIsFace;
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SCyberlanePortrait::SetLook(ECyberlanePortraitLook InLook) {
  if (Look == InLook) {
    return;
  }
  Look = InLook;
  Invalidate(EInvalidateWidgetReason::Paint);
}

FVector2D SCyberlanePortrait::ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const {
  // A portrait fills the box its slot gives it.
  return FVector2D::ZeroVector;
}

int32 SCyberlanePortrait::OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
                                  FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const {
  return CyberlanePortrait::Paint({OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A}, Art, bFace, Look);
}
