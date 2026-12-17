// The fog of war in the world (World.md 5.7): what the viewer's team does not see lies under a veil whose soft edge
// follows vision. Reference: packages/client/src/game/fog.ts (the field), world/shaderCommon.ts (the veil),
// mapmesh.ts:19-22 (the texture: one byte per 1 m cell, read smoothed).
//
// The veil is the post-process material M_FogOfWar (Build/make_fog_of_war.py) on an unbound volume of this layer's
// own. Each frame whose Frame::fog carries another revision writes the field into the material's own 8-bit texture
// (T_FogField, an asset of 256 x 256 texels; the field lies in its top left corner). The
// field knows only ground a unit can stand on; closed ground (blocks, walls, buildings) carries no fact, so it is
// filled in from the streets around it (FCyberlaneFogFill): a house front lining a seen street is as clear as the
// street, one lining an unseen street lies in the fog with it, and the veil reads as one region with one edge.
// Without a field (menus, a scene without a match) the volume is off and the frame costs nothing.
#include "CyberlaneJson.h"
#include "CyberlaneWorldLayerRegistry.h"
#include "CyberlaneWorldLog.h"
#include "CyberlaneWorldSubsystem.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "client/view/frame.h"
#include "client/view/world.h"

using namespace CyberlaneJson;

namespace {
/**
 * The veil is drawn from this long after the match screen began, never while the loading runs. Drawn in the
 * loading's frames (while its row of every model and its effect pools stood behind the card and their pipelines were
 * made), the pass lost the graphics device in most of the packaged game's starts; switched on ten seconds into the
 * match it never did. Under the loading's card nothing of it would be seen.
 */
constexpr double kAfterMatchBegan = 1.0;
/** Seconds over which the unseen ground darkens when the veil first comes on (the field eased from all seen). */
constexpr float kRollInSeconds = 0.6f;

// For proofs and measurements: the veil off and on between two stills of one run, or the field painted.
TAutoConsoleVariable<int32> CVarFogOfWar(TEXT("Cyberlane.FogOfWar"), 1, TEXT("The fog of war in the world: 0 off, 1 on, 2 paints the field over the picture (red unseen, green seen)."));

/**
 * Fills closed cells of the field from the open ground around them. For every closed cell, rays in twelve
 * directions find the nearest open cell each (within Reach cells); the cell takes their values weighted by
 * 1 / distance squared. A closed cell that no ray connects to open ground counts as seen: nothing out there is
 * hidden from anyone.
 */
struct FCyberlaneFogFill {
  static constexpr int32 Rays = 12, Reach = 32;
  int32 Cols = 0, Rows = 0;
  /** Per cell: where its anchors start in Anchor/Weight; open cells have none (First[c] == First[c + 1]). */
  TArray<int32> First;
  TArray<int32> Anchor;
  TArray<float> Weight;
  TBitArray<> Open;

  void Build(int32 InCols, int32 InRows, TFunctionRef<bool(int32 Col, int32 Row)> IsOpen) {
    Cols = InCols;
    Rows = InRows;
    const int32 Count = Cols * Rows;
    Open.Init(false, Count);
    for (int32 Row = 0; Row < Rows; ++Row)
      for (int32 Col = 0; Col < Cols; ++Col) Open[Row * Cols + Col] = IsOpen(Col, Row);
    First.Reset(Count + 1);
    Anchor.Reset();
    Weight.Reset();
    double DirX[Rays], DirY[Rays];
    for (int32 R = 0; R < Rays; ++R) {
      DirX[R] = FMath::Cos(2.0 * UE_DOUBLE_PI * R / Rays);
      DirY[R] = FMath::Sin(2.0 * UE_DOUBLE_PI * R / Rays);
    }
    for (int32 Row = 0; Row < Rows; ++Row) {
      for (int32 Col = 0; Col < Cols; ++Col) {
        First.Add(Anchor.Num());
        if (Open[Row * Cols + Col]) continue;
        const int32 Begin = Anchor.Num();
        float Sum = 0.f;
        for (int32 R = 0; R < Rays; ++R) {
          for (int32 Step = 1; Step <= Reach; ++Step) {
            // Halves round away from zero, so that a ray and its opposite walk mirrored cells and the fill has no lean.
            const double X = DirX[R] * Step, Y = DirY[R] * Step;
            const int32 C = Col + (X < 0 ? -FMath::FloorToInt32(0.5 - X) : FMath::FloorToInt32(X + 0.5));
            const int32 W = Row + (Y < 0 ? -FMath::FloorToInt32(0.5 - Y) : FMath::FloorToInt32(Y + 0.5));
            if (C < 0 || W < 0 || C >= Cols || W >= Rows) break;
            if (!Open[W * Cols + C]) continue;
            const float Share = 1.f / float(FMath::Square(C - Col) + FMath::Square(W - Row));
            Anchor.Add(W * Cols + C);
            Weight.Add(Share);
            Sum += Share;
            break;
          }
        }
        for (int32 I = Begin; I < Anchor.Num(); ++I) Weight[I] /= Sum;
      }
    }
    First.Add(Anchor.Num());
  }

