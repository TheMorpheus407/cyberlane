// Screen placement of bars and their attached HUD marks. Design: docs/unreal/modules/ui/hud.md, "PlateLayout.cpp".
// Browser references: game/plateLayout.ts (clampUnitPlate, attachedPlate, separateCombatPlates, PlateSmoother),
// game/game.ts (the plate per bar and the obstacle list), game/bars.ts.
#include "PlateLayout.h"

#include "CyberlaneUiContext.h"
#include "TransientLayout.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace PlateLayout {
using FRank = ECyberlanePlateRank;
// Scratch capacity only. A blocker contributes two candidate shifts.
constexpr int32 InlineBoxes = 32;
using FBoxes = TArray<FSlateRect, TInlineAllocator<InlineBoxes>>;
using FShifts = TArray<float, TInlineAllocator<2 * InlineBoxes>>;
using FTransient = FCyberlaneTransientLayout;

constexpr float LeastMargin = 2.f;
constexpr float BoxGap = 2.f;
constexpr float PlateGap = 4.f;
// Step 1 of the sheet: the plate's half width and heights from the bar's metres.
constexpr float FrameMetres = 0.09f;
constexpr float OperativeHalf = 58.f;
constexpr float BelowStructure = 0.39f, BelowOperative = 0.37f, BelowOther = 0.2f;
constexpr float AboveWithMarks = 0.78f, AboveBare = 0.34f, AboveUnits = 18.f;
constexpr float BodyTop = 6.f, BodyDepth = 0.65f;
constexpr float StructureMarginUnits = 12.f;
// Step 2: the separation's lengths in units of ws.
constexpr float OwnLimit = 24.f, LeadXUnits = 24.f, LeadYUnits = 16.f, OperativeLimitUnits = 78.f;
constexpr float SideChangeCost = 28.f, DownCost = 6.f, OwnUpBias = 8.f;
// Step 3: the smoothing.
constexpr float JumpPixels = 140.f;
constexpr double TauSeparating = 0.025, TauSettling = 0.08;
constexpr double SnapPixels = 0.2;
constexpr double LongestStep = 0.1;
/** Structures sort after units of the same priority (the browser gave their plates the ids 1,000,000 and up). */
constexpr int64 StructureIdBase = 1000000;

FSlateRect BoxAt(float X, float Y, float Half, float Above, float Below) {
  return FSlateRect(X - Half, Y - Above, X + Half, Y + Below);
}

FVector2D CentreOf(const FSlateRect& B) {
  return FVector2D((B.Left + B.Right) / 2, (B.Top + B.Bottom) / 2);
}

FSlateRect Shifted(const FSlateRect& B, FVector2D D) {
  return FSlateRect(B.Left + D.X, B.Top + D.Y, B.Right + D.X, B.Bottom + D.Y);
}

void Move(FCyberlanePlate& P, FVector2D D) {
  P.Box = Shifted(P.Box, D);
  P.Offset += D;
}

float Inside(float Value, float Low, float High) {
  // When the viewport is too small the leading margin wins.
  return FMath::Max(Low, FMath::Min(Value, High));
}

float HorizGap(const FSlateRect& A, const FSlateRect& B) {
  return FMath::Max(A.Left - B.Right, B.Left - A.Right);
}

float VertGap(const FSlateRect& A, const FSlateRect& B) {
  return FMath::Max(A.Top - B.Bottom, B.Top - A.Bottom);
}

struct FPlateSpace {
  float Width, Height, Limit, LeadX, LeadY, OperativeLimit, StructureMargin;
  TConstArrayView<FSlateRect> Hud;

  FVector2D ConstrainCentre(FVector2D C, const FSlateRect& B) const {
    const float Half = (B.Right - B.Left) / 2;
    const float HalfH = (B.Bottom - B.Top) / 2;
    return FVector2D(Inside(C.X, Half + StructureMargin, Width - Half - StructureMargin),
                     Inside(C.Y, HalfH + StructureMargin, Height - HalfH - StructureMargin));
  }

  bool Legal(const FSlateRect& B) const { return B.Top >= 1 && B.Bottom <= Height - 1 && FTransient::ClearOf(B, Hud); }

  bool IsNear(const FSlateRect& A, const FSlateRect& B) const { return HorizGap(A, B) < LeadX && VertGap(A, B) < FMath::Max(2.f, LeadY); }

