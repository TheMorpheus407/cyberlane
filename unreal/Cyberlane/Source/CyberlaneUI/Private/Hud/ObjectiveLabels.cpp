// The labels over pickups, the Relay and the empty Wrecker pit. Design: docs/unreal/modules/ui/hud.md, section
// ObjectiveLabels.cpp. Browser reference: game/objectiveLayer.ts:24-35, 156-283, 450-538, game/game.ts (updateObjectives).
// The words are composed here from the view's numbers, as the browser's drawing layer composed them: the Relay's from
// its public state (Objective::up, opensAt, lockedUntil, owner, the capture while seen), a pickup's from its buff and
// the two times the view gives (Entity::buffLasts, expiresAt). Countdowns run on the frame's clock (Frame::now).
// The pit's label (the Wrecker away) is not drawn yet.
#include "HudElement.h"
#include "PlateLayout.h"
#include "TransientLayout.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace ObjectiveLabels {

using namespace CyberlaneHudPaint;

// objectiveLayer.ts:160-175, in units of ws unless said.
constexpr float PickupSize = 11.f, ObjectiveSize = 13.f;
constexpr float LineHeight = 1.1f;
constexpr float Tracking = 0.1f, PartTracking = 0.04f;
constexpr float PadTop = 3.f, PadRight = 8.f, PadBottom = 3.f, PadLeft = 6.f;
constexpr float LeftEdge = 3.f;
constexpr float IconSide = 13.f;
constexpr float PartGap = 4.f;       // px
constexpr float Cut = 6.f;           // px, does not scale
constexpr float SubSize = 0.88f, SubOpacity = 0.8f;
constexpr float TagSize = 0.8f, TagPadX = 4.f, TagPadY = 1.f, TagGround = 0.18f;
constexpr float DroppedDash = 3.f;   // px
/** Metres over the ground of a label's bottom centre. */
constexpr float PickupHeight = 1.72f, RelayHeight = 6.4f;
/** A pickup's "<n>s" shows from this many seconds down. */
constexpr double ExpiryFrom = 15.0;
/** A pickup's cached seconds before its time and sub are worded (never a value they take). */
constexpr int32 NotWorded = TNumericLimits<int32>::Min();
// The label's plate against the frame's obstacles (game.ts: attachedPlate(p.x, p.y, 85, 32, 5, h, 16, ...)).
constexpr float PlateHalf = 85.f, PlateAbove = 32.f, PlateBelow = 5.f, PlateLimit = 16.f;
/** The label's ground and the buffs' colours have no token of the style (hud.md and tokens.md give them as values). */
const FLinearColor Ground = FCyberlaneUiStyle::Hex(TEXT("#0b1020"));
const FLinearColor Bite = FCyberlaneUiStyle::Hex(TEXT("#ff7340"));
const FLinearColor Escort = FCyberlaneUiStyle::Hex(TEXT("#4beaff"));
const FLinearColor Overclock = FCyberlaneUiStyle::Hex(TEXT("#6eabff"));
/** Among the world marks (layer 0 to 9): over the name tags, under the numbers. */
constexpr int32 Layer = 3;

/** The lines of the Relay's label (objectiveLayer.ts, update, "The Relay"). */
enum class ERelayLine : uint8 { Closed, Opens, Capturing, EnemyCapturing, Locked, Open, Yours, Enemy };

/** What the Relay's label says: its line and the number in it. */
struct FRelayLine {
  ERelayLine Line = ERelayLine::Closed;
  /** Opens and Locked: the whole seconds left, rounded up; the captures: the progress in whole percent. */
  int32 Number = 0;
  bool operator==(const FRelayLine& Other) const { return Line == Other.Line && Number == Other.Number; }
};

/** The words of a label line: its name, its time and its sub, each empty when the line has none. */
struct FRelayWords {
  const char* Name = "";
  FString Time, Sub;
};

FString MinutesSeconds(int32 Seconds) {
  return FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60);
}

/** objectives.ts clockOf: whole seconds left, rounded up, never negative. */
int32 SecondsLeft(double Left) {
  return FMath::Max(0, FMath::CeilToInt32(Left));
}