  /** The field as the texture carries it: open cells as the view gives them, closed cells filled in. */
  void Bytes(const float* Value, uint8* Out) const {
    const int32 Count = Cols * Rows;
    for (int32 C = 0; C < Count; ++C) {
      float Seen = 1.f;
      if (Open[C]) {
        Seen = Value[C];
      } else if (First[C] != First[C + 1]) {
        Seen = 0.f;
        for (int32 I = First[C]; I < First[C + 1]; ++I) Seen += Weight[I] * Value[Anchor[I]];
      }
      Out[C] = static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(Seen, 0.f, 1.f) * 255.f));
    }
  }
};

/**
 * What the layer holds between frames. The volume owns the material instance; the material names the texture.
 *
 * An instance gets every value it will ever have in the frame it is made, before anything draws it, and is never
 * changed afterwards: a change (another grid, the field painted for a proof) makes a new instance in its place.
 * Values set on an instance frames after it was made and placed in the volume (the field's grid, before that the
 * field's texture) lost the graphics device in most of the packaged game's starts, in the first frame the pass was
 * drawn (NVIDIA Xid 13, the address ending 00010ba0 that the menu's pictures and Lumen's capture of skinned meshes
 * gave before). The figures' pass sets its values in the frame it makes its
 * instance and never lost it.
 */
struct FFogOfWarState {
  TWeakObjectPtr<UWorld> World;
  TWeakObjectPtr<APostProcessVolume> Volume;
  TWeakObjectPtr<UMaterialInstanceDynamic> Material;
  TWeakObjectPtr<UMaterialInterface> Veil;
  /** The scene's own values for the material ("fogOfWar": {"scalars": {...}, "colors": {...}}). */
  TMap<FName, float> Scalars;
  TMap<FName, FLinearColor> Colors;
  /** What the instance in the volume was made with. */
  FLinearColor MadeMapSize = FLinearColor::Transparent;
  bool bMadeDebug = false;
  TWeakObjectPtr<UTexture2D> Field;
  TWeakObjectPtr<UCyberlaneWorldSubsystem> Subsystem;
  FCyberlaneFogFill Fill;
  const cl::view::World* FillLayout = nullptr;
  uint32 FillLayoutRevision = 0;
  uint32 Revision = 0;
  int32 Shown = 1;
  int32 Fills = 0;
  double FillSeconds = 0.0;
  int32 Cols = 0, Rows = 0, EnableIn = 0;
  float Cell = 0.f;
  bool bWritten = false;
  /** Real time at which the match screen began (since the world was built); below 0 before. */
  double MatchBegan = -1.0;
  /** 0 to 1 while the veil rolls in after it first came on. */
  float RollIn = 0.f;
  /** Trial switches of a scene: the pass left out, the texture left as it is. */
  bool bNoPass = false, bNoField = false;
  TArray<uint8> Scratch;
};
FFogOfWarState State;

/**
 * The field's texture: the asset the material names (Build/make_fog_of_war.py), resident, one byte per texel or
 * four (the editor's game keeps a grey picture of the interface group as BGRA; the material reads red). Its cells
 * are rewritten in place; nothing hands a texture to the material at run time.
 */