  /** How far the separation has ramped in between two boxes: 1 when they touch, 0 at the lead distance. */
  float Ramp(const FSlateRect& A, const FSlateRect& B) const {
    const float H = HorizGap(A, B), V = VertGap(A, B);
    const float Gx = LeadX > 0 ? FMath::Max(0.f, H) / LeadX : H < 0 ? 0.f : 1.f;
    const float Gy = LeadY > 0 ? FMath::Max(0.f, V) / LeadY : V < 2 ? 0.f : 1.f;
    const float C = FMath::Clamp(1.f - FMath::Max(Gx, Gy), 0.f, 1.f);
    return C * C * (3 - 2 * C);
  }
};

// What a plate has near it: the largest ramp with the box it came from (the earlier one on a tie), and the
// highest top and lowest bottom among the near boxes.
struct FNearPlates {
  float Ramp = -1.f;
  float Top = TNumericLimits<float>::Max();
  float Bottom = TNumericLimits<float>::Lowest();
  FSlateRect Closest;
  bool bTouching = false;

  bool Any() const { return Ramp >= 0; }

  void Consider(const FSlateRect& B, const FSlateRect& Q, const FPlateSpace& Space) {
    if (!Space.IsNear(B, Q)) return;
    const float Weight = Space.Ramp(B, Q);
    if (Weight > Ramp) {
      Ramp = Weight;
      Closest = Q;
    }
    Top = FMath::Min(Top, Q.Top);
    Bottom = FMath::Max(Bottom, Q.Bottom);
    bTouching |= HorizGap(B, Q) <= 0 && VertGap(B, Q) <= 2;
  }
};

void MoveClear(FCyberlanePlate& P, const FPlateSpace& Space, TConstArrayView<FSlateRect> Occupied, float Margin, float Ramp, int32& Side) {
  FBoxes Blockers;
  Blockers.Append(Space.Hud.GetData(), Space.Hud.Num());
  Blockers.Append(Occupied.GetData(), Occupied.Num());
  const FVector2D C = CentreOf(P.Box);
  const auto Place = FCyberlanePlateLayout::ClampUnitPlate(C.X, C.Y, C.X - P.Box.Left, C.Y - P.Box.Top, P.Box.Bottom - C.Y, Space.Width, Space.Height,
                                                           Blockers, Margin);
  Move(P, Place.Offset * Ramp);
  if (FMath::Abs(Place.Offset.Y) > 1) Side = Place.Offset.Y < 0 ? -1 : 1;
}

// A plate of priority 0 (a structure, the Wrecker, a mech): above the plates near it, else below, else the nearest clear place.
void SeparateOther(FCyberlanePlate& P, const FPlateSpace& Space, const FNearPlates& Near, TConstArrayView<FSlateRect> Occupied, int32& Side) {
  const FSlateRect B = P.Box;
  const float HalfH = (B.Bottom - B.Top) / 2;
  const float Cy = (B.Top + B.Bottom) / 2;
  const int32 First = Side == 1 ? 1 : -1;
  for (int32 Direction : {First, -First}) {
    const float Y = Direction < 0 ? Near.Top - HalfH - PlateGap : Near.Bottom + HalfH + PlateGap;
    const FVector2D Delta(0, Y - Cy);
    const FSlateRect Candidate = Shifted(B, Delta);
    const float Margin = Space.StructureMargin;
    if (Candidate.Left >= Margin && Candidate.Right <= Space.Width - Margin && Candidate.Top >= Margin && Candidate.Bottom <= Space.Height - Margin &&
        FTransient::ClearOf(Candidate, Space.Hud) && FTransient::ClearOf(Candidate, Occupied)) {
      Move(P, Delta * Near.Ramp);
      Side = Direction;
      return;
    }
  }
  MoveClear(P, Space, Occupied, Space.StructureMargin, Near.Ramp, Side);
}

void MoveVertical(FCyberlanePlate& P, float Shift, float Ramp, int32& Side) {
  if (Shift != 0) {
    Move(P, FVector2D(0, Shift * Ramp));
    Side = Shift < 0 ? -1 : 1;
  }
}