/**
 * The line of the Relay's label at the frame's clock `Now`, as objectiveLayer.ts chooses it: before its start when it
 * opens ("closed" when that is not known), a capture the team sees with its progress, the lock after a capture with
 * its time left, else who holds it.
 */
FRelayLine RelayLine(const cl::view::Objective& Relay, double Now) {
  if (!Relay.up) return Relay.opensAt > 0 ? FRelayLine{ERelayLine::Opens, SecondsLeft(Relay.opensAt - Now)} : FRelayLine{ERelayLine::Closed, 0};
  const auto Own = [](cl::view::Relation Side) { return Side == cl::view::Relation::Ally || Side == cl::view::Relation::Self; };
  if (Relay.capturing) {
    // Math.round of the percent: halves go up.
    return {Own(Relay.capturingRelation) ? ERelayLine::Capturing : ERelayLine::EnemyCapturing, FMath::FloorToInt32(Relay.captureProgress * 100.f + 0.5f)};
  }
  if (Relay.lockedUntil > Now) return {ERelayLine::Locked, SecondsLeft(Relay.lockedUntil - Now)};
  return {!Relay.owned ? ERelayLine::Open : Own(Relay.ownerRelation) ? ERelayLine::Yours : ERelayLine::Enemy, 0};
}

FRelayWords RelayWords(const FRelayLine& Line) {
  FRelayWords Words;
  Words.Name = Line.Line == ERelayLine::Capturing ? "CAPTURING" : Line.Line == ERelayLine::EnemyCapturing ? "ENEMY CAPTURING" : "RELAY";
  switch (Line.Line) {
    case ERelayLine::Closed: Words.Sub = TEXT("closed"); break;
    case ERelayLine::Opens: Words.Sub = TEXT("opens ") + MinutesSeconds(Line.Number); break;
    case ERelayLine::Capturing:
    case ERelayLine::EnemyCapturing: Words.Time = FString::Printf(TEXT("%d%%"), Line.Number); break;
    case ERelayLine::Locked: Words.Time = TEXT("locked ") + MinutesSeconds(Line.Number); break;
    case ERelayLine::Open: Words.Sub = TEXT("open"); break;
    case ERelayLine::Yours: Words.Sub = TEXT("yours"); break;
    case ERelayLine::Enemy: Words.Sub = TEXT("enemy"); break;
  }
  return Words;
}

struct FLabel {
  FCyberlaneHudText Name, Tag;
  /** The time and the sub, worded when what they say changes: a pickup's whole seconds, the Relay's line. */
  FString Time, Sub;
  int32 TimeSeconds = NotWorded, ExpirySeconds = NotWorded;
  FRelayLine Relay;
  bool bRelayWorded = false;
  CyberlaneIcon::FGlyph Glyph;
  FLinearColor Colour = FLinearColor::White;
  /** The label's bottom centre on the viewport, on whole pixels. */
  FVector2D Bottom = FVector2D::ZeroVector;
  float Size = PickupSize;
  bool bPickup = false;
  bool bDropped = false;
  bool bShown = false;
};

class SElement final : public SCyberlaneHudElement {
public:
  /** The labels of the last Take, shown or not (for the tests). */
  TConstArrayView<FLabel> Taken() const { return MakeArrayView(Labels.GetData(), ShownCount); }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    TakeViewport(InContext);
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const float H = static_cast<float>(InContext.Viewport.Y);
    const TArray<FSlateRect> Fixed = FCyberlaneTransientLayout::Of(InContext).FixedBounds();
    const TConstArrayView<FSlateRect> Plates = FCyberlanePlateLayout::Of(InContext).Obstacles();
    Occupied.Reset();
    Occupied.Append(Plates.GetData(), Plates.Num());
    int32 Count = 0;
    auto Next = [&]() -> FLabel& {
      if (Labels.Num() <= Count) Labels.AddDefaulted();
      return Labels[Count++];
    };
    auto Place = [&](FLabel& Label, const cl::view::Vec2& Pos, float Height) {
      FVector2D P;
      float Shift = 0.f;
      Label.bShown = InContext.ScreenOf(Pos.x, Height, Pos.y, P);
      if (!Label.bShown) return;
      P = FVector2D(FMath::RoundToDouble(P.X), FMath::RoundToDouble(P.Y));
      // Without a free place near its anchor the label is not shown this frame.
      Label.bShown = FCyberlanePlateLayout::AttachedPlate(P.X, P.Y, PlateHalf, PlateAbove, PlateBelow, H, PlateLimit, Occupied, Fixed.Num(), false, Shift);
      Label.Bottom = P + FVector2D(0.0, Shift);
    };