UTexture2D* LoadField() {
  UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/FogOfWar/T_FogField.T_FogField"));
  const bool bBytes = Texture && (Texture->GetPixelFormat() == PF_G8 || Texture->GetPixelFormat() == PF_B8G8R8A8);
  if (!bBytes || Texture->IsStreamable() || Texture->GetNumMips() != 1) {
    if (!Texture) {
      UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE fog of war: /Game/FogOfWar/T_FogField.T_FogField missing (Build/remote.sh fog builds it)"));
    } else {
      UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE fog of war: T_FogField is not one resident mip of bytes (format %s, %d mips, %s); no veil"),
             GetPixelFormatString(Texture->GetPixelFormat()), Texture->GetNumMips(), Texture->IsStreamable() ? TEXT("streamable") : TEXT("resident"));
    }
    return nullptr;
  }
  return Texture;
}

/** A new instance with every value set, in place of the one in the volume (or as the first one). */
UMaterialInstanceDynamic* MakeVeil(APostProcessVolume& Volume, FLinearColor MapSize, bool bDebug) {
  UMaterialInterface* Veil = State.Veil.Get();
  UTexture2D* Field = State.Field.Get();
  if (!Veil || !Field) return nullptr;
  UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Veil, &Volume);
  for (const auto& KV : State.Scalars) Mid->SetScalarParameterValue(KV.Key, KV.Value);
  for (const auto& KV : State.Colors) Mid->SetVectorParameterValue(KV.Key, KV.Value);
  Mid->SetVectorParameterValue(TEXT("MapSize"), MapSize);
  Mid->SetScalarParameterValue(TEXT("FieldSize"), Field->GetSizeX());
  Mid->SetScalarParameterValue(TEXT("Debug"), bDebug ? 1.f : 0.f);
  TArray<FWeightedBlendable>& Blendables = Volume.Settings.WeightedBlendables.Array;
  if (UMaterialInstanceDynamic* Old = State.Material.Get()) {
    for (FWeightedBlendable& Blendable : Blendables)
      if (Blendable.Object == Old) Blendable.Object = Mid;
  } else {
    Blendables.Add(FWeightedBlendable(1.f, Mid));
  }
  State.Material = Mid;
  State.MadeMapSize = MapSize;
  State.bMadeDebug = bDebug;
  return Mid;
}

void BuildFogOfWar(const FCyberlaneWorldBuild& B) {
  State = FFogOfWarState();
  const FJsonObject& Look = B.Scene ? Sub(*B.Scene, TEXT("fogOfWar")) : Sub(FJsonObject(), TEXT(""));
  // "fogOfWar": { "off": true } of a scene leaves the pass out (for measuring it and for stills without it).
  if (Look.HasField(TEXT("off")) && Look.GetBoolField(TEXT("off"))) return;
  // "fogOfWar": { "material": "<object path>" } draws another material in the pass's place (for trying variants).
  FString Path = TEXT("/Game/FogOfWar/M_FogOfWar.M_FogOfWar");
  Look.TryGetStringField(TEXT("material"), Path);
  UMaterialInterface* Veil = LoadObject<UMaterialInterface>(nullptr, *Path);
  if (!Veil) {
    UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE fog of war: %s missing (Build/remote.sh fog builds it)"), *Path);
    return;
  }
  UTexture2D* Field = LoadField();
  if (!Field) return;
  APostProcessVolume* Volume = B.World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
  Volume->bUnbound = true;
  Volume->bEnabled = false;
  // "fogOfWar": { "scalars": {...}, "colors": {...} } sets the material's parameters (Build/make_fog_of_war.py names them).
  for (const auto& KV : Sub(Look, TEXT("scalars")).Values) State.Scalars.Add(FName(*KV.Key), KV.Value->AsNumber());
  for (const auto& KV : Sub(Look, TEXT("colors")).Values) {
    const TArray<TSharedPtr<FJsonValue>>& A = KV.Value->AsArray();
    if (A.Num() >= 3) State.Colors.Add(FName(*KV.Key), FLinearColor(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()));
  }
  State.World = B.World;
  State.Volume = Volume;
  State.Veil = Veil;
  State.Field = Field;
  // The grid the map will have (1 m cells over the scene's map); the first frame with a field confirms it.
  State.Shown = CVarFogOfWar.GetValueOnGameThread();
  const double Width = B.Subsystem ? B.Subsystem->MapWidth : 240.0, Height = B.Subsystem ? B.Subsystem->MapHeight : 150.0;
  if (!MakeVeil(*Volume, FLinearColor(FMath::CeilToFloat(Width), FMath::CeilToFloat(Height), 1.f, 0.f), State.Shown == 2)) return;
  // "fogOfWar": { "noPass": true } writes the field and leaves the pass out; { "noField": true } draws the pass and
  // leaves the texture as it is (both for finding what loses the device).
  State.bNoPass = Look.HasField(TEXT("noPass")) && Look.GetBoolField(TEXT("noPass"));
  State.bNoField = Look.HasField(TEXT("noField")) && Look.GetBoolField(TEXT("noField"));
  State.Subsystem = B.Subsystem;
}

