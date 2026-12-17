// The place of regeneration, thought over: the Core must stand in front and be open to attack while somebody of
// its team lives. On the played maps the Core stands at the plaza's front and
// the home area (healing, shop, sortie) is a disc around the spawn pads behind it.
#include <string>

#include "base/inexact.h"
#include "base/test.h"
#include "sim/context.h"
#include "sim/systems/respawn.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

namespace {
struct PlayedMap {
  std::string id;
  double teamSize;
};
}  // namespace

CL_TESTS() {
  for (const auto& played : base::Array<PlayedMap>{{"district", 4}, {"backstreet", 2}}) {
    const std::string id = played.id;
    const double teamSize = played.teamSize;
    test::add(base::cat("home area (", id, "): the Core stands in front of it, out of every basic attack's reach from inside"), [=] {
      const auto map = loadMap(id);
      const auto balance = loadBalance();
      const double coreRadius = balance->structures->core->radius;
      const double range = balance->operative->attack->range;
      // The longest basic attack that can be bought, with the attacker's own body.
      const double longest =
          range + balance->augments["attackRange"]->perLevel * balance->augments["attackRange"]->maxLevel + balance->operative->radius;
      for (const auto& b : map->bases) {
        test::ok(b->home.has(), "a played map names its home area");
        const auto home = *b->home;
        const auto found = map->structures.find([&](base::Ref<MapStructure> s) { return s->kind == StructureKind::core && s->team == b->team; });
        test::ok(found, "the base has a Core");
        const auto core = *found;
        const double dx = core->x - home->x;
        const double dy = core->y - home->y;
        const double gap = base::sqrt(dx * dx + dy * dy) - home->r;
        test::equal(gap, 13, "13 m from the home area's edge to the Core's centre");
        test::ok(base::inexact::hypot(home->x - b->x, home->y - b->y) + home->r <= b->r, "the home area lies inside the plaza");
        test::ok(base::inexact::hypot(core->x - b->x, core->y - b->y) + coreRadius < b->r, "the Core stands on the plaza");
        for (const auto& p : b->spawns) {
          test::ok(base::inexact::hypot(p->x - home->x, p->y - home->y) < home->r, "every spawn pad lies in the home area");
        }
        // An attacker with the plain range who hits the Core from its lane side (the half that faces away from the
        // home area) stands farther from the home area than the longest basic attack reaches.
        const double ux = dx / (gap + home->r);
        const double uy = dy / (gap + home->r);
        const double reach = coreRadius + range;
        for (const auto& side : base::Array<double>{-1, -0.5, 0, 0.5, 1}) {
          const double along = base::sqrt(1 - side * side);
          const double x = core->x + (ux * along - uy * side) * reach;
          const double y = core->y + (uy * along + ux * side) * reach;
          const double away = base::inexact::hypot(x - home->x, y - home->y) - home->r;
          test::ok(away > longest, base::cat("an attacker at ", base::toFixed(x, 1), "/", base::toFixed(y, 1), " is ", base::toFixed(away, 1),
                                             " m from the home area, the longest basic attack is ", longest, " m"));
        }
      }
      // Both bases alike: team B's is team A's mirrored left to right.
      const auto a = map->bases[0];
      const auto bb = map->bases[1];
      test::equal((*bb->home)->x, map->width - (*a->home)->x);
      test::equal((*bb->home)->y, (*a->home)->y);
      test::equal((*bb->home)->r, (*a->home)->r);
    });

    test::add(base::cat("home area (", id, "): an Operative at its Core is not healed by the base, one in the home area is"), [=] {
      const auto s = scene(base::make<SceneOptions>({.map = loadMap(id), .teamSize = teamSize}));
      const double hz = s->ctx->rules->tickRate;
      for (const auto& seat : base::Array<double>{0, teamSize}) {
        const auto e = operative(s, seat);
        const std::string team = seat == 0 ? "A" : "B";
        const auto core = structure(s, base::cat(team, ".core"));
        const auto spawn = s->ctx->bases[e->team]->spawns[0];
        const double towardsHome = spawn->x < core->x ? -1 : 1;
        // Beside the Core, on the side of the home area: where a defender stood and was healed before.
        place(s, e, core->x + towardsHome * (core->radius + 2), core->y);
        test::equal(inOwnBase(s->ctx, e), false, "the Core is outside the home area");
        e->hp = e->maxHp / 2;
        run(s, hz);
        test::ok(base::abs(e->hp - (e->maxHp / 2 + e->regen * hz)) < 1e-6,
                 "one second at the Core gives the body's own regeneration and nothing more");
        place(s, e, spawn->x, spawn->y);
        test::equal(inOwnBase(s->ctx, e), true, "the spawn pad is in the home area");
        e->hp = e->maxHp / 2;
        run(s, hz);
        const double gained = e->hp - e->maxHp / 2;
        test::ok(base::abs(gained - (e->regen * hz + e->maxHp * s->ctx->rules->baseRegenPerTick * hz)) < 1e-6,
                 "one second in the home area gives the base's share on top");
      }
    });
  }
}

}  // namespace cl::sim