// The own Operative, visited first: it shares the clearance with the nearest plate, half each, within the limit.
void SeparateOwn(FCyberlanePlate& P, const FPlateSpace& Space, const FNearPlates& Near, int32& Side) {
  const float Up = FMath::Clamp((P.Box.Bottom - Near.Closest.Top + PlateGap) / 2, 0.f, Space.Limit);
  const float Down = FMath::Clamp((Near.Closest.Bottom - P.Box.Top + PlateGap) / 2, 0.f, Space.Limit);
  const bool bUpFirst = Side < 0 || (Side == 0 && Up <= Down + OwnUpBias);
  for (float Shift : {bUpFirst ? -Up : Down, bUpFirst ? Down : -Up}) {
    if (Space.Legal(Shifted(P.Box, FVector2D(0, Shift)))) {
      MoveVertical(P, Shift, Near.Ramp, Side);
      return;
    }
  }
}

void SeparateUnit(FCyberlanePlate& P, const FPlateSpace& Space, const FNearPlates& Near, TConstArrayView<FSlateRect> Occupied,
                  TConstArrayView<FSlateRect> Protected, int32& Side) {
  FBoxes Padded;
  FShifts Candidates;
  for (const FSlateRect& Q : Occupied) {
    Padded.Emplace(Q.Left - Space.LeadX, Q.Top, Q.Right + Space.LeadX, Q.Bottom);
    for (float D : {Q.Top - P.Box.Bottom - PlateGap, Q.Bottom - P.Box.Top + PlateGap}) {
      if (FMath::Abs(D) <= Space.OperativeLimit && Space.Legal(Shifted(P.Box, FVector2D(0, D)))) Candidates.Add(D);
    }
  }
  // A shift of 0 counts as "down", as the browser's sign did.
  auto Cost = [Side](float D) {
    const int32 Direction = D < 0 ? -1 : 1;
    return FMath::Abs(D) + (Side != 0 && Direction != Side ? SideChangeCost : 0.f) + (Direction > 0 ? DownCost : 0.f);
  };
  Candidates.StableSort([&](float A, float B) { return Cost(A) < Cost(B); });
  const TConstArrayView<FSlateRect> Passes[] = {Padded, Occupied, Protected};
  for (int32 Pass = Near.bTouching ? 1 : 0; Pass < UE_ARRAY_COUNT(Passes); ++Pass) {
    for (float D : Candidates) {
      if (FTransient::ClearOf(Shifted(P.Box, FVector2D(0, D)), Passes[Pass])) {
        MoveVertical(P, D, Near.Ramp, Side);
        return;
      }
    }
  }

  if (P.Rank == FRank::Focus) {
    MoveClear(P, Space, Occupied, LeastMargin, Near.Ramp, Side);
    return;
  }
  float BestShift = 0;
  float BestArea = TNumericLimits<float>::Max();
  for (float D : {0.f, -Space.OperativeLimit, Space.OperativeLimit}) {
    const FSlateRect B = Shifted(P.Box, FVector2D(0, D));
    if (!Space.Legal(B)) continue;
    float Area = 0;
    for (const FSlateRect& Q : Occupied) {
      Area += FMath::Max(0.f, FMath::Min(B.Right, Q.Right) - FMath::Max(B.Left, Q.Left)) *
              FMath::Max(0.f, FMath::Min(B.Bottom, Q.Bottom) - FMath::Max(B.Top, Q.Top));
    }
    if (Area < BestArea) {
      BestArea = Area;
      BestShift = D;
    }
  }
  MoveVertical(P, BestShift, Near.Ramp, Side);
}

/** One plate of the separation with what it keeps between frames. */
struct FSeparating {
  FCyberlanePlate* Plate = nullptr;
  /** The order among plates of one priority: a unit's id, a structure's id above every unit's. */
  int64 Order = 0;
  /** The side it chose last frame (-1 up, +1 down, 0 none); written back. */
  int32 Side = 0;
  /** The caller's own index of the plate (the list is sorted in place). */
  int32 Slot = 0;
};