    for (const cl::view::Objective& Objective : Frame.objectives) {
      if (Objective.type != cl::view::ObjectiveType::Relay) continue;
      FLabel& Label = Next();
      Label.bPickup = Label.bDropped = false;
      Label.Size = ObjectiveSize;
      Label.Glyph = {};
      Label.Tag.Set(cl::view::Text());
      Label.TimeSeconds = Label.ExpirySeconds = NotWorded;
      // Worded again when the line or its number changes (a countdown: once a second).
      const FRelayLine Line = RelayLine(Objective, Frame.now);
      if (!Label.bRelayWorded || !(Line == Label.Relay)) {
        FRelayWords Words = RelayWords(Line);
        Label.Name.Set(Words.Name);
        Label.Time = MoveTemp(Words.Time);
        Label.Sub = MoveTemp(Words.Sub);
        Label.Relay = Line;
        Label.bRelayWorded = true;
      }
      Label.Colour = Objective.capturing ? RelationColour(InContext, Objective.capturingRelation, Frame.self.team, Style.NeutralHologram)
                     : Objective.owned   ? Style.TeamColour(Objective.owner)
                                         : Style.NeutralHologram;
      Place(Label, Objective.pos, RelayHeight);
    }
    for (const cl::view::Entity& Entity : Frame.entities) {
      if (Entity.kind != cl::view::EntityKind::Pickup || Entity.buffs.empty()) continue;
      const cl::view::CampBuff& Buff = Entity.buffs[0];
      FLabel& Label = Next();
      Label.bPickup = true;
      Label.bDropped = Entity.dropped;
      Label.bRelayWorded = false;
      Label.Size = PickupSize;
      if (Label.Name.Set(Buff.name)) Label.Glyph = CyberlaneIcon::Find(ECyberlaneIconFamily::Buff, Buff.id);
      // "DROPPED" stands in the browser's drawing code (objectiveLayer.ts), not in a model.
      Label.Tag.Set(Entity.dropped ? cl::view::Text("DROPPED") : cl::view::Text());
      Label.Colour = Buff.id == "BITE" ? Bite : Buff.id == "ESCORT" ? Escort : Buff.id == "OVERCLOCK" ? Overclock : Style.NeutralHologram;
      // "m:ss" and "<n>s" count whole seconds rounded up.
      const int32 Lasts = FMath::CeilToInt32(Entity.buffLasts);
      if (Lasts != Label.TimeSeconds) {
        Label.TimeSeconds = Lasts;
        Label.Time = Lasts > 0 ? MinutesSeconds(Lasts) : FString();
      }
      const double Left = Entity.expiresAt > 0 ? Entity.expiresAt - Frame.now : 0.0;
      const int32 Expires = Left > 0 && Left <= ExpiryFrom ? FMath::CeilToInt32(Left) : -1;
      if (Expires != Label.ExpirySeconds) {
        Label.ExpirySeconds = Expires;
        Label.Sub = Expires > 0 ? FString::Printf(TEXT("%ds"), Expires) : FString();
      }
      Place(Label, Entity.pos, PickupHeight);
    }
    ShownCount = Count;
  }

