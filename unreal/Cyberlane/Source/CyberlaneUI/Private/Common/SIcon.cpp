// The interface's vector icons, drawn as geometry: every glyph of the three tables is flattened and tessellated
// once, at the first use, into one shared mesh in the sheet's 12-unit box; painting copies a glyph's vertices
// through the box's transform. Design: docs/unreal/modules/ui/tokens.md, section SIcon.
// Browser reference: game/hud/icons.ts:1-34, game/statusMarks.ts:40-227, 369-386 (the path data is theirs, verbatim).
#include "SIcon.h"

#include "CyberlaneUILog.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "UiBrushes.h"

namespace CyberlaneIcon {
namespace {
constexpr float ViewBox = 12.f;
constexpr float LineStroke = 1.15f;
/** One full turn of a spinning glyph, in seconds (`statusMarks.ts`: the stun's 1.1 s, linear, endless). */
constexpr double SpinPeriod = 1.1;
/** The initial of an unknown status or buff, as a share of the box's side. */
constexpr float InitialSize = 0.75f;
constexpr int32 InitialWeight = 700;

/** How a part is drawn: Width 0 fills it; otherwise a stroke of that width, dashed when Dash > 0. */
struct FInk {
  float Width;
  float Dash;
  float Gap;
  bool bButtCaps;
};

enum class EShape : uint8 { None, Path, Circle, Box };

/** One SVG element of a glyph. Path: Data. Circle: centre (X, Y), Radius. Box: X, Y, W, H, corner Radius, turned by Degrees about the pivot. */
struct FPart {
  EShape Shape = EShape::None;
  FInk Ink = {};
  const char* Data = nullptr;
  float X = 0.f, Y = 0.f, W = 0.f, H = 0.f, Radius = 0.f, Degrees = 0.f, PivotX = 0.f, PivotY = 0.f;
};

constexpr FPart Path(const char* Data, FInk Ink) {
  return {EShape::Path, Ink, Data};
}
constexpr FPart Circle(float X, float Y, float Radius, FInk Ink) {
  return {EShape::Circle, Ink, nullptr, X, Y, 0.f, 0.f, Radius};
}
constexpr FPart Box(float X, float Y, float W, float H, float Radius, float Degrees, float PivotX, float PivotY, FInk Ink) {
  return {EShape::Box, Ink, nullptr, X, Y, W, H, Radius, Degrees, PivotX, PivotY};
}

constexpr int32 MostParts = 4;
struct FSpec {
  const TCHAR* Name;
  FPart Parts[MostParts];
};

// The three tables are the browser's, row for row (written out of icons.ts and statusMarks.ts by a script and
// compared with the sheet's path strings). Ink: {stroke width or 0 for a fill, dash, gap, butt caps}.
constexpr FSpec Lines[] = {
    {TEXT("damage"), {Path("m2 10 6-6m-3 7-3 1 1-3m3-3 5-5 0 3-3 3", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("speed"), {Path("M1 8h4m-3 2h4m1-8-4 5h4l-1 4 5-6H7z", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("range"), {Path("M4 1H1v3m7-3h3v3m0 4v3H8m-4 0H1V8m5-4v4M4 6h4", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("move"), {Path("m1 3 3 3-3 3m4-6 3 3-3 3m4-6 3 3-3 3", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("plating"), {Path("m6 1 4.5 2v3c0 2.2-2 3.8-4.5 5C3.5 9.8 1.5 8.2 1.5 6V3zM4 5h4M4 7h4", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("firewall"), {Path("M1.5 2.5h9v7h-9zm0 3.5h9M4 2.5V6m4 0v3.5", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("shop"), {Path("M2 4h8l1 7H1zm2 0V3a2 2 0 0 1 4 0v1", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("menu"), {Path("M1.5 3h9m-9 3h9m-9 3h9", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("map"), {Path("M6 1v3m0 4v3M1 6h3m4 0h3M3 3h6v6H3z", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("node"), {Path("m2 10 2-2V5l2-3 2 3v3l2 2z", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("gate"), {Path("M1.5 10V3h9v7m-6 0V5.5h3V10", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("core"), {Path("m6 1 4 3v4l-4 3-4-3V4zm0 2.5 2 2.5-2 2.5L4 6z", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("lock"), {Path("M3 5h6v5H3zm1 0V3.5a2 2 0 0 1 4 0V5", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("flag"), {Path("M2 11V1m0 1h8L8 5l2 3H2", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("script"), {Path("m4 3-3 3 3 3m4-6 3 3-3 3m-1-8L5 11", {LineStroke, 0.f, 0.f, false})}},
    {TEXT("close"), {Path("m3 3 6 6m0-6-6 6", {LineStroke, 0.f, 0.f, false})}},
};

constexpr FSpec Statuses[] = {
    {TEXT("slow"), {Path("M3 2.5 6 5.2 9 2.5M3 6.8 6 9.5 9 6.8", {1.5f, 0.f, 0.f, false})}},
    {TEXT("haste"), {Path("M2.5 3 5.5 6 2.5 9M6.5 3 9.5 6 6.5 9", {1.5f, 0.f, 0.f, false})}},
    {TEXT("stun"), {Path("M6 0.8 7.2 4.8 11.2 6 7.2 7.2 6 11.2 4.8 7.2 0.8 6 4.8 4.8Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("root"), {Box(1.2f, 4.2f, 6.f, 3.6f, 1.8f, -35.f, 4.2f, 6.f, {1.5f, 0.f, 0.f, false}), Box(4.8f, 4.2f, 6.f, 3.6f, 1.8f, -35.f, 7.8f, 6.f, {1.5f, 0.f, 0.f, false})}},
    {TEXT("airborne"), {Path("M6 8.2V1.8M3.2 4.5 6 1.8 8.8 4.5", {1.5f, 0.f, 0.f, false}), Path("M2.5 10.6H9.5", {1.5f, 1.6f, 1.2f, false})}},
    {TEXT("silence"), {Circle(6.f, 6.f, 4.2f, {1.5f, 0.f, 0.f, false}), Path("M3.1 8.9 8.9 3.1", {1.5f, 0.f, 0.f, false})}},
    {TEXT("vulnerable"), {Path("M6 1.3 10 2.8V6C10 8.4 8.2 9.9 6 10.9 3.8 9.9 2 8.4 2 6V2.8Z", {1.5f, 0.f, 0.f, false}), Path("M6.8 2.6 5 5.4 7 6.4 5.4 9.4", {1.5f, 0.f, 0.f, false})}},
    {TEXT("buff"), {Path("M6 1.8 10.4 9.6H1.6Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("debuff"), {Path("M6 10.2 10.4 2.4H1.6Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("shield"), {Path("M6 1.3 10 2.8V6C10 8.4 8.2 9.9 6 10.9 3.8 9.9 2 8.4 2 6V2.8Z", {1.5f, 0.f, 0.f, false})}},
    {TEXT("dot"), {Path("M6 1.2C7.9 4 9.3 5.7 9.3 7.6A3.3 3.3 0 0 1 2.7 7.6C2.7 5.7 4.1 4 6 1.2Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("hot"), {Path("M6 2V10M2 6H10", {2.2f, 0.f, 0.f, true})}},
    {TEXT("stack"), {Path("M2.5 3.2H9.5M2.5 6H9.5M2.5 8.8H9.5", {1.5f, 0.f, 0.f, false})}},
    {TEXT("reveal"), {Path("M1.2 6C2.6 3.6 4.2 2.6 6 2.6S9.4 3.6 10.8 6C9.4 8.4 7.8 9.4 6 9.4S2.6 8.4 1.2 6Z", {1.5f, 0.f, 0.f, false}), Circle(6.f, 6.f, 1.5f, {0.f, 0.f, 0.f, false})}},
    {TEXT("empower"), {Path("M7.2 0.8 2.6 6.8H5.8L4.8 11.2 9.4 5.2H6.2Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("spell_shield"), {Circle(6.f, 6.f, 4.4f, {1.5f, 0.f, 0.f, false}), Path("M6 3.1 8.4 4.2V6.3C8.4 7.8 7.3 8.8 6 9.3 4.7 8.8 3.6 7.8 3.6 6.3V4.2Z", {1.5f, 0.f, 0.f, false})}},
    {TEXT("stasis"), {Box(2.2f, 2.2f, 7.6f, 7.6f, 1.f, 0.f, 0.f, 0.f, {1.5f, 0.f, 0.f, false}), Path("M4.5 4.5H7.5M4.5 7.5H7.5M6 4.5V7.5", {1.5f, 0.f, 0.f, false})}},
    {TEXT("invulnerable"), {Path("M6 1.1 10.2 2.7V6C10.2 8.6 8.3 10.2 6 11.2 3.7 10.2 1.8 8.6 1.8 6V2.7Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("untargetable"), {Circle(6.f, 6.f, 4.1f, {1.5f, 2.f, 1.5f, false})}},
    {TEXT("damage_reduction"), {Path("M6 1.6 9.8 3V6.1C9.8 8.3 8.1 9.7 6 10.6 3.9 9.7 2.2 8.3 2.2 6.1V3Z", {1.5f, 0.f, 0.f, false}), Path("M4 6H8", {1.5f, 0.f, 0.f, false})}},
    {TEXT("health_floor"), {Path("M2 9.6H10", {1.5f, 0.f, 0.f, false}), Path("M6 2.2V7.6M3.8 5.4 6 7.6 8.2 5.4", {1.5f, 0.f, 0.f, false})}},
    {TEXT("evasion"), {Path("M2.5 9.2 6 2.6 9.5 9.2", {1.5f, 0.f, 0.f, false}), Path("M3.8 6.8H8.2", {1.5f, 0.f, 0.f, false})}},
    {TEXT("cc_immune"), {Circle(6.f, 6.f, 4.2f, {1.5f, 0.f, 0.f, false}), Path("M3.8 6 5.4 7.7 8.4 4.4", {1.5f, 0.f, 0.f, false})}},
    {TEXT("taunt"), {Circle(6.f, 6.f, 4.f, {1.5f, 0.f, 0.f, false}), Path("M6 1.5V3.5M6 8.5V10.5M1.5 6H3.5M8.5 6H10.5", {1.5f, 0.f, 0.f, false})}},
    {TEXT("forced_attack"), {Path("M2.5 9.5 9.5 2.5M5.5 2.5H9.5V6.5", {1.5f, 0.f, 0.f, false}), Circle(3.4f, 8.6f, 1.6f, {1.5f, 0.f, 0.f, false})}},
    {TEXT("commandeer"), {Path("M2.2 8.5 3.6 3.5 6 6.2 8.4 3.5 9.8 8.5Z", {1.5f, 0.f, 0.f, false})}},
    {TEXT("fear"), {Path("M6 2.2V7.2", {1.5f, 0.f, 0.f, false}), Circle(6.f, 9.5f, 1.f, {0.f, 0.f, 0.f, false})}},
    {TEXT("charm"), {Path("M6 9.8C3.2 7.6 1.8 6 1.8 4.4A2.2 2.2 0 0 1 6 3.5A2.2 2.2 0 0 1 10.2 4.4C10.2 6 8.8 7.6 6 9.8Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("blind"), {Path("M1.5 6C2.8 3.9 4.3 3 6 3S9.2 3.9 10.5 6", {1.5f, 0.f, 0.f, false}), Path("M2.5 9.5 9.5 2.5", {1.5f, 0.f, 0.f, false})}},
    {TEXT("disarm"), {Path("M3 9 9 3M7 3H9V5M2.5 2.5 9.5 9.5", {1.5f, 0.f, 0.f, false})}},
    {TEXT("sleep"), {Path("M3 3.2H7.2L3 7.5H7.2M7.8 6.5H10.2L7.8 9.2H10.2", {1.5f, 0.f, 0.f, false})}},
    {TEXT("suppress"), {Box(2.f, 2.f, 8.f, 8.f, 0.f, 0.f, 0.f, 0.f, {1.5f, 0.f, 0.f, false}), Path("M2.5 2.5 9.5 9.5M9.5 2.5 2.5 9.5", {1.5f, 0.f, 0.f, false})}},
    {TEXT("ground"), {Path("M6 1.8V8.2M3.4 5.8 6 8.2 8.6 5.8M2 10.4H10", {1.5f, 0.f, 0.f, false})}},
    {TEXT("tether"), {Circle(3.2f, 6.f, 1.8f, {1.5f, 0.f, 0.f, false}), Circle(8.8f, 6.f, 1.8f, {1.5f, 0.f, 0.f, false}), Path("M5 6H7", {1.5f, 0.f, 0.f, false})}},
    {TEXT("polymorph"), {Path("M6 1.8 10 6 6 10.2 2 6Z", {1.5f, 0.f, 0.f, false}), Circle(6.f, 6.f, 1.2f, {0.f, 0.f, 0.f, false})}},
    {TEXT("break"), {Path("M3 2.5 6 5.5 4.2 7.2 8.5 10", {1.5f, 0.f, 0.f, false}), Path("M8.8 2.5 7 4.3", {1.5f, 0.f, 0.f, false})}},
    {TEXT("heal_reduction"), {Path("M6 2.2V9.8M2.2 6H9.8", {1.5f, 0.f, 0.f, false}), Path("M2.2 9.8 9.8 2.2", {1.5f, 0.f, 0.f, false})}},
    {TEXT("echo"), {Circle(6.f, 6.f, 4.3f, {1.5f, 2.f, 1.4f, false}), Circle(6.f, 6.f, 1.6f, {0.f, 0.f, 0.f, false})}},
    {TEXT("stick"), {Circle(6.f, 6.6f, 3.1f, {0.f, 0.f, 0.f, false}), Path("M6 3.5V1.6M7.6 2.2 9.2 1.4", {1.5f, 0.f, 0.f, false})}},
    {TEXT("hidden"), {Path("M1.2 6C2.6 3.6 4.2 2.6 6 2.6S9.4 3.6 10.8 6", {1.5f, 1.6f, 1.2f, false}), Path("M1.2 6C2.6 8.4 4.2 9.4 6 9.4S9.4 8.4 10.8 6", {1.5f, 0.f, 0.f, false}), Path("M2.4 10.2 9.6 1.8", {1.5f, 0.f, 0.f, false})}},
    {TEXT("stealth"), {Path("M3 9.5C3 5.5 4.2 2.5 6 2.5S9 5.5 9 9.5", {1.5f, 1.6f, 1.4f, false})}},
    {TEXT("camouflage"), {Circle(6.f, 6.f, 4.f, {1.5f, 2.f, 1.8f, false}), Circle(6.f, 6.f, 1.6f, {1.5f, 0.f, 0.f, false})}},
    {TEXT("true_sight"), {Path("M1.2 6C2.6 3.4 4.2 2.4 6 2.4S9.4 3.4 10.8 6C9.4 8.6 7.8 9.6 6 9.6S2.6 8.6 1.2 6Z", {1.5f, 0.f, 0.f, false}), Circle(6.f, 6.f, 1.8f, {1.5f, 0.f, 0.f, false})}},
    {TEXT("disguise"), {Box(2.2f, 3.f, 7.6f, 6.f, 1.5f, 0.f, 0.f, 0.f, {1.5f, 0.f, 0.f, false}), Circle(4.5f, 6.f, 0.9f, {0.f, 0.f, 0.f, false}), Circle(7.5f, 6.f, 0.9f, {0.f, 0.f, 0.f, false})}},
    {TEXT("terrain_pass"), {Path("M6 1.5V10.5", {1.5f, 1.6f, 1.2f, false}), Path("M2.5 6H9.5M7 3.8 9.5 6 7 8.2", {1.5f, 0.f, 0.f, false})}},
    {TEXT("return_anchor"), {Path("M9.5 6A3.5 3.5 0 1 1 6 2.5", {1.5f, 0.f, 0.f, false}), Path("M4.4 1.3 6 2.5 4.6 4", {1.5f, 0.f, 0.f, false})}},
    {TEXT("revive"), {Circle(6.f, 6.f, 4.2f, {1.5f, 0.f, 0.f, false}), Path("M6 3.2V8.8M3.4 6H8.6", {1.5f, 0.f, 0.f, false})}},
    {TEXT("reviving"), {Circle(6.f, 6.f, 4.4f, {1.5f, 2.f, 1.2f, false}), Path("M6 2.5 8.5 8.8H3.5Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("time_stop"), {Circle(6.f, 6.f, 4.4f, {1.5f, 0.f, 0.f, false}), Path("M6 3V6.2L8.4 7.5", {1.5f, 0.f, 0.f, false})}},
};

constexpr FSpec Buffs[] = {
    {TEXT("ESCORT"), {Circle(6.f, 6.f, 4.1f, {0.9f, 1.3f, 1.5f, false}), Circle(6.f, 6.f, 1.15f, {0.f, 0.f, 0.f, false}), Circle(2.6f, 3.6f, 1.7f, {0.f, 0.f, 0.f, false}), Circle(9.4f, 8.4f, 1.7f, {0.f, 0.f, 0.f, false})}},
    {TEXT("BITE"), {Path("M1.4 2H10.6L9.2 6.2 7.7 3.4 6 6.9 4.3 3.4 2.8 6.2Z", {0.f, 0.f, 0.f, false}), Path("M2.3 10.4H9.7L8.6 7.6 7.3 9.2 6 7.3 4.7 9.2 3.4 7.6Z", {0.f, 0.f, 0.f, false})}},
    {TEXT("OVERCLOCK"), {Path("M2 9A4.4 4.4 0 1 1 10 9", {1.5f, 0.f, 0.f, false}), Path("M6 7.6 9.3 3.7", {1.7f, 0.f, 0.f, false}), Circle(6.f, 7.6f, 1.2f, {0.f, 0.f, 0.f, false}), Path("M8.9 1.6 10.4 3.1", {1.1f, 0.f, 0.f, false})}},
};

static_assert(UE_ARRAY_COUNT(Lines) == 16);
static_assert(UE_ARRAY_COUNT(Statuses) == 49);
static_assert(UE_ARRAY_COUNT(Buffs) == 3);

/** The names of `cl::view::StatusKind` in the enum's order, as the status table spells them. */
constexpr const TCHAR* StatusKindNames[] = {TEXT("slow"),  TEXT("haste"), TEXT("stun"), TEXT("root"),  TEXT("airborne"), TEXT("buff"),   TEXT("debuff"),
                                            TEXT("shield"), TEXT("dot"),   TEXT("hot"),  TEXT("stack"), TEXT("reveal"),   TEXT("empower")};
static_assert(UE_ARRAY_COUNT(StatusKindNames) == static_cast<int32>(cl::view::StatusKind::Empower) + 1);

TConstArrayView<FSpec> Table(ECyberlaneIconFamily Family) {
  switch (Family) {
    case ECyberlaneIconFamily::Status:
      return Statuses;
    case ECyberlaneIconFamily::Buff:
      return Buffs;
    default:
      return Lines;
  }
}

// ---- flattening: SVG elements to polylines in view-box units -------------------------------------------------------

struct FContour {
  TArray<FVector2f, TInlineAllocator<64>> Points;
  bool bClosed = false;
};
using FContours = TArray<FContour, TInlineAllocator<4>>;

/** Segments of a full circle; an arc takes its share. Enough for a 4.4-unit ring in a 108 px box (error under 0.1 px). */
constexpr int32 CircleSteps = 48;
/** The longest piece of a flattened curve, in view-box units along its control polygon. */
constexpr float CurveStep = 0.25f;

void AppendArc(FContour& Contour, FVector2f Centre, float Radius, float Start, float Sweep) {
  const int32 Steps = FMath::Max(2, FMath::CeilToInt32(CircleSteps * FMath::Abs(Sweep) / UE_TWO_PI));
  for (int32 I = 0; I <= Steps; ++I) {
    const float Angle = Start + Sweep * I / Steps;
    Contour.Points.Add(Centre + Radius * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
  }
}

/** Reads SVG path data: M L H V C S A Z in both cases, with repeated operands and numbers written without spaces. */
class FPathReader {
public:
  explicit FPathReader(const char* InText) : At(InText) {}

  void Read(FContours& Out) {
    char Command = 0;
    while (SkipSpace()) {
      if (FCharAnsi::IsAlpha(*At)) {
        Command = *At++;
      } else if (Command == 'M') {
        Command = 'L';  // further pairs after a move are lines
      } else if (Command == 'm') {
        Command = 'l';
      } else if (Command == 0 || Command == 'Z' || Command == 'z') {
        Fail();
        return;
      }
      if (!Step(Command, Out)) {
        Fail();
        return;
      }
    }
  }

private:
  bool SkipSpace() {
    while (*At == ' ' || *At == ',') ++At;
    return *At != 0;
  }

  bool Number(float& Out) {
    if (!SkipSpace()) return false;
    const char* Begin = At;
    if (*At == '-' || *At == '+') ++At;
    bool bDigits = false;
    while (FCharAnsi::IsDigit(*At)) ++At, bDigits = true;
    if (*At == '.') {
      ++At;
      while (FCharAnsi::IsDigit(*At)) ++At, bDigits = true;
    }
    if (!bDigits) return false;
    Out = FCStringAnsi::Atof(Begin);
    return true;
  }

  bool Point(bool bRelative, FVector2f& Out) {
    float X, Y;
    if (!Number(X) || !Number(Y)) return false;
    Out = bRelative ? Pen + FVector2f(X, Y) : FVector2f(X, Y);
    return true;
  }

  bool Step(char Command, FContours& Out) {
    const bool bRelative = FCharAnsi::IsLower(Command);
    const char Op = FCharAnsi::ToUpper(Command);
    if (Op == 'M') {
      if (!Point(bRelative, Pen)) return false;
      Out.Emplace_GetRef().Points.Add(Pen);
      Reflected = Pen;
      return true;
    }
    if (Out.IsEmpty()) return false;
    FContour* Contour = &Out.Last();
    if (Contour->bClosed) {
      // Drawing on after a close starts a new subpath at the closed one's start.
      Contour = &Out.Emplace_GetRef();
      Contour->Points.Add(Pen);
    }
    FVector2f End = Pen;
    switch (Op) {
      case 'Z':
        Pen = Contour->Points[0];
        Contour->bClosed = true;
        Reflected = Pen;
        return true;
      case 'L':
        if (!Point(bRelative, End)) return false;
        break;
      case 'H': {
        float X;
        if (!Number(X)) return false;
        End.X = bRelative ? Pen.X + X : X;
        break;
      }
      case 'V': {
        float Y;
        if (!Number(Y)) return false;
        End.Y = bRelative ? Pen.Y + Y : Y;
        break;
      }
      case 'C':
      case 'S': {
        FVector2f A = Reflected, B;
        if (Op == 'C' && !Point(bRelative, A)) return false;
        if (!Point(bRelative, B) || !Point(bRelative, End)) return false;
        const float Length = (A - Pen).Size() + (B - A).Size() + (End - B).Size();
        const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / CurveStep));
        for (int32 I = 1; I < Steps; ++I) {
          const float T = float(I) / Steps, U = 1.f - T;
          Contour->Points.Add(U * U * U * Pen + 3.f * U * U * T * A + 3.f * U * T * T * B + T * T * T * End);
        }
        Contour->Points.Add(End);
        Pen = End;
        Reflected = 2.f * End - B;
        return true;
      }
      case 'A': {
        float Rx, Ry, Turn, Large, Sweep;
        if (!Number(Rx) || !Number(Ry) || !Number(Turn) || !Number(Large) || !Number(Sweep) || !Point(bRelative, End)) return false;
        // The tables hold circular arcs only.
        if (Rx != Ry) return false;
        Arc(*Contour, End, Rx, Large != 0.f, Sweep != 0.f);
        Pen = End;
        Reflected = Pen;
        return true;
      }
      default:
        return false;
    }
    Contour->Points.Add(End);
    Pen = End;
    Reflected = Pen;
    return true;
  }

  /** A circular SVG arc from the pen to End (sweep flag set: clockwise on the screen, y down). */
  void Arc(FContour& Contour, FVector2f End, float Radius, bool bLarge, bool bClockwise) const {
    const FVector2f Chord = End - Pen;
    const float Length = Chord.Size();
    if (Length <= UE_SMALL_NUMBER) return;
    Radius = FMath::Max(Radius, Length * 0.5f);
    const float Height = FMath::Sqrt(FMath::Max(0.f, Radius * Radius - Length * Length * 0.25f));
    const FVector2f Centre = (Pen + End) * 0.5f + FVector2f(-Chord.Y, Chord.X) * ((bLarge == bClockwise ? -Height : Height) / Length);
    const float Start = FMath::Atan2(Pen.Y - Centre.Y, Pen.X - Centre.X);
    float Sweep = FMath::Atan2(End.Y - Centre.Y, End.X - Centre.X) - Start;
    if (bClockwise && Sweep < 0.f) Sweep += UE_TWO_PI;
    if (!bClockwise && Sweep > 0.f) Sweep -= UE_TWO_PI;
    Contour.Points.Pop(EAllowShrinking::No);
    AppendArc(Contour, Centre, Radius, Start, Sweep);
    Contour.Points.Last() = End;
  }

  void Fail() { UE_LOG(LogCyberlaneUI, Error, TEXT("Icon path data not understood at \"%hs\""), At); }

  const char* At;
  FVector2f Pen = FVector2f::ZeroVector;
  /** The reflection of the last curve's second control point, for `S`. */
  FVector2f Reflected = FVector2f::ZeroVector;
};

void Flatten(const FPart& Part, FContours& Out) {
  if (Part.Shape == EShape::Path) {
    FPathReader(Part.Data).Read(Out);
    return;
  }
  FContour& Contour = Out.Emplace_GetRef();
  Contour.bClosed = true;
  if (Part.Shape == EShape::Circle) {
    AppendArc(Contour, FVector2f(Part.X, Part.Y), Part.Radius, 0.f, UE_TWO_PI);
    Contour.Points.Pop(EAllowShrinking::No);
    return;
  }
  const float R = Part.Radius, Right = Part.X + Part.W, Bottom = Part.Y + Part.H;
  const FVector2f Corners[] = {{Right - R, Part.Y + R}, {Right - R, Bottom - R}, {Part.X + R, Bottom - R}, {Part.X + R, Part.Y + R}};
  for (int32 I = 0; I < UE_ARRAY_COUNT(Corners); ++I) {
    if (R > 0.f) {
      AppendArc(Contour, Corners[I], R, (I - 1) * UE_HALF_PI, UE_HALF_PI);
    } else {
      Contour.Points.Add(Corners[I]);
    }
  }
  if (Part.Degrees != 0.f) {
    const FVector2f Pivot(Part.PivotX, Part.PivotY);
    for (FVector2f& P : Contour.Points) P = Pivot + (P - Pivot).GetRotated(Part.Degrees);
  }
}

// ---- tessellation: polylines to an antialiased mesh ------------------------------------------------------------------

/**
 * A vertex of the shared mesh, in view-box units. Antialiasing needs half a device pixel on either side of an edge,
 * which is only known while painting: every edge has a solid vertex and a clear one at the same place, and painting
 * moves each along Dir by half a pixel (the solid one inward and at most Limit, so a hairline never turns inside out).
 */
struct FVertex {
  FVector2f Pos;
  FVector2f Dir;
  float Limit;
  float Alpha;
};

struct FRange {
  int32 FirstVertex = 0, NumVertices = 0, FirstIndex = 0, NumIndices = 0;
};

constexpr float NoLimit = 1000.f;
/** A solid vertex of a filled shape moves in by at most this (view-box units). */
constexpr float FillLimit = 0.5f;
/** A bend sharper than this (as the cosine of the turn) is a round join with its own disc; a gentler one is mitred. */
constexpr float SmoothTurnCos = 0.9f;
/** The longest a mitred corner's offset may grow, in edge offsets. */
constexpr float MostMitre = 3.f;

class FMeshBuilder {
public:
  TArray<FVertex> Vertices;
  TArray<SlateIndex> Indices;

  void Add(const FPart& Part) {
    FContours Contours;
    Flatten(Part, Contours);
    for (FContour& Contour : Contours) {
      Tidy(Contour);
      if (Part.Ink.Width <= 0.f) {
        Fill(Contour.Points);
      } else if (Part.Ink.Dash > 0.f) {
        Dashes(Contour, Part.Ink);
      } else {
        Stroke(Contour.Points, Contour.bClosed, Part.Ink.Width * 0.5f, !Part.Ink.bButtCaps);
      }
    }
  }

private:
  static void Tidy(FContour& Contour) {
    TArray<FVector2f, TInlineAllocator<64>>& P = Contour.Points;
    for (int32 I = P.Num() - 1; I > 0; --I) {
      if ((P[I] - P[I - 1]).SizeSquared() < UE_KINDA_SMALL_NUMBER) P.RemoveAt(I, EAllowShrinking::No);
    }
    if (Contour.bClosed && P.Num() > 1 && (P.Last() - P[0]).SizeSquared() < UE_KINDA_SMALL_NUMBER) P.Pop(EAllowShrinking::No);
  }

  SlateIndex Solid(FVector2f Pos, FVector2f Inward, float Limit) {
    return static_cast<SlateIndex>(Vertices.Add({Pos, Inward, Limit, 1.f}));
  }
  SlateIndex Clear(FVector2f Pos, FVector2f Outward) { return static_cast<SlateIndex>(Vertices.Add({Pos, Outward, NoLimit, 0.f})); }
  void Triangle(SlateIndex A, SlateIndex B, SlateIndex C) { Indices.Append({A, B, C}); }
  void Quad(SlateIndex A, SlateIndex B, SlateIndex C, SlateIndex D) {
    Triangle(A, B, C);
    Triangle(A, C, D);
  }

  /** A disc: a round cap, a round join, a filled circle. */
  void Disc(FVector2f Centre, float Radius) {
    const int32 Steps = FMath::Clamp(FMath::CeilToInt32(UE_TWO_PI * Radius / CurveStep), 12, CircleSteps);
    const SlateIndex Hub = Solid(Centre, FVector2f::ZeroVector, 0.f);
    const SlateIndex First = static_cast<SlateIndex>(Vertices.Num());
    for (int32 I = 0; I < Steps; ++I) {
      const float Angle = UE_TWO_PI * I / Steps;
      const FVector2f Out(FMath::Cos(Angle), FMath::Sin(Angle));
      Solid(Centre + Out * Radius, -Out, Radius);
      Clear(Centre + Out * Radius, Out);
    }
    for (int32 I = 0; I < Steps; ++I) {
      const SlateIndex A = First + 2 * I, B = First + 2 * ((I + 1) % Steps);
      Triangle(Hub, A, B);
      Quad(A, A + 1, B + 1, B);
    }
  }

  /** The offset of a stroke's side at vertex I: mitred where the path bends gently, square to the segment where it breaks. */
  static FVector2f SideAt(TConstArrayView<FVector2f> P, bool bClosed, int32 I, bool bSegmentStart, bool& bOutBreaks) {
    const int32 N = P.Num();
    const auto Direction = [&](int32 From) { return (P[(From + 1) % N] - P[From]).GetSafeNormal(); };
    const bool bHasIn = bClosed || I > 0, bHasOut = bClosed || I < N - 1;
    const FVector2f In = bHasIn ? Direction((I + N - 1) % N) : FVector2f::ZeroVector;
    const FVector2f Out = bHasOut ? Direction(I) : FVector2f::ZeroVector;
    const FVector2f Own = bSegmentStart ? Out : In;
    bOutBreaks = !bHasIn || !bHasOut || FVector2f::DotProduct(In, Out) < SmoothTurnCos;
    if (bOutBreaks) return FVector2f(-Own.Y, Own.X);
    const FVector2f Sum(-In.Y - Out.Y, In.X + Out.X);
    return Sum / (1.f + FVector2f::DotProduct(In, Out));
  }

  void Stroke(TConstArrayView<FVector2f> P, bool bClosed, float Half, bool bRoundCaps) {
    const int32 N = P.Num();
    if (N == 0) return;
    if (N == 1) {
      if (bRoundCaps) Disc(P[0], Half);
      return;
    }
    const int32 Segments = bClosed ? N : N - 1;
    for (int32 I = 0; I < Segments; ++I) {
      const int32 J = (I + 1) % N;
      bool bBreakA, bBreakB;
      const FVector2f SideA = SideAt(P, bClosed, I, true, bBreakA);
      const FVector2f SideB = SideAt(P, bClosed, J, false, bBreakB);
      const SlateIndex First = static_cast<SlateIndex>(Vertices.Num());
      for (const auto& [Point, Side] : {TPair<FVector2f, FVector2f>(P[I], SideA), TPair<FVector2f, FVector2f>(P[J], SideB)}) {
        Clear(Point + Side * Half, Side);
        Solid(Point + Side * Half, -Side, Half);
        Solid(Point - Side * Half, Side, Half);
        Clear(Point - Side * Half, -Side);
      }
      for (SlateIndex Lane = 0; Lane < 3; ++Lane) Quad(First + Lane, First + 4 + Lane, First + 5 + Lane, First + 1 + Lane);
      // A round join or cap at the segment's start; the path's last point gets its own.
      const bool bEndOfPath = !bClosed && I == 0;
      if (bBreakA && (bRoundCaps || !bEndOfPath)) Disc(P[I], Half);
    }
    if (!bClosed && bRoundCaps) Disc(P[N - 1], Half);
  }

  /** Cuts a path into its dashes (the pattern starts with a dash at the path's start) and strokes each with round caps. */
  void Dashes(const FContour& Contour, const FInk& Ink) {
    TArray<FVector2f, TInlineAllocator<32>> Dash;
    const TArray<FVector2f, TInlineAllocator<64>>& P = Contour.Points;
    const int32 Segments = Contour.bClosed ? P.Num() : P.Num() - 1;
    bool bInk = true;
    float Left = Ink.Dash;
    for (int32 I = 0; I < Segments; ++I) {
      const FVector2f A = P[I], B = P[(I + 1) % P.Num()];
      const float Length = (B - A).Size();
      float Along = 0.f;
      if (bInk && Dash.IsEmpty()) Dash.Add(A);
      while (Length - Along > Left) {
        Along += Left;
        const FVector2f Cut = FMath::Lerp(A, B, Along / Length);
        if (bInk) {
          Dash.Add(Cut);
          Stroke(Dash, false, Ink.Width * 0.5f, !Ink.bButtCaps);
          Dash.Reset();
        } else {
          Dash.Add(Cut);
        }
        bInk = !bInk;
        Left = bInk ? Ink.Dash : Ink.Gap;
      }
      Left -= Length - Along;
      if (bInk) Dash.Add(B);
    }
    if (bInk && Dash.Num() > 1) Stroke(Dash, false, Ink.Width * 0.5f, !Ink.bButtCaps);
  }

  /** A filled simple polygon: ear clipping for the body, a feather strip along its outline. */
  void Fill(TConstArrayView<FVector2f> P) {
    const int32 N = P.Num();
    if (N < 3) return;
    double TwiceArea = 0.;
    for (int32 I = 0; I < N; ++I) TwiceArea += FVector2f::CrossProduct(P[I], P[(I + 1) % N]);
    // With y down, a positive cross product turns clockwise on the screen; Turn makes the tests below orientation-free.
    const float Turn = TwiceArea >= 0. ? 1.f : -1.f;
    const SlateIndex First = static_cast<SlateIndex>(Vertices.Num());
    for (int32 I = 0; I < N; ++I) {
      const FVector2f In = (P[I] - P[(I + N - 1) % N]).GetSafeNormal(), Out = (P[(I + 1) % N] - P[I]).GetSafeNormal();
      // The outward normal of an edge with direction d is (d.y, -d.x) for a clockwise outline.
      const FVector2f Sum = FVector2f(In.Y + Out.Y, -In.X - Out.X) * Turn;
      const FVector2f Outward = Sum / FMath::Max(1.f + FVector2f::DotProduct(In, Out), 2.f / MostMitre);
      Solid(P[I], -Outward, FillLimit);
      Clear(P[I], Outward);
    }
    for (int32 I = 0; I < N; ++I) {
      const SlateIndex A = First + 2 * I, B = First + 2 * ((I + 1) % N);
      Quad(A, A + 1, B + 1, B);
    }
    TArray<int32, TInlineAllocator<128>> Ring;
    for (int32 I = 0; I < N; ++I) Ring.Add(I);
    const auto IsEar = [&](int32 At) {
      const int32 Count = Ring.Num();
      const FVector2f A = P[Ring[(At + Count - 1) % Count]], B = P[Ring[At]], C = P[Ring[(At + 1) % Count]];
      if (FVector2f::CrossProduct(B - A, C - B) * Turn <= 0.f) return false;
      for (int32 Other = 0; Other < Count; ++Other) {
        if (Other == At || Other == (At + Count - 1) % Count || Other == (At + 1) % Count) continue;
        const FVector2f Q = P[Ring[Other]];
        if (FVector2f::CrossProduct(B - A, Q - A) * Turn >= 0.f && FVector2f::CrossProduct(C - B, Q - B) * Turn >= 0.f &&
            FVector2f::CrossProduct(A - C, Q - C) * Turn >= 0.f) {
          return false;
        }
      }
      return true;
    };
    while (Ring.Num() > 3) {
      int32 Ear = 0;
      // A degenerate outline has no ear left: clip any corner rather than loop for ever.
      for (int32 At = 0; At < Ring.Num(); ++At) {
        if (IsEar(At)) {
          Ear = At;
          break;
        }
      }
      const int32 Count = Ring.Num();
      Triangle(First + 2 * Ring[(Ear + Count - 1) % Count], First + 2 * Ring[Ear], First + 2 * Ring[(Ear + 1) % Count]);
      Ring.RemoveAt(Ear, EAllowShrinking::No);
    }
    Triangle(First + 2 * Ring[0], First + 2 * Ring[1], First + 2 * Ring[2]);
  }
};

/** Every glyph's mesh, built once. Ranges: the lines, then the statuses, then the buffs. */
struct FAtlas {
  TArray<FVertex> Vertices;
  TArray<SlateIndex> Indices;
  TArray<FRange> Ranges;
  int32 FirstOfFamily[3] = {};
  int32 MostVertices = 0;

  FAtlas() {
    FMeshBuilder Builder;
    for (ECyberlaneIconFamily Family : {ECyberlaneIconFamily::Line, ECyberlaneIconFamily::Status, ECyberlaneIconFamily::Buff}) {
      FirstOfFamily[static_cast<int32>(Family)] = Ranges.Num();
      for (const FSpec& Spec : Table(Family)) {
        FRange& Range = Ranges.Emplace_GetRef();
        Range.FirstVertex = Builder.Vertices.Num();
        Range.FirstIndex = Builder.Indices.Num();
        for (const FPart& Part : Spec.Parts) {
          if (Part.Shape != EShape::None) Builder.Add(Part);
        }
        Range.NumVertices = Builder.Vertices.Num() - Range.FirstVertex;
        Range.NumIndices = Builder.Indices.Num() - Range.FirstIndex;
        // A glyph's indices are kept relative to its first vertex.
        for (int32 I = Range.FirstIndex; I < Builder.Indices.Num(); ++I) Builder.Indices[I] -= static_cast<SlateIndex>(Range.FirstVertex);
        MostVertices = FMath::Max(MostVertices, Range.NumVertices);
      }
    }
    Vertices = MoveTemp(Builder.Vertices);
    Indices = MoveTemp(Builder.Indices);
  }

  const FRange& RangeOf(const FGlyph& Glyph) const { return Ranges[FirstOfFamily[static_cast<int32>(Glyph.Family)] + Glyph.Index]; }
};

const FAtlas& Atlas() {
  static const FAtlas Built;
  return Built;
}

template <typename CharType>
FGlyph FindIn(ECyberlaneIconFamily Family, const CharType* Name, int32 Length) {
  FGlyph Glyph;
  Glyph.Family = Family;
  const TConstArrayView<FSpec> Rows = Table(Family);
  for (int32 Row = 0; Row < Rows.Num(); ++Row) {
    const TCHAR* Known = Rows[Row].Name;
    int32 I = 0;
    while (I < Length && Known[I] != 0 && static_cast<TCHAR>(Name[I]) == Known[I]) ++I;
    if (I == Length && Known[I] == 0) {
      Glyph.Index = Row;
      return Glyph;
    }
  }
  if (Family != ECyberlaneIconFamily::Line && Length > 0) {
    // The tables' names are ASCII; an initial outside it has no upper case here and shows as it is.
    const TCHAR First = static_cast<TCHAR>(static_cast<uint8>(Name[0]) < 0x80 || sizeof(CharType) > 1 ? Name[0] : '?');
    Glyph.Initial = FChar::ToUpper(First);
  }
  return Glyph;
}

int32 StunRow() {
  static const int32 Row = FindIn(ECyberlaneIconFamily::Status, TEXT("stun"), 4).Index;
  return Row;
}

/** The size of an initial at a font size, measured once per letter and size. */
FVector2D InitialExtent(TCHAR Letter, const FSlateFontInfo& Font, float Px) {
  static TMap<uint32, FVector2D> Measured;
  const uint32 Key = (static_cast<uint32>(Letter) << 16) | static_cast<uint32>(FMath::Clamp(FMath::RoundToInt32(Px * 8.f), 0, 0xffff));
  if (const FVector2D* Found = Measured.Find(Key)) return *Found;
  return Measured.Add(Key, CyberlaneUiBrushes::TextSize(FText::FromString(FString::Chr(Letter)), Font));
}
}  // namespace

FGlyph Find(ECyberlaneIconFamily Family, FStringView Name) {
  return FindIn(Family, Name.GetData(), Name.Len());
}

FGlyph Find(ECyberlaneIconFamily Family, cl::view::Text Name) {
  return FindIn(Family, Name.data(), static_cast<int32>(Name.size()));
}

FGlyph FindStatus(cl::view::StatusKind Kind) {
  static const TArray<FGlyph, TInlineAllocator<UE_ARRAY_COUNT(StatusKindNames)>> ByKind = [] {
    TArray<FGlyph, TInlineAllocator<UE_ARRAY_COUNT(StatusKindNames)>> Rows;
    for (const TCHAR* Name : StatusKindNames) Rows.Add(Find(ECyberlaneIconFamily::Status, FStringView(Name)));
    return Rows;
  }();
  const int32 Row = static_cast<int32>(Kind);
  return ByKind.IsValidIndex(Row) ? ByKind[Row] : FGlyph{INDEX_NONE, ECyberlaneIconFamily::Status, 0};
}

bool Spins(const FGlyph& Glyph) {
  return Glyph.Family == ECyberlaneIconFamily::Status && Glyph.Index != INDEX_NONE && Glyph.Index == StunRow();
}

int32 Paint(const CyberlaneUiBrushes::FPaint& Paint, const FGlyph& Glyph, const FLinearColor& Colour, float Spin) {
  const FVector2f Size = Paint.Geometry.GetLocalSize();
  const float Side = FMath::Min(Size.X, Size.Y);
  if (Side <= 0.f || Colour.A * Paint.Opacity <= 0.f) return Paint.Layer;
  const FVector2f Centre = Size * 0.5f;

  if (Glyph.Index == INDEX_NONE) {
    if (Glyph.Initial == 0) return Paint.Layer;
    const float Px = Side * InitialSize;
    const FSlateFontInfo Font = FCyberlaneUiStyle::Get().Text(Px, InitialWeight);
    const FVector2D Extent = InitialExtent(Glyph.Initial, Font, Px);
    const TCHAR Letter[] = {Glyph.Initial, 0};
    return CyberlaneUiBrushes::Text(Paint, FVector2D(Centre) - Extent * 0.5, FText::AsCultureInvariant(FString(Letter)), Font, Colour);
  }

  const FAtlas& Built = Atlas();
  const FRange& Range = Built.RangeOf(Glyph);
  if (Range.NumIndices == 0) return Paint.Layer;

  // MakeCustomVerts copies both arrays into the element list; the scratch is reused by every icon of the thread.
  static thread_local TArray<FSlateVertex> Vertices;
  static thread_local TArray<SlateIndex> Indices;
  Vertices.Reset(Built.MostVertices);
  Indices.Reset(Range.NumIndices);
  Indices.Append(&Built.Indices[Range.FirstIndex], Range.NumIndices);

  const FSlateRenderTransform& Transform = Paint.Geometry.GetAccumulatedRenderTransform();
  const float Scale = Side / ViewBox;
  // Half a device pixel in view-box units: the feather on either side of every edge.
  const float DeviceScale = FMath::Max(UE_KINDA_SMALL_NUMBER, Scale * FMath::Sqrt(FMath::Abs(Transform.GetMatrix().Determinant())));
  const float Feather = 0.5f / DeviceScale;
  float Sin = 0.f, Cos = 1.f;
  if (Spin != 0.f) FMath::SinCos(&Sin, &Cos, UE_TWO_PI * Spin);
  FLinearColor Tint = Colour;
  Tint.A *= Paint.Opacity;
  const FColor SolidColour = Tint.ToFColorSRGB();
  FColor ClearColour = SolidColour;
  ClearColour.A = 0;
  const FVector2f Middle(ViewBox * 0.5f, ViewBox * 0.5f);
  for (int32 I = 0; I < Range.NumVertices; ++I) {
    const FVertex& V = Built.Vertices[Range.FirstVertex + I];
    const FVector2f Unit = V.Pos + V.Dir * FMath::Min(Feather, V.Limit) - Middle;
    const FVector2f Local = Centre + FVector2f(Unit.X * Cos - Unit.Y * Sin, Unit.X * Sin + Unit.Y * Cos) * Scale;
    Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Local, FVector2f::ZeroVector, V.Alpha > 0.f ? SolidColour : ClearColour));
  }
  FSlateDrawElement::MakeCustomVerts(Paint.Out, Paint.Layer, FSlateResourceHandle(), Vertices, Indices, nullptr, 0, 0);
  return Paint.Layer;
}
}  // namespace CyberlaneIcon

void SCyberlaneIcon::Construct(const FArguments& InArgs) {
  Context = InArgs._Context;
  check(Context);
  Size = InArgs._Size;
  Colour = InArgs._Colour;
  SetGlyph(CyberlaneIcon::Find(InArgs._Family, FStringView(InArgs._Icon)));
}

void SCyberlaneIcon::SetIcon(FStringView InIcon, ECyberlaneIconFamily InFamily) {
  SetGlyph(CyberlaneIcon::Find(InFamily, InIcon));
}

void SCyberlaneIcon::SetIcon(cl::view::Text InIcon, ECyberlaneIconFamily InFamily) {
  SetGlyph(CyberlaneIcon::Find(InFamily, InIcon));
}

void SCyberlaneIcon::SetGlyph(const CyberlaneIcon::FGlyph& InGlyph) {
  if (Glyph == InGlyph) {
    return;
  }
  Glyph = InGlyph;
  const bool bSpins = CyberlaneIcon::Spins(Glyph);
  if (bSpins && !TurnTimer.IsValid()) {
    SpinStart = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;
    TurnTimer = RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SCyberlaneIcon::Turn));
  } else if (!bSpins && TurnTimer.IsValid()) {
    UnRegisterActiveTimer(TurnTimer.ToSharedRef());
    TurnTimer.Reset();
  }
  Invalidate(EInvalidateWidgetReason::Paint);
}

void SCyberlaneIcon::SetSize(float InSize) {
  if (Size != InSize) {
    Size = InSize;
    Invalidate(EInvalidateWidgetReason::Layout);
  }
}

void SCyberlaneIcon::SetColour(const FSlateColor& InColour) {
  if (Colour != InColour) {
    Colour = InColour;
    Invalidate(EInvalidateWidgetReason::Paint);
  }
}

EActiveTimerReturnType SCyberlaneIcon::Turn(double /*Time*/, float /*DeltaSeconds*/) {
  Invalidate(EInvalidateWidgetReason::Paint);
  return EActiveTimerReturnType::Continue;
}

FVector2D SCyberlaneIcon::ComputeDesiredSize(float /*LayoutScaleMultiplier*/) const {
  const float Side = FMath::Max(0.f, Size);
  return FVector2D(Side, Side);
}

int32 SCyberlaneIcon::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& /*MyCullingRect*/,
                              FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool /*bParentEnabled*/) const {
  float Spin = 0.f;
  if (TurnTimer.IsValid()) {
    Spin = static_cast<float>(FMath::Fmod(Args.GetCurrentTime() - SpinStart, CyberlaneIcon::SpinPeriod) / CyberlaneIcon::SpinPeriod);
  }
  const CyberlaneUiBrushes::FPaint Paint{OutDrawElements, LayerId, AllottedGeometry, InWidgetStyle.GetColorAndOpacityTint().A};
  return CyberlaneIcon::Paint(Paint, Glyph, Colour.GetColor(InWidgetStyle), Spin);
}