/** Step 2: "separateCombatPlates". Sorts the plates by priority descending, then by order ascending. */
void Separate(TArray<FSeparating>& Plates, const FPlateSpace& Space) {
  Plates.StableSort([](const FSeparating& A, const FSeparating& B) { return A.Plate->Rank != B.Plate->Rank ? A.Plate->Rank > B.Plate->Rank : A.Order < B.Order; });
  FBoxes Occupied, Protected;
  for (int32 Index = 0; Index < Plates.Num(); ++Index) {
    FCyberlanePlate& P = *Plates[Index].Plate;
    int32& Side = Plates[Index].Side;
    const bool bOther = P.Rank == FRank::Other;
    const bool bFirstOwn = Index == 0 && P.Rank == FRank::Own;
    if (bOther) {
      const FVector2D C = CentreOf(P.Box);
      Move(P, Space.ConstrainCentre(C, P.Box) - C);
    }
    FNearPlates Near;
    if (bFirstOwn) {
      for (int32 Next = 1; Next < Plates.Num(); ++Next) {
        const FCyberlanePlate& Q = *Plates[Next].Plate;
        if (Q.Rank == FRank::Other) break;
        Near.Consider(P.Box, Q.Box, Space);
      }
    } else {
      for (const FSlateRect& Q : Occupied) Near.Consider(P.Box, Q, Space);
    }
    if (!Near.Any())
      Side = 0;
    else if (bOther)
      SeparateOther(P, Space, Near, Occupied, Side);
    else if (bFirstOwn)
      SeparateOwn(P, Space, Near, Side);
    else
      SeparateUnit(P, Space, Near, Occupied, Protected, Side);
    if (bOther) continue;
    Occupied.Add(P.Box);
    if (P.Rank >= FRank::Focus) Protected.Add(P.Box);
  }
}

/**
 * Step 3: "PlateSmoother.apply" for one plate. Last is the plate's offset and anchor of the frame before (bHasLast
 * false for a plate first seen); both are replaced by this frame's.
 */
void Smooth(FCyberlanePlate& P, FVector2D& LastOffset, FVector2D& LastAnchor, bool bHasLast, double Dt, const FPlateSpace& Space) {
  const FVector2D Anchor = CentreOf(P.Box) - P.Offset;
  FVector2D Smoothed = P.Offset;
  if (bHasLast && Dt > 0 && FVector2D::Distance(Anchor, LastAnchor) <= JumpPixels) {
    const bool bSeparating = P.Offset.Size() > LastOffset.Size();
    const double Tau = P.Rank != FRank::Other && bSeparating ? TauSeparating : TauSettling;
    Smoothed = LastOffset + (P.Offset - LastOffset) * (1 - FMath::Exp(-Dt / Tau));
    if (FMath::Abs(Smoothed.X - P.Offset.X) < SnapPixels) Smoothed.X = P.Offset.X;
    if (FMath::Abs(Smoothed.Y - P.Offset.Y) < SnapPixels) Smoothed.Y = P.Offset.Y;
  }
  if (P.Rank == FRank::Other) Smoothed = Space.ConstrainCentre(Anchor + Smoothed, P.Box) - Anchor;
  Move(P, Smoothed - P.Offset);
  LastOffset = Smoothed;
  LastAnchor = Anchor;
}
}  // namespace PlateLayout

FCyberlanePlateLayout& FCyberlanePlateLayout::Of(const FCyberlaneUiContext& Context) {
  if (!Context.Plates) Context.Plates = MakeShared<FCyberlanePlateLayout>();
  return *Context.Plates;
}

FCyberlanePlateClamp FCyberlanePlateLayout::ClampUnitPlate(float X, float Y, float Half, float Above, float Below, float W, float H,
                                                           TConstArrayView<FSlateRect> Hud, float Margin) {
  using namespace PlateLayout;
  const float M = FMath::Max(LeastMargin, Margin);
  const float Cx = Inside(X, Half + M, W - Half - M);
  const float Cy = Inside(Y, Above + M, H - Below - M);
  FCyberlanePlateClamp Best{FVector2D(Cx - X, Cy - Y), BoxAt(Cx, Cy, Half, Above, Below)};
  if (FTransient::ClearOf(Best.Box, Hud)) return Best;

  FShifts Xs{Cx}, Ys{Cy};
  for (const FSlateRect& R : Hud) {
    Xs.Add(R.Left - Half - BoxGap);
    Xs.Add(R.Right + Half + BoxGap);
    Ys.Add(R.Top - Below - BoxGap);
    Ys.Add(R.Bottom + Above + BoxGap);
  }
  double BestDistance = TNumericLimits<double>::Max();
  for (float Px : Xs) {
    if (Px < Half + M || Px > W - Half - M) continue;
    for (float Py : Ys) {
      if (Py < Above + M || Py > H - Below - M) continue;
      const FVector2D Offset(Px - X, Py - Y);
      const double Distance = Offset.SizeSquared();
      const FSlateRect Box = BoxAt(Px, Py, Half, Above, Below);
      if (Distance < BestDistance && FTransient::ClearOf(Box, Hud)) {
        Best = {Offset, Box};
        BestDistance = Distance;
      }
    }
  }
  return Best;
}