void FrameFogOfWar(const cl::view::Frame& Frame, UWorld* World) {
  APostProcessVolume* Volume = State.Volume.Get();
  UMaterialInstanceDynamic* Mid = State.Material.Get();
  if (!Volume || !Mid || State.World.Get() != World) return;
  const cl::view::Fog& Fog = Frame.fog;
  const int64 Count = int64(Fog.cols) * Fog.rows;
  const int32 Show = CVarFogOfWar.GetValueOnGameThread();
  State.Shown = Show;
  const double Now = FPlatformTime::Seconds();
  if (Frame.screen == cl::view::Screen::Match && State.MatchBegan < 0.0) State.MatchBegan = Now;
  if (Frame.screen != cl::view::Screen::Match && Frame.screen != cl::view::Screen::Result) State.MatchBegan = -1.0;
  const bool bInMatch = Show != 0 && State.MatchBegan >= 0.0 && Now - State.MatchBegan >= kAfterMatchBegan;
  if (!bInMatch || Fog.cols <= 0 || Fog.rows <= 0 || Count > 4096 * 4096 || Fog.value.size() != static_cast<SIZE_T>(Count) || !(Fog.cell > 0.f)) {
    if (Volume->bEnabled) {
      Volume->bEnabled = false;
      State.bWritten = false;
      UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE fog of war: off (%s)"), Show == 0 ? TEXT("Cyberlane.FogOfWar 0") : State.MatchBegan < 0.0 ? TEXT("no match running") : TEXT("no field in the frame"));
    }
    return;
  }

  UTexture2D* Field = State.Field.Get();
  if (!Field) return;
  const bool bNewField = State.Cols != Fog.cols || State.Rows != Fog.rows || State.Cell != Fog.cell;
  const cl::view::World* Layout = Frame.world;
  const bool bLayoutGrid = Layout && Layout->cols > 0 && Layout->rows > 0 && Layout->cell > 0.f && Layout->open.size() == static_cast<SIZE_T>(int64(Layout->cols) * Layout->rows);
  const bool bNewFill = bNewField || State.FillLayout != (bLayoutGrid ? Layout : nullptr) || (bLayoutGrid && State.FillLayoutRevision != Layout->revision);
  if (bNewFill) {
    // Open ground: the rules' grid at the centre of each fog cell (fog.ts, the constructor); the grid comes with the
    // frame's world, or from the scene file through the subsystem.
    const UCyberlaneWorldSubsystem* Subsystem = State.Subsystem.Get();
    const double Cell = Fog.cell;
    State.Fill.Build(Fog.cols, Fog.rows, [&](int32 Col, int32 Row) {
      const double X = (Col + 0.5) * Cell, Y = (Row + 0.5) * Cell;
      if (bLayoutGrid) {
        const int32 C = FMath::FloorToInt32(X / Layout->cell), R = FMath::FloorToInt32(Y / Layout->cell);
        return C >= 0 && R >= 0 && C < Layout->cols && R < Layout->rows && Layout->open[R * Layout->cols + C] != 0;
      }
      return !Subsystem || Subsystem->IsWalkable(X, Y);
    });
    State.FillLayout = bLayoutGrid ? Layout : nullptr;
    State.FillLayoutRevision = bLayoutGrid ? Layout->revision : 0;
  }
  if (bNewField) {
    // Another grid (the first frame of a match, another map): the material learns it, and the pass is drawn two
    // frames after the cells are in the texture.
    Volume->bEnabled = false;
    if (Fog.cols > Field->GetSizeX() || Fog.rows > Field->GetSizeY()) {
      if (State.Cols != Fog.cols || State.Rows != Fog.rows)
        UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE fog of war: a field of %d x %d cells does not fit T_FogField (%d x %d); no veil"), Fog.cols, Fog.rows, Field->GetSizeX(), Field->GetSizeY());
      State.Cols = Fog.cols;
      State.Rows = Fog.rows;
      return;
    }
    State.Cols = Fog.cols;
    State.Rows = Fog.rows;
    State.Cell = Fog.cell;
    State.EnableIn = 2;
    State.bWritten = false;
    int32 OpenCells = 0;
    for (int32 C = 0; C < State.Fill.Open.Num(); ++C) OpenCells += State.Fill.Open[C] ? 1 : 0;
    UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE fog of war: field %d x %d cells of %.2f m, %d open, %d closed filled from %d anchors (%s)"), Fog.cols, Fog.rows, Fog.cell, OpenCells,
           int32(Count) - OpenCells, State.Fill.Anchor.Num(), bLayoutGrid ? TEXT("grid of the frame's world") : TEXT("grid of the scene"));
  }
  if (!Field->GetResource()) return;
  // Another grid than the instance was made with, or the field painted for a proof: a new instance, drawn two frames on.
  const FLinearColor MapSize(Fog.cols, Fog.rows, Fog.cell, 0.f);
  if (MapSize != State.MadeMapSize || (Show == 2) != State.bMadeDebug) {
    Mid = MakeVeil(*Volume, MapSize, Show == 2);
    if (!Mid) return;
    Volume->bEnabled = false;
    State.EnableIn = 2;
  }

  const bool bRolling = State.RollIn < 1.f;
  if (!State.bNoField && (bNewFill || !State.bWritten || State.Revision != Fog.revision || bRolling)) {
    State.Revision = Fog.revision;
    // The field eases, so its revision moves in most frames while a unit walks: the cells go into the standing
    // texture, the whole of it, with the field's last column and row continued to the texture's edge (the material
    // reads clamped, and beyond the map the edge cells go on).
    const int32 Wide = Field->GetSizeX(), High = Field->GetSizeY();
    const double Began = FPlatformTime::Seconds();
    State.Scratch.SetNumUninitialized(int32(Count), EAllowShrinking::No);
    State.Fill.Bytes(Fog.value.data(), State.Scratch.GetData());
    if (bRolling) {
      // The veil rolls in: every cell goes from seen to what the team sees.
      for (uint8& Cell : State.Scratch) Cell = static_cast<uint8>(FMath::RoundToInt32(255.f - (255.f - Cell) * State.RollIn));
    }
    const int32 Bpp = Field->GetPixelFormat() == PF_G8 ? 1 : 4;
    uint8* Cells = static_cast<uint8*>(FMemory::Malloc(Wide * High * Bpp));
    for (int32 Row = 0; Row < High; ++Row) {
      const uint8* From = State.Scratch.GetData() + FMath::Min(Row, Fog.rows - 1) * Fog.cols;
      uint8* To = Cells + Row * Wide * Bpp;
      if (Bpp == 1) {
        FMemory::Memcpy(To, From, Fog.cols);
        FMemory::Memset(To + Fog.cols, From[Fog.cols - 1], Wide - Fog.cols);
      } else {
        for (int32 Col = 0; Col < Wide; ++Col) {
          const uint8 Seen = From[FMath::Min(Col, Fog.cols - 1)];
          To[Col * 4] = To[Col * 4 + 1] = To[Col * 4 + 2] = Seen;
          To[Col * 4 + 3] = 255;
        }
      }
    }
    // What the field costs on the game thread, said once per 600 writes (about ten seconds of walking).
    State.FillSeconds += FPlatformTime::Seconds() - Began;
    if (++State.Fills == 600) {
      UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE fog of war: 600 fields written, %.3f ms each on the game thread"), State.FillSeconds / 600.0 * 1000.0);
      State.Fills = 0;
      State.FillSeconds = 0.0;
    }
    Field->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(0, 0, 0, 0, Wide, High), Wide * Bpp, Bpp, Cells, [](uint8* Data, const FUpdateTextureRegion2D* Region) {
      FMemory::Free(Data);
      delete Region;
    });
    State.bWritten = true;
  }
  if (!Volume->bEnabled && !State.bNoPass) {
    if (State.EnableIn > 0) {
      --State.EnableIn;
      return;
    }
    Volume->bEnabled = true;
    UE_LOG(LogCyberlaneWorld, Display, TEXT("CYBERLANE fog of war: on (%.2f s after the match screen began)"), Now - State.MatchBegan);
  }
  if (Volume->bEnabled && bRolling) State.RollIn = FMath::Min(1.f, State.RollIn + FMath::Min(float(Frame.delta), 0.1f) / kRollInSeconds);
}
}  // namespace

