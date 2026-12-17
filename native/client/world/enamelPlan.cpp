#include "client/world/enamelPlan.h"

#include "base/inexact.h"
#include "client/world/fields.h"
#include "client/world/floorClearance.h"
#include "client/world/printFrame.h"
#include "client/world/streetPlan.h"

namespace cl::client {

static base::Ref<Point> position(base::Ref<Run> run, double along, double across);

base::Array<RoadPrintMotif> motifs() {
  static thread_local const base::Array<RoadPrintMotif> value = {RoadPrintMotif::shoulder, RoadPrintMotif::dash,    RoadPrintMotif::hazard,
                                                                 RoadPrintMotif::chevron,  RoadPrintMotif::station, RoadPrintMotif::exchange};
  return value;
}

double textWidth(std::string text, double size) {
  double w = 0;
  for (const auto& ch : text) {
    if (base::bitAnd(ch, 0xc0) != 0x80) w += size * (ch == ' ' ? spaceAdvance : glyphAdvance);
  }
  return w;
}

/** A legible inscription needs pavement under both ends even when its lane curves. */
bool supportedPrint(base::Ref<Inscription> p, base::Ref<Field> walk) {
  const double c = base::inexact::cos(p->angle), s = base::inexact::sin(p->angle), total = textWidth(p->text, p->size);
  double cursor = -total / 2;
  for (double i = 0; i <= base::length(p->text); i++) {
    for (const auto& across : base::Array<double>{-.5, .5}) {
      const double edge = across * p->size;
      if (sampleField(walk, p->x + c * cursor - s * edge, p->y + s * cursor + c * edge) > -.10) return false;
    }
    if (i < base::length(p->text)) cursor += p->size * (base::charAt(p->text, i) == " " ? spaceAdvance : glyphAdvance);
  }
  return true;
}

static base::Ref<Point> position(base::Ref<Run> run, double along, double across) {
  const double c = base::inexact::cos(run->angle), s = base::inexact::sin(run->angle);
  return base::make<Point>({.x = run->x + c * along - s * across, .y = run->y + s * along + c * across});
}

namespace {

struct ReservedSite : StreetPlanSite {
  double clear;
};
CL_FIELDS_EXTENDS(ReservedSite, StreetPlanSite, clear);

struct ReservedShop : StreetPlanShops {
  double clear;
};
CL_FIELDS_EXTENDS(ReservedShop, StreetPlanShops, clear);

struct ReservedSpawn : ApronSpawns {
  double clear;
};
CL_FIELDS_EXTENDS(ReservedSpawn, ApronSpawns, clear);

using Reserved = base::Union<ReservedSite, ReservedShop, ReservedSpawn>;

}  // namespace

base::Ref<EnamelPlanResult> enamelPlan(base::Ref<StreetPlan> plan, base::Ref<Field> walk) {
  const base::Array<base::Ref<RoadPrint>> marks;
  const base::Array<base::Ref<Inscription>> labels;
  const auto stamp = [&](RoadPrintMotif motif, base::Ref<Point> at, double width, double depth, double angle, double opacity) {
    marks.push(base::make<RoadPrint>({*at, motif, width, depth, angle, opacity}));
  };
  const auto label = [&](std::string text, base::Ref<Point> at, double size, double angle = 0, double opacity = .74) {
    const double c = base::inexact::cos(angle), s = base::inexact::sin(angle);
    const auto frame = printFrame(base::make<Frame>({.a = c, .b = s, .c = -s, .d = c, .e = at->x, .f = at->y}), 0, 0);
    const auto inscription = base::make<Inscription>({*at, text, size, base::inexact::atan2(frame->b, frame->a), opacity});
    if (supportedPrint(inscription, walk)) labels.push(inscription);
  };
  const auto reserved =
      plan->sites.map([&](base::Ref<StreetPlanSite> s) -> Reserved { return base::make<ReservedSite>({*s, s->radius + 1.55}); })
          .concat(plan->shops.map([&](base::Ref<StreetPlanShops> s) -> Reserved { return base::make<ReservedShop>({*s, 3.1 * s->sx}); }))
          .concat(plan->aprons.flatMap([&](base::Ref<Apron> a) {
            return a->spawns.map([&](base::Ref<ApronSpawns> p) -> Reserved { return base::make<ReservedSpawn>({*p, 1.70}); });
          }));
  const auto open = [&](base::Ref<Point> p, double margin) {
    return clearOfBeds(p, margin, plan->cover.map([&](base::Ref<sim::MapCover> bed) {
             return base::make<Bed>({{.x = bed->x, .y = bed->y}, bed->w, bed->h});
           })) &&
           reserved.every([&](Reserved r) { return base::inexact::hypot(CL_GET(r, x) - p->x, CL_GET(r, y) - p->y) > CL_GET(r, clear) + margin; });
  };
  for (const auto& run : plan->lanes) {
    const double lip = run->radius - .56;
    for (const auto& side : base::Array<double>{-1, 1}) {
      // Only paint lane shoulder lines where a real curb wall borders the lane, never slicing into open base plazas.
      base::Null<double> segStart = base::none;
      const double step = 0.5;
      for (double along = 0; along <= run->length + 1e-6; along += step) {
        const double a = base::min(along, run->length);
        const auto p = position(run, a, side * lip);
        const double curbLimit = plan->height < 100 ? -0.85 : -1.35;
        const bool nearCurb = sampleField(walk, p->x, p->y) > curbLimit;
        if (nearCurb && segStart == base::none) segStart = a;
        if ((!nearCurb || along >= run->length) && segStart != base::none) {
          const double segEnd = nearCurb ? a : base::max(*segStart, a - step);
          const double len = segEnd - *segStart;
          if (len >= 1.0) stamp(RoadPrintMotif::shoulder, position(run, (*segStart + segEnd) * 0.5, side * lip), len, .18, run->angle, .63);
          segStart = base::none;
        }
      }
    }
    for (double x = 2 - base::mod(run->station, 4); x < run->length - .60; x += 4) {
      if (x < .6) continue;
      const auto p = position(run, x, 0);
      if (open(p, .65)) stamp(RoadPrintMotif::dash, p, 1.15, .105, run->angle, .56);
    }
    for (double x = 2 - base::mod(run->station, 16); x < run->length - 1.4; x += 16) {
      if (x < 1) continue;
      const auto id = base::padStart(base::str(base::floor((run->station + x) / 16) + 1), 2, "0");
      const auto name = position(run, x + 1.7, lip - 1);
      if (open(name, 2)) {
        label(id, position(run, x, lip - 1), .9, run->angle);
        label(run->name + " TRANSIT", position(run, x + 2.04, lip - 1), .25, run->angle);
      }
      const double turn = run->angle + (x + run->station < run->middle ? 0 : base::inexact::PI);
      stamp(RoadPrintMotif::chevron, position(run, x, -lip * .54), .82, .52, turn, .42);
      stamp(RoadPrintMotif::hazard, position(run, x + .5, -lip + .34), .82, .26, run->angle, .58);
    }
  }
  for (double i = 0; i < plan->services.length(); i++) {
    const auto run = plan->services[i];
    const auto at = position(run, run->length * .46, run->radius - 1.12);
    if (run->length > 9 && open(at, 2)) label(run->name + " " + base::padStart(base::str(i + 1), 2, "0"), at, .33, run->angle, .59);
  }
  for (const auto& site : plan->sites) {
    // Defense Nodes and Gates use the clean recessed pavement hexagon in nodeHalo.ts instead of the clashing gold octagon pad.
    const double clearance = site->title == "WRECKER"                          ? 5.65
                             : site->team.has() && site->title != "FRAME PORT" ? base::max(site->radius + 1.05, 3.18)
                                                                               : site->radius + .68;
    const std::string sep = site->title == "FRAME PORT" ? " " : "  ";
    label(site->serial + sep + (site->title == "FRAME PORT" ? "CORE" : site->title), base::make<Point>({.x = site->x, .y = site->y + clearance}),
          .35);
  }
  for (const auto& shop : plan->shops)
    stamp(RoadPrintMotif::exchange, base::make<Point>({.x = shop->x, .y = shop->y}), 4.65 * shop->sx, 4.26 * shop->sx, 0, .95);
  for (const auto& apron : plan->aprons) {
    // Keep A/B FRAME PORT completely clear of CREDENCE, arrival dock rings, Core ring, and Hush's starting spot on both maps.
    const auto topDock = apron->spawns.get(0);
    const auto portPos = apron->depth < 16 && topDock
                             ? base::make<Point>({.x = topDock->x, .y = topDock->y - 2.25})
                             : base::make<Point>({.x = apron->team == Team::A ? 14.2 : plan->width - 14.2, .y = apron->framePort->y + 2.0});
    label(base::str(apron->team) + " FRAME PORT", portPos, .38);
    apron->spawns.forEach(
        [&](base::Ref<ApronSpawns> p, double i) { label(base::padStart(base::str(i + 1), 2, "0"), base::make<Point>({.x = p->x, .y = p->y}), .52); });
  }
  return base::make<EnamelPlanResult>({.marks = marks, .labels = labels});
}

}  // namespace cl::client