void FCyberlanePlateLayout::Layout(const FCyberlaneUiContext& Context, TConstArrayView<FCyberlanePlateBar> Bars) {
  using namespace PlateLayout;
  const float Ws = Context.Scale.WorldScale;
  const TArray<FSlateRect> Hud = FTransient::Of(Context).FixedBounds();
  const FPlateSpace Space{static_cast<float>(Context.Viewport.X),
                          static_cast<float>(Context.Viewport.Y),
                          OwnLimit * Ws,
                          LeadXUnits * Ws,
                          LeadYUnits * Ws,
                          OperativeLimitUnits * Ws,
                          FMath::Max(LeastMargin, StructureMarginUnits * Ws),
                          Hud};
  Plates.Reset();
  ObstacleList = Hud;
  TArray<FKey, TInlineAllocator<InlineBoxes>> Keys;
  // Step 1: a plate per bar, in WorldBars' order (structures first): the obstacle list ends with the plates in it.
  for (const FCyberlanePlateBar& Bar : Bars) {
    const FVector& C = Bar.Centre;
    FVector2D P;
    if (Bar.Width <= 0 || !Context.ScreenOf(C.X, C.Y, C.Z, P)) continue;
    // Pixels per metre from the point half a bar to the side; from the other side when that one is not projected.
    FVector2D Edge = P;
    if (!Context.ScreenOf(C.X + Bar.Width / 2, C.Y, C.Z, Edge) || Edge.X == P.X) Context.ScreenOf(C.X - Bar.Width / 2, C.Y, C.Z, Edge);
    const float Ppm = FMath::Abs(Edge.X - P.X) * 2 / Bar.Width;
    if (Ppm <= 0) continue;
    const float Half = FMath::Max((Bar.Width + FrameMetres) * Ppm / 2 + 1, Bar.bOperative ? OperativeHalf * Ws : 0.f);
    const float Below = (Bar.bStructure ? BelowStructure : Bar.bOperative ? BelowOperative : BelowOther) * Ppm / 2 + 1;
    const float Above = Bar.bOperative ? FMath::Max(Below, (Bar.bMarksRow ? AboveWithMarks : AboveBare) * Ppm + AboveUnits * Ws) : Below;
    if (P.X + Half < 0 || P.X - Half > Space.Width) continue;
    const auto Place =
        ClampUnitPlate(P.X, P.Y, Half, Above, Below, Space.Width, Space.Height, Hud, Bar.bStructure ? Space.StructureMargin : LeastMargin);
    const FRank Rank = Bar.bStructure ? FRank::Other : Bar.Rank;
    const FKey Key{Bar.bStructure, Bar.Id};
    Plates.Add(Key, FCyberlanePlate{Place.Offset, Place.Box, Rank, P, Ppm});
    if (Bar.bSeparates) Keys.Add(Key);
    if (Rank == FRank::Own) {
      FVector2D Feet = P;
      Context.ScreenOf(Bar.Feet.X, Bar.Feet.Y, Bar.Feet.Z, Feet);
      ObstacleList.Emplace(Feet.X - Half, P.Y + BodyTop * Ws, Feet.X + Half, Feet.Y + Half * BodyDepth);
      ObstacleList.Append(PersonalBoxes);
    }
  }

  // Step 2: the separation, with each plate's side of the frame before.
  TArray<FSeparating> Separating;
  Separating.Reserve(Keys.Num());
  for (const FKey& Key : Keys) {
    const FMemory* Last = Remembered.Find(Key);
    Separating.Add({&Plates[Key], Key.Id + (Key.bStructure ? StructureIdBase : 0), Last ? Last->Side : 0, Separating.Num()});
  }
  Separate(Separating, Space);

  // Step 3: the smoothing. Plates not seen this frame lose their state and their side.
  for (auto& Entry : Remembered) Entry.Value.bSeen = false;
  const double Dt = Context.Frame ? FMath::Clamp(Context.Frame->delta, 0.0, LongestStep) : 0.0;
  for (const FKey& Key : Keys) {
    FCyberlanePlate& P = Plates[Key];
    const FMemory* Last = Remembered.Find(Key);
    const bool bHasLast = Last != nullptr;
    FMemory& State = Remembered.FindOrAdd(Key);
    Smooth(P, State.Offset, State.Anchor, bHasLast, Dt, Space);
    State.bSeen = true;
  }
  for (const FSeparating& Entry : Separating) Remembered[Keys[Entry.Slot]].Side = Entry.Side;
  for (auto It = Remembered.CreateIterator(); It; ++It) {
    if (!It.Value().bSeen) It.RemoveCurrent();
  }
  for (const auto& Entry : Plates) ObstacleList.Add(Entry.Value.Box);
}

