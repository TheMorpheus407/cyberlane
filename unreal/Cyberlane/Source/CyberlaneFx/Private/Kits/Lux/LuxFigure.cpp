// Every frame LUX is drawn: her two team LEDs (PIP's ring light, the fibre of her ponytail as a light trail) and the
// undrawn record of the Applicator tip's path that the stroke of a sweep takes up (LuxBasicAttack.cpp).
// docs/unreal/modules/fx/lux.md, "LuxFigure.cpp". Browser reference: luxFx/luxFxManager.ts:288-327, 361-376,
// luxFx/socketTrail.ts, luxFx/trailPath.ts (the trails are stepped by Runtime/SocketTrails.cpp).
// Fixed: PIP's ring size and its charge step, the ponytail's widths, windows and the 1 m threshold, the hidden record
// of the tip.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Lux/LuxDraw.h"

namespace LuxFigure {
using namespace LuxDraw;

// Tags per unit (the sheet's numbers).
constexpr int32 FibreTag = 7000, PipRingTag = 7500, TipRecordTag = 7600;
// A dash frame within this many seconds keeps the fibre wide and bright (luxFxManager.ts DASH_AFTERGLOW).
constexpr double DashAfterglow = 0.25;
// A ranged wind-up frame within this many seconds brings PIP's ring light up.
constexpr double ChargeWindow = 0.05;

void Frame(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const cl::view::EntityId Unit = Beat.Target;
  FUnitMemory& Known = Memory(Fx).Units.FindOrAdd(Unit);
  Known.Ground = Beat.Origin;
  Known.Team = Beat.Team;
  Known.bDrawn = true;

  // The standing record of where the tip has been.
  FCyberlaneFxTrail Tip = Trail(Ribbon::Gloss, 0.0, 0.1f, 0.f, 0.35f, Beat.Team, 0.f);
  Tip.Tag = TipRecordTag + Unit;
  Tip.bHidden = true;
  CyberlaneLuxStartTrail(Fx, Unit, TEXT("applicator"), Tip);

  // The ponytail's fibre: nothing while she stands, a curved streak when its end travels more than a metre.
  const bool bDashing = Beat.Now - Known.DashSeen < DashAfterglow;
  FCyberlaneFxTrail Fibre = Trail(Ribbon::Fibre, bDashing ? 0.09 : 0.04, 0.1f, 0.25f, bDashing ? 0.5f : 0.24f, Beat.Team, bDashing ? 1.7f : 1.15f);
  Fibre.Tag = FibreTag + Unit;
  Fibre.MinLength = static_cast<float>(Cm(1.0));
  CyberlaneLuxStartTrail(Fx, Unit, TEXT("ponytail"), Fibre);

  // PIP's ring light, her team LED; it comes up while a shot winds up.
  const float Charge = Beat.Now - Known.RangedSeen < ChargeWindow ? 1.f : 0.f;
  const double Half = 0.105 + 0.07 * Charge;
  FCyberlaneFxMesh Ring = Card(Glyph::Ring, Beat.Team, 0.1f, FVector::ZeroVector, Half, Half);
  CyberlaneLuxOnSocket(Fx, Ring, Unit, TEXT("pip"), Beat.Origin);
  Ring.Intensity = 1.25f + 0.6f * Charge;
  Ring.P1 = 1.f;
  Ring.Extra = FVector4f(0.f, 2.6f, 0.f, 1.f);
  Ring.Tag = PipRingTag + Unit;
  Fx.Emit(Ring);
}
}  // namespace LuxFigure

CYBERLANE_REGISTER(Ability, LuxFigure) {
  Registry.Add(TEXT("lux.figure"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxFigure::Frame});
}