CYBERLANE_REGISTER(WorldLayer, FogOfWar) {
  Registry.Add(TEXT("FogOfWar"), FCyberlaneWorldLayerEntry{70, BuildFogOfWar, FrameFogOfWar});
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneFogFillTest, "Cyberlane.World.FogFill", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCyberlaneFogFillTest::RunTest(const FString&) {
  // Two streets (columns 1 and 7) with a block of five closed columns between them; column 0 and 8 are closed rims,
  // row 9 lies beyond: closed, and a ninth row of a sealed yard far from everything is not part of this small map.
  const int32 Cols = 9, Rows = 9;
  FCyberlaneFogFill Fill;
  Fill.Build(Cols, Rows, [](int32 Col, int32) { return Col == 1 || Col == 7; });
  TArray<float> Value;
  Value.Init(0.f, Cols * Rows);
  for (int32 Row = 0; Row < Rows; ++Row) Value[Row * Cols + 1] = 1.f;  // the west street is seen, the east one is not
  // The view's own wall rim (200 of 255 beside seen ground) must not reach the texture: closed cells are filled in.
  for (int32 Row = 0; Row < Rows; ++Row) Value[Row * Cols + 0] = Value[Row * Cols + 2] = 200.f / 255.f;
  TArray<uint8> Out;
  Out.SetNumUninitialized(Cols * Rows);
  Fill.Bytes(Value.GetData(), Out.GetData());
  const uint8* Mid = &Out[4 * Cols];
  TestEqual(TEXT("seen street stays seen"), int32(Mid[1]), 255);
  TestEqual(TEXT("unseen street stays unseen"), int32(Mid[7]), 0);
  TestEqual(TEXT("the rim beyond the seen street is as clear as the street"), int32(Mid[0]), 255);
  TestEqual(TEXT("the rim beyond the unseen street lies in the fog"), int32(Mid[8]), 0);
  TestTrue(TEXT("the front lining the seen street is nearly clear"), Mid[2] > 215);
  TestTrue(TEXT("the front lining the unseen street is nearly fogged"), Mid[6] < 40);
  TestTrue(TEXT("the block falls from the seen side to the unseen one"), Mid[2] > Mid[3] && Mid[3] > Mid[4] && Mid[4] > Mid[5] && Mid[5] > Mid[6]);
  TestTrue(TEXT("the middle of the block is half-way"), FMath::Abs(int32(Mid[4]) - 128) <= 6);

  // Closed ground that no ray connects to a street is clear: nothing out there is hidden.
  FCyberlaneFogFill Sealed;
  Sealed.Build(4, 4, [](int32, int32) { return false; });
  const float Zero[16] = {};
  uint8 Clear[16];
  Sealed.Bytes(Zero, Clear);
  TestEqual(TEXT("sealed ground counts as seen"), int32(Clear[5]), 255);
  return true;
}
#endif