const FCyberlanePlate* FCyberlanePlateLayout::PlateOf(bool bStructure, int32 Id) const {
  return Plates.Find(FKey{bStructure, Id});
}

TConstArrayView<FSlateRect> FCyberlanePlateLayout::Obstacles() const {
  return ObstacleList;
}

void FCyberlanePlateLayout::SetPersonalBoxes(TConstArrayView<FSlateRect> Boxes) {
  PersonalBoxes.Reset(Boxes.Num());
  PersonalBoxes.Append(Boxes.GetData(), Boxes.Num());
}

bool FCyberlanePlateLayout::AttachedPlate(float X, float Y, float Half, float Above, float Below, float H, float Limit, TArray<FSlateRect>& Occupied,
                                          int32 Fixed, bool bEssential, float& OutShift) {
  using namespace PlateLayout;
  FBoxes Near;
  FShifts Shifts{0.f, Above - Y, H - Below - Y};
  for (const FSlateRect& R : Occupied) {
    if (R.Left >= X + Half || R.Right <= X - Half) continue;
    Near.Add(R);
    Shifts.Add(R.Top - Below - Y - BoxGap);
    Shifts.Add(R.Bottom + Above - Y + BoxGap);
  }
  Shifts.StableSort([](float A, float B) { return FMath::Abs(A) < FMath::Abs(B); });
  const TConstArrayView<FSlateRect> Passes[] = {Near, MakeArrayView(Occupied.GetData(), FMath::Clamp(Fixed, 0, Occupied.Num()))};
  for (int32 Pass = 0; Pass < (bEssential ? 2 : 1); ++Pass) {
    for (float Shift : Shifts) {
      if (FMath::Abs(Shift) > Limit) continue;
      const FSlateRect B = BoxAt(X, Y + Shift, Half, Above, Below);
      if (B.Top >= 0 && B.Bottom <= H && FTransient::ClearOf(B, Passes[Pass])) {
        Occupied.Add(B);
        OutShift = Shift;
        return true;
      }
    }
  }
  return false;
}