private:
  virtual void Draw(const FSurface& Canvas) const override {
    const FCyberlaneUiStyle& Style = Canvas.Style();
    const float Ws = Canvas.Scale().WorldScale;
    const float Hair = Canvas.Hair();
    const FSurface Above{Canvas.Out, Canvas.Layer + 1, Canvas.Geometry, Canvas.Context, Canvas.Opacity};
    const FSurface Top{Canvas.Out, Canvas.Layer + 2, Canvas.Geometry, Canvas.Context, Canvas.Opacity};
    FMesh Grounds(Canvas), Tags(Above);
    for (int32 Index = 0; Index < ShownCount; ++Index) {
      const FLabel& Label = Labels[Index];
      if (!Label.bShown) continue;
      const float Size = Label.Size * Ws;
      const FInk NameInk(Style.Text(Size, 700, Tracking), Label.Colour);
      const FInk TimeInk(Style.Text(Size, 700, PartTracking), Style.CInk);
      const FInk SubInk(Style.Text(Size * SubSize, 600, PartTracking), Style.CInk.CopyWithNewOpacity(SubOpacity));
      const FInk TagInk(Style.Text(Size * TagSize, 700, PartTracking), Style.CInk);
      // The parts in order, each absent when empty: icon, name, time, sub, tag.
      const float Widths[] = {Label.Glyph.Index != INDEX_NONE || Label.Glyph.Initial ? IconSide * Ws : 0.f,
                              static_cast<float>(Measure(NameInk.Font, *Label.Name, Canvas.PixelScale()).X),
                              static_cast<float>(Measure(TimeInk.Font, Label.Time, Canvas.PixelScale()).X),
                              static_cast<float>(Measure(SubInk.Font, Label.Sub, Canvas.PixelScale()).X),
                              Label.Tag.IsEmpty() ? 0.f : static_cast<float>(Measure(TagInk.Font, *Label.Tag, Canvas.PixelScale()).X) + TagPadX * 2.f};
      float Content = 0.f;
      for (float Width : Widths) Content += Width > 0.f ? Width + (Content > 0.f ? PartGap : 0.f) : 0.f;
      const float Width = (LeftEdge + PadLeft + PadRight) * Ws + Hair + Content;
      const float Height = Size * LineHeight + (PadTop + PadBottom) * Ws + Hair * 2.f;
      const FSlateRect Rect(Label.Bottom.X - Width * 0.5f, Label.Bottom.Y - Height, Label.Bottom.X + Width * 0.5f, Label.Bottom.Y);
      auto Shape = [&](const FSlateRect& In, float Corner, const FLinearColor& Colour) {
        const FVector2D Points[] = {{In.Left, In.Top}, {In.Right - Corner, In.Top}, {In.Right, In.Top + Corner}, {In.Right, In.Bottom}, {In.Left, In.Bottom}};
        Grounds.Convex(Points, Colour);
      };
      if (Label.bDropped) {
        // A dropped pickup: the ground alone, with a dashed border over it.
        Shape(Rect, Cut, Ground);
        DashedBorder(Above, Rect, Label.Colour, DroppedDash);
      } else {
        Shape(Rect, Cut, Label.Colour);
        Shape(Rect.InsetBy(FMargin(0.f, Hair, Hair, Hair)), Cut - Hair * 0.5f, Ground);
      }
      Grounds.Quad(FSlateRect(Rect.Left, Rect.Top, Rect.Left + LeftEdge * Ws, Rect.Bottom), Label.Colour);
      const float Middle = (Rect.Top + Rect.Bottom) * 0.5f;
      float X = Rect.Left + (LeftEdge + PadLeft) * Ws;
      auto Advance = [&](float PartWidth) { X += PartWidth + PartGap; };
      if (Widths[0] > 0.f) {
        Icon(Above, FSlateRect(X, Middle - Widths[0] * 0.5f, X + Widths[0], Middle + Widths[0] * 0.5f), Label.Glyph, Label.Colour);
        Advance(Widths[0]);
      }
      if (Widths[1] > 0.f) {
        Text(Above, FVector2D(X, Middle), *Label.Name, NameInk, EAlign::Start, EAlign::Centre);
        Advance(Widths[1]);
      }
      if (Widths[2] > 0.f) {
        Text(Above, FVector2D(X, Middle), Label.Time, TimeInk, EAlign::Start, EAlign::Centre);
        Advance(Widths[2]);
      }
      if (Widths[3] > 0.f) {
        Text(Above, FVector2D(X, Middle), Label.Sub, SubInk, EAlign::Start, EAlign::Centre);
        Advance(Widths[3]);
      }
      if (Widths[4] > 0.f) {
        const float Half = Size * TagSize * 0.5f + TagPadY;
        Tags.Quad(FSlateRect(X, Middle - Half, X + Widths[4], Middle + Half), Style.NeutralHologram.CopyWithNewOpacity(TagGround));
        Text(Top, FVector2D(X + TagPadX, Middle), *Label.Tag, TagInk, EAlign::Start, EAlign::Centre);
      }
    }
    Grounds.Draw();
    Tags.Draw();
    Canvas.Layer += 2;
  }

  TArray<FLabel> Labels;
  int32 ShownCount = 0;
  /** The frame's obstacle list with the labels placed so far; kept for its storage. */
  TArray<FSlateRect> Occupied;
};

}  // namespace ObjectiveLabels

