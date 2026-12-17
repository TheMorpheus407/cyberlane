// A Program's tile from the tile atlas, tinted in its material. Design: docs/unreal/modules/ui/tokens.md, section
// SProgramIcon. Browser reference: programs/iconUrls.ts, content/program-icons.json.
// The atlas and the material are made by unreal/Cyberlane/Build/make_ui_art.py, which states the same layout.
#include "SProgramIcon.h"

#include "CyberlaneUILog.h"
#include "Framework/Application/SlateApplication.h"
#include "Materials/MaterialInterface.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "UiBrushes.h"

namespace CyberlaneProgramIcon {
namespace {
// The atlas /Game/UI/Icons/Tiles: 2048 x 2048, cells of 256 in 8 columns, a tile 224 wide in the middle of its cell
// (its edge repeated through the 16 px around it). index = set * 16 + (NN - 1); set: attack 0, control 1, utility 2.
constexpr float AtlasSide = 2048.f;
constexpr float CellSide = 256.f;
constexpr float TileSide = 224.f;
constexpr float Gutter = 16.f;
constexpr int32 Columns = 8;
constexpr int32 TilesPerSet = 16;
constexpr std::string_view Sets[] = {"attack", "control", "utility"};
// content/program-icons.json, "fallback": utility/15 (make_ui_art.py asserts it).
constexpr int32 FallbackIndex = 2 * TilesPerSet + 14;
constexpr std::string_view ShopPrefix = "tile:";
// The material's flags by FTile::Tint: the vertex colour's red, green and blue say kinetic, tech, override.
constexpr std::string_view Tints[] = {"kinetic", "tech", "override"};

/** The material that samples the atlas, loaded once and kept for the process; its Slate resource is asked for again
    only when the renderer dropped it. */
struct FArt {
  TStrongObjectPtr<UMaterialInterface> Material;
  FSlateBrush Brush;
  FSlateResourceHandle Handle;

  FArt() : Material(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Materials/M_ProgramTile.M_ProgramTile"), nullptr, LOAD_NoWarn | LOAD_Quiet)) {
    if (!Material.IsValid()) {
      UE_LOG(LogCyberlaneUI, Warning, TEXT("Program tiles are not drawn: /Game/UI/Materials/M_ProgramTile is missing (Build/make_ui_art.py makes it)."));
      return;
    }
    Brush.SetResourceObject(Material.Get());
    Brush.SetImageSize(FVector2f(TileSide, TileSide));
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

FArt& Art() {
  static FArt Loaded;
  return Loaded;
}

/** "<set>/<nn>" as the atlas index; INDEX_NONE for anything else. */
int32 IndexOf(cl::view::Text Id) {
  for (int32 Set = 0; Set < UE_ARRAY_COUNT(Sets); ++Set) {
    const std::string_view Name = Sets[Set];
    if (Id.size() != Name.size() + 3 || Id.substr(0, Name.size()) != Name || Id[Name.size()] != '/') {
      continue;
    }
    const char Tens = Id[Name.size() + 1], Ones = Id[Name.size() + 2];
    if (Tens < '0' || Tens > '9' || Ones < '0' || Ones > '9') {
      return INDEX_NONE;
    }
    const int32 Number = (Tens - '0') * 10 + (Ones - '0');
    return Number >= 1 && Number <= TilesPerSet ? Set * TilesPerSet + Number - 1 : INDEX_NONE;
  }
  return INDEX_NONE;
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
}  // namespace

FTile Find(cl::view::Text Icon, cl::view::Text Tint) {
  Art();
  FTile Tile;
  if (Icon.substr(0, ShopPrefix.size()) == ShopPrefix) {
    Icon.remove_prefix(ShopPrefix.size());
  }
  if (Icon.empty()) {
    return Tile;
  }
  const int32 Index = IndexOf(Icon);
  Tile.Index = Index == INDEX_NONE ? FallbackIndex : Index;
  for (int32 I = 0; I < UE_ARRAY_COUNT(Tints); ++I) {
    if (Tint == Tints[I]) {
      Tile.Tint = uint8(I + 1);
    }
  }
  return Tile;
}

int32 Paint(const CyberlaneUiBrushes::FPaint& Paint, const FTile& Tile) {
  const FVector2f Box = Paint.Geometry.GetLocalSize();
  if (Tile.Index == INDEX_NONE || Box.X <= 0.f || Box.Y <= 0.f) {
    return Paint.Layer;
  }
  const FSlateResourceHandle* Resource = Art().Resource();
  if (!Resource) {
    return Paint.Layer;
  }
  // Cover: the square tile scaled to the box's longer side and centred; what the box does not show is left out of
  // the texture coordinates, so nothing is clipped.
  const float Longer = FMath::Max(Box.X, Box.Y);
  const FVector2f Shown(Box.X / Longer * TileSide, Box.Y / Longer * TileSide);
  const FVector2f Cell(float(Tile.Index % Columns) * CellSide, float(Tile.Index / Columns) * CellSide);
  const FVector2f Min = (Cell + FVector2f(Gutter, Gutter) + (FVector2f(TileSide, TileSide) - Shown) * 0.5f) / AtlasSide;
  const FVector2f Max = Min + Shown / AtlasSide;
  // The material's flags (0 or 1 per channel) and the opacity; Slate leaves a custom mesh's vertex colour to the material.
  const FColor Flags(Tile.Tint == 1 ? 255 : 0, Tile.Tint == 2 ? 255 : 0, Tile.Tint == 3 ? 255 : 0,
                     uint8(FMath::RoundToInt(FMath::Clamp(Paint.Opacity, 0.f, 1.f) * 255.f)));
  static thread_local FQuad Quad;
  const FSlateRenderTransform& Transform = Paint.Geometry.GetAccumulatedRenderTransform();
  const auto Corner = [&](float X, float Y, float U, float V) {
    return FSlateVertex::Make<ESlateVertexRounding::Enabled>(Transform, FVector2f(X, Y), FVector2f(U, V), Flags);
  };
  Quad.Vertices[0] = Corner(0.f, 0.f, Min.X, Min.Y);
  Quad.Vertices[1] = Corner(Box.X, 0.f, Max.X, Min.Y);
  Quad.Vertices[2] = Corner(Box.X, Box.Y, Max.X, Max.Y);
  Quad.Vertices[3] = Corner(0.f, Box.Y, Min.X, Max.Y);
  FSlateDrawElement::MakeCustomVerts(Paint.Out, Paint.Layer, *Resource, Quad.Vertices, Quad.Indices, nullptr, 0, 0);
  return Paint.Layer;
}
}  // namespace CyberlaneProgramIcon

void SCyberlaneProgramIcon::Construct(const FArguments& InArgs) {
  Context = InArgs._Context;
  Size = InArgs._Size;
}

void SCyberlaneProgramIcon::SetIcon(cl::view::Text InIcon, cl::view::Text InTint) {
  SetTile(CyberlaneProgramIcon::Find(InIcon, InTint));
}

void SCyberlaneProgramIcon::SetTile(const CyberlaneProgramIcon::FTile& InTile) {
  if (Tile == InTile) {
    return;
  }
  Tile = InTile;
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SCyberlaneProgramIcon::SetSize(float InSize) {
  if (Size == InSize) {
    return;
  }
  Size = InSize;
  Invalidate(EInvalidateWidgetReason::Layout);
}

FVector2D SCyberlaneProgramIcon::ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const {
  return FVector2D(Size, Size);
}

int32 SCyberlaneProgramIcon::OnPaint(const FPaintArgs& /*Args*/, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
                                     FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const {
  return CyberlaneProgramIcon::Paint({OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A}, Tile);
}