#if WITH_DEV_AUTOMATION_TESTS
// The browser's cases: packages/client/test/combatReadability.test.ts and presentationContact.test.ts.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlanePlateLayoutTest, "Cyberlane.UI.PlateLayout",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlanePlateLayoutTest::RunTest(const FString&) {
  using namespace PlateLayout;
  auto Attached = [](float X, float Y, float Half, float Above, float Below, float H, float Limit, TArray<FSlateRect>& Occupied, int32 Fixed,
                     bool bEssential) -> TOptional<float> {
    float Shift = 0;
    return FCyberlanePlateLayout::AttachedPlate(X, Y, Half, Above, Below, H, Limit, Occupied, Fixed, bEssential, Shift) ? TOptional<float>(Shift)
                                                                                                                         : TOptional<float>();
  };
  auto Disjoint = [](const FSlateRect& A, const FSlateRect& B) { return B.Right <= A.Left || A.Right <= B.Left || B.Bottom <= A.Top || A.Bottom <= B.Top; };
  auto Plate = [](float Left, float Top, float Right, float Bottom, FRank Rank) {
    FCyberlanePlate P;
    P.Box = FSlateRect(Left, Top, Right, Bottom);
    P.Rank = Rank;
    return P;
  };
  auto Operative = [&](float Cx, float Cy, FRank Rank) { return Plate(Cx - 58, Cy - 36, Cx + 58, Cy + 9, Rank); };

  {  // "a crowded secondary plate yields at its anchor, and a primary can never cover Shop"
    const FSlateRect Shop(68, 3, 119, 42), Crowd(71, 44, 114, 191);
    TArray<FSlateRect> Both{Shop, Crowd};
    TestFalse(TEXT("A crowded secondary label is not shown"), Attached(92, 100, 22, 12, 6, 250, 6, Both, 1, false).IsSet());
    TestEqual(TEXT("An essential label stays at its anchor over a unit"), Attached(92, 100, 22, 12, 6, 250, 14, Both, 1, true).Get(-1.f), 0.f);
    TArray<FSlateRect> OnlyShop{Shop};
    TestFalse(TEXT("An essential label never covers the shop"), Attached(92, 20, 22, 12, 6, 250, 24, OnlyShop, 1, true).IsSet());
    TestEqual(TEXT("An essential label moves under the shop"), Attached(92, 50, 22, 12, 6, 250, 14, OnlyShop, 1, true).Get(-1.f), 6.f);
  }
  {  // "coincident plates clear the shop and the local plate in the same layout pass"
    TArray<FSlateRect> Boxes{FSlateRect(1300, 0, 1600, 62)};
    TestFalse(TEXT("No place under the shop within the limit"), Attached(1440, 41, 50, 30, 7, 900, 14, Boxes, 1, true).IsSet());
    TestEqual(TEXT("Clear of the shop it stays"), Attached(1440, 94, 50, 30, 7, 900, 14, Boxes, 1, true).Get(-1.f), 0.f);
    TestFalse(TEXT("The second label yields to the first"), Attached(1440, 94, 50, 30, 7, 900, 6, Boxes, 1, false).IsSet());
    TestEqual(TEXT("One label joined the boxes"), Boxes.Num(), 2);
  }
  {  // "unit plates keep their anchor in crowds and move together at the viewport and Shop"
    const TArray<FSlateRect> Hud{FSlateRect(1290, 0, 1600, 64)};
    TestEqual(TEXT("A free plate keeps its anchor"), FCyberlanePlateLayout::ClampUnitPlate(300, 250, 50, 24, 8, 1600, 900, Hud).Offset.Y, 0.0);
    const FCyberlanePlateClamp Corner = FCyberlanePlateLayout::ClampUnitPlate(1599, 30, 50, 24, 8, 1600, 900, Hud);
    TestTrue(TEXT("A plate at the corner stays in the viewport"), Corner.Box.Right <= 1600);
    TestTrue(TEXT("A plate at the corner clears the shop"), Corner.Box.Top > 64);
  }
  {  // "own and target plates share a bounded clearance before the Node is placed" (no lead: the defaults)
    FCyberlanePlate Local = Plate(600, 100, 700, 137, FRank::Own), Target = Plate(635, 100, 735, 137, FRank::Focus),
                    Node = Plate(630, 100, 730, 137, FRank::Other);
    TArray<FSeparating> List{{&Node, 3, 0}, {&Target, 2, 0}, {&Local, 1, 0}};
    Separate(List, FPlateSpace{800, 450, 24, 0, 0, 24, 2, {}});
    TestTrue(TEXT("Own and target are apart"), Local.Box.Bottom < Target.Box.Top || Target.Box.Bottom < Local.Box.Top);
    TestTrue(TEXT("Both moved within the limit"), FMath::Abs(Local.Offset.Y) <= 24 && FMath::Abs(Target.Offset.Y) <= 24);
    TestTrue(TEXT("The Node clears the own plate"), Disjoint(Local.Box, Node.Box));
    TestTrue(TEXT("The Node clears the target's plate"), Disjoint(Target.Box, Node.Box));
  }
  {  // "live 3v3 plates separate before overlap and Node bars clamp inside viewport margins without jumping"
    const FPlateSpace Space{1920, 1080, 24, 20, 15, 78, 14, {}};
    FCyberlanePlate Local = Operative(500, 300, FRank::Own), Ally = Operative(465, 315, FRank::Operative), Foe = Operative(625, 300, FRank::Operative);
    TArray<FSeparating> List{{&Local, 1, 0}, {&Ally, 2, 0}, {&Foe, 3, 0}};
    Separate(List, Space);
    TestTrue(TEXT("An approaching Operative separates before its box touches"), Foe.Offset.Y != 0);

    FCyberlanePlate Local2 = Operative(500, 300, FRank::Own), Ally2 = Operative(470, 312, FRank::Operative), Foe2 = Operative(545, 300, FRank::Operative);
    TArray<FSeparating> Scrum{{&Local2, 1, 0}, {&Ally2, 2, 0}, {&Foe2, 3, 0}};
    Separate(Scrum, Space);
    TestTrue(TEXT("In a scrum the enemy's plate clears the own bar"), Local2.Box.Bottom <= Foe2.Box.Top || Foe2.Box.Bottom <= Local2.Box.Top);

    const FPlateSpace NodeSpace{1920, 1080, 24, 20, 15, 60, 14, {}};
    FVector2D NodeOffset = FVector2D::ZeroVector, NodeAnchor = FVector2D::ZeroVector, TankOffset = FVector2D::ZeroVector, TankAnchor = FVector2D::ZeroVector;
    int32 NodeSide = 0, TankSide = 0;
    float LastTop = 0;
    for (int32 Step = 0; Step < 30; ++Step) {
      FCyberlanePlate Tank = Operative(1840, 170 + Step * 2, FRank::Operative), NodePlate = Plate(1850, 175, 1960, 195, FRank::Other);
      TArray<FSeparating> Pair{{&Tank, 10, TankSide}, {&NodePlate, StructureIdBase + 1, NodeSide}};
      Separate(Pair, NodeSpace);
      TankSide = Pair[0].Side;
      NodeSide = Pair[1].Side;
      Smooth(Tank, TankOffset, TankAnchor, Step > 0, 1.0 / 60, NodeSpace);
      Smooth(NodePlate, NodeOffset, NodeAnchor, Step > 0, 1.0 / 60, NodeSpace);
      TestTrue(TEXT("The Node's bar stays inside the right margin"), NodePlate.Box.Right <= 1920 - 14 + 1e-3f);
      if (Step > 0) TestTrue(TEXT("The Node's bar does not jump"), FMath::Abs(NodePlate.Box.Top - LastTop) < 12);
      LastTop = NodePlate.Box.Top;
    }
  }
  {  // The whole Layout through a context: plates, obstacles, smoothing over frames, forgetting.
    FCyberlaneUiContext Context;
    cl::view::Frame Frame;
    Frame.delta = 0.025;
    Context.Frame = &Frame;
    Context.Scale.WorldScale = 1;
    Context.Hooks.ScreenOf = [](double X, double Height, double Y, FVector2D& Screen) {
      Screen = FVector2D(X, Y - Height);
      return true;
    };
    FCyberlanePlateBar Own;
    Own.Id = 1;
    Own.Rank = FRank::Own;
    Own.bOperative = Own.bSeparates = true;
    Own.Centre = FVector(140, 2, 140);
    Own.Feet = FVector(140, 0, 140);
    FCyberlanePlateBar Focus = Own;
    Focus.Id = 2;
    Focus.Rank = FRank::Focus;
    TArray<FCyberlanePlateBar> Bars{Focus, Own};
    const TArray<FSlateRect> Personal{FSlateRect(16, 16, 32, 32)};
    FCyberlanePlateLayout& Layout = FCyberlanePlateLayout::Of(Context);
    Layout.SetPersonalBoxes(Personal);
    Layout.Layout(Context, Bars);
    const FCyberlanePlate* First = Layout.PlateOf(false, Own.Id);
    const FCyberlanePlate* Target = Layout.PlateOf(false, Focus.Id);
    if (!TestNotNull(TEXT("Own plate is projected"), First) || !TestNotNull(TEXT("Focus plate is projected"), Target)) return false;
    const double Raised = First->Offset.Y;
    TestTrue(TEXT("Own plate leads upward on a tie"), Raised < 0);
    TestTrue(TEXT("Focus yields enough space"), Target->Box.Top >= First->Box.Bottom + PlateGap);
    TestEqual(TEXT("Body, personal numbers and both plates are obstacles"), Layout.Obstacles().Num(), Personal.Num() + 3);

    Bars.RemoveAt(0);
    Layout.Layout(Context, Bars);
    const double Relaxed = Layout.PlateOf(false, Own.Id)->Offset.Y;
    TestTrue(TEXT("The remaining plate relaxes gradually"), Raised < Relaxed && Relaxed < 0);
    Bars[0].Centre.X += 2 * 140;
    Layout.Layout(Context, Bars);
    TestEqual(TEXT("An anchor jump takes the new offset immediately"), Layout.PlateOf(false, Own.Id)->Offset.Y, 0.0);
    Layout.Layout(Context, {});
    TestNull(TEXT("An absent plate disappears"), Layout.PlateOf(false, Own.Id));
    TestEqual(TEXT("An empty frame releases plate obstacles"), Layout.Obstacles().Num(), 0);
  }
  return true;
}
#endif