CYBERLANE_REGISTER(Screen, ObjectiveLabels) {
  Registry.Add(TEXT("ObjectiveLabels"), CyberlaneHud::Entry<ObjectiveLabels::SElement>(ObjectiveLabels::Layer, &CyberlaneHud::InMatch));
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneObjectiveLabelsTest, "Cyberlane.UI.ObjectiveLabels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlaneObjectiveLabelsTest::RunTest(const FString&) {
  using namespace ObjectiveLabels;
  using cl::view::Relation;
  // The browser's words for each state of the Relay (objectiveLayer.ts update, "The Relay"; clockOf rounds up).
  auto Says = [this](const TCHAR* What, const cl::view::Objective& Relay, double Now, const TCHAR* Name, const TCHAR* Time, const TCHAR* Sub) {
    const FRelayWords Words = RelayWords(RelayLine(Relay, Now));
    TestEqual(FString::Printf(TEXT("%s: name"), What), FString(UTF8_TO_TCHAR(Words.Name)), FString(Name));
    TestEqual(FString::Printf(TEXT("%s: time"), What), Words.Time, FString(Time));
    TestEqual(FString::Printf(TEXT("%s: sub"), What), Words.Sub, FString(Sub));
  };
  cl::view::Objective Relay;
  Relay.type = cl::view::ObjectiveType::Relay;
  Relay.opensAt = 120.0;
  Says(TEXT("before its start"), Relay, 55.2, TEXT("RELAY"), TEXT(""), TEXT("opens 1:05"));
  Says(TEXT("a whole second before its start"), Relay, 119.0, TEXT("RELAY"), TEXT(""), TEXT("opens 0:01"));
  Says(TEXT("the frame's clock past the start, the view not yet"), Relay, 120.4, TEXT("RELAY"), TEXT(""), TEXT("opens 0:00"));
  Relay.opensAt = 0.0;
  Says(TEXT("closed without a start time"), Relay, 55.2, TEXT("RELAY"), TEXT(""), TEXT("closed"));
  Relay.up = true;
  Says(TEXT("up, nobody holds it"), Relay, 121.0, TEXT("RELAY"), TEXT(""), TEXT("open"));
  Relay.capturing = true;
  Relay.capturingRelation = Relation::Ally;
  Relay.captureProgress = 0.405f;
  Says(TEXT("the own team captures"), Relay, 124.0, TEXT("CAPTURING"), TEXT("41%"), TEXT(""));
  Relay.capturingRelation = Relation::Enemy;
  Relay.captureProgress = 0.f;
  Says(TEXT("the enemy captures"), Relay, 124.0, TEXT("ENEMY CAPTURING"), TEXT("0%"), TEXT(""));
  Relay.capturing = false;
  Relay.owned = true;
  Relay.owner = cl::view::Team::A;
  Relay.ownerRelation = Relation::Ally;
  Relay.lockedUntil = 218.0;
  Says(TEXT("held and locked"), Relay, 128.0, TEXT("RELAY"), TEXT("locked 1:30"), TEXT(""));
  Says(TEXT("the lock's last part of a second"), Relay, 217.75, TEXT("RELAY"), TEXT("locked 0:01"), TEXT(""));
  Says(TEXT("the lock over"), Relay, 218.0, TEXT("RELAY"), TEXT(""), TEXT("yours"));
  Relay.ownerRelation = Relation::Enemy;
  Relay.owner = cl::view::Team::B;
  Says(TEXT("the enemy holds it"), Relay, 230.0, TEXT("RELAY"), TEXT(""), TEXT("enemy"));

  // The element: the Relay's label first, over its mast, its countdown worded again each second; a pickup after it.
  cl::view::Frame Frame;
  Frame.screen = cl::view::Screen::Match;
  Frame.self.team = cl::view::Team::A;
  cl::view::Objective Objectives[2];
  Objectives[0].type = cl::view::ObjectiveType::Relay;
  Objectives[0].pos = {120.f, 47.f};
  Objectives[0].opensAt = 120.0;
  Objectives[1].type = cl::view::ObjectiveType::Wrecker;
  Objectives[1].pos = {60.f, 100.f};
  Frame.objectives = cl::view::List<cl::view::Objective>(Objectives, 2);
  Frame.now = 100.2;
  FCyberlaneUiContext Context = FCyberlaneUiContext::ForPicture(Frame, FVector2D(1920.0, 1280.0));
  double AskedHeight = 0.0;
  Context.Hooks.ScreenOf = [&AskedHeight](double MapX, double Height, double MapY, FVector2D& Out) {
    AskedHeight = Height;
    Out = FVector2D(960.0 + (MapX - 120.0) * 10.0, 640.0 + (MapY - 47.0) * 10.0 - Height * 20.0);
    return true;
  };
  const TSharedRef<SElement> Element = SNew(SElement, Context);
  Element->Take(Context);
  if (!TestEqual(TEXT("one label: the Relay's (the pit's is not drawn)"), Element->Taken().Num(), 1)) return false;
  const FLabel& Label = Element->Taken()[0];
  TestTrue(TEXT("the Relay's label is shown"), Label.bShown);
  TestEqual(TEXT("over the mast"), AskedHeight, static_cast<double>(RelayHeight));
  TestEqual(TEXT("its name"), *Label.Name, FString(TEXT("RELAY")));
  TestEqual(TEXT("19.8 s before the start"), Label.Sub, FString(TEXT("opens 0:20")));
  TestTrue(TEXT("no time while closed"), Label.Time.IsEmpty());
  Frame.now = 101.1;
  Element->Take(Context);
  TestEqual(TEXT("a second later"), Element->Taken()[0].Sub, FString(TEXT("opens 0:19")));

  // A lock after a capture, then a pickup takes the second place and none of the Relay's words.
  Objectives[0].up = true;
  Objectives[0].opensAt = 0.0;
  Objectives[0].owned = true;
  Objectives[0].owner = cl::view::Team::B;
  Objectives[0].ownerRelation = Relation::Enemy;
  Objectives[0].lockedUntil = 300.0;
  cl::view::CampBuff Buffs[1];
  Buffs[0].id = "BITE";
  Buffs[0].name = "BISS";  // another word: the colour goes by the id
  cl::view::Entity Pickup;
  Pickup.kind = cl::view::EntityKind::Pickup;
  Pickup.pos = {121.f, 48.f};
  Pickup.buffs = cl::view::List<cl::view::CampBuff>(Buffs, 1);
  Pickup.buffLasts = 64.2;
  Frame.entities = cl::view::List<cl::view::Entity>(&Pickup, 1);
  Frame.now = 211.5;
  Element->Take(Context);
  if (!TestEqual(TEXT("the Relay and the pickup"), Element->Taken().Num(), 2)) return false;
  TestEqual(TEXT("locked for 88.5 s"), Element->Taken()[0].Time, FString(TEXT("locked 1:29")));
  TestTrue(TEXT("no sub while locked"), Element->Taken()[0].Sub.IsEmpty());
  TestEqual(TEXT("the pickup's buff"), *Element->Taken()[1].Name, FString(TEXT("BISS")));
  TestEqual(TEXT("the pickup's colour"), Element->Taken()[1].Colour, Bite);
  TestEqual(TEXT("the pickup's time"), Element->Taken()[1].Time, FString(TEXT("1:05")));
  TestTrue(TEXT("the pickup has no sub before its last 15 s"), Element->Taken()[1].Sub.IsEmpty());
  return true;
}
#endif
